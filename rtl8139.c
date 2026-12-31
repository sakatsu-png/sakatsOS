#include "rtl8139.h"
#include "pci.h"
#include "io.h"

#define RTL_VENDOR_ID 0x10EC
#define RTL_DEVICE_ID 0x8139

#define REG_MAC0      0x00
#define REG_TSD0      0x10
#define REG_TSAD0     0x20
#define REG_RBSTART   0x30
#define REG_CMD       0x37
#define REG_CAPR      0x38
#define REG_IMR       0x3C
#define REG_ISR       0x3E
#define REG_RCR       0x44
#define REG_CONFIG1   0x52

static uint16_t io_base = 0;
static int nic_ready = 0;
static uint8_t mac_addr[6];
static int tx_cur = 0;
static uint16_t rx_offset = 0;

static uint8_t rx_buffer[8192 + 16 + 1500] __attribute__((aligned(4096)));
static uint8_t tx_buffer[2048] __attribute__((aligned(4096)));

int rtl8139_init(void) {
    struct pci_device dev;
    if (!pci_find_device(RTL_VENDOR_ID, RTL_DEVICE_ID, &dev)) {
        nic_ready = 0;
        return -1;
    }

    io_base = (uint16_t)(dev.bar0 & 0xFFFC);

    uint32_t pci_cmd = pci_read_dword(dev.bus, dev.slot, dev.func, 0x04);
    pci_write_dword(dev.bus, dev.slot, dev.func, 0x04, pci_cmd | 0x05);

    outb(io_base + REG_CONFIG1, 0x00);
    outb(io_base + REG_CMD, 0x10);
    uint32_t timeout = 100000;
    while (timeout-- && (inb(io_base + REG_CMD) & 0x10)) {}

    rx_offset = 0;
    outl(io_base + REG_RBSTART, (uint32_t)(uint64_t)rx_buffer);
    outw(io_base + REG_IMR, 0x0005);
    outl(io_base + REG_RCR, 0x0000000F | (1 << 7));
    outb(io_base + REG_CMD, 0x0C);

    for (int i = 0; i < 6; i++) {
        mac_addr[i] = inb(io_base + REG_MAC0 + i);
    }

    nic_ready = 1;
    return 0;
}

int rtl8139_is_ready(void) {
    return nic_ready;
}

void rtl8139_get_mac(uint8_t out_mac[6]) {
    for (int i = 0; i < 6; i++) out_mac[i] = mac_addr[i];
}

int rtl8139_send_packet(const void *data, uint16_t len) {
    if (!nic_ready || len == 0 || len > 1792) return -1;

    const uint8_t *src = (const uint8_t *)data;
    for (uint16_t i = 0; i < len; i++) tx_buffer[i] = src[i];
    while (len < 60) tx_buffer[len++] = 0;

    uint16_t tsad_port = io_base + REG_TSAD0 + (tx_cur * 4);
    uint16_t tsd_port  = io_base + REG_TSD0  + (tx_cur * 4);

    outl(tsad_port, (uint32_t)(uint64_t)tx_buffer);
    outl(tsd_port, (uint32_t)len);

    tx_cur = (tx_cur + 1) % 4;
    return 0;
}

void rtl8139_send_arp_probe(void) {
    if (!nic_ready) return;

    uint8_t pkt[42];
    for (int i = 0; i < 6; i++) pkt[i] = 0xFF;
    for (int i = 0; i < 6; i++) pkt[6 + i] = mac_addr[i];
    pkt[12] = 0x08; pkt[13] = 0x06;

    pkt[14] = 0x00; pkt[15] = 0x01;
    pkt[16] = 0x08; pkt[17] = 0x00;
    pkt[18] = 0x06; pkt[19] = 0x04;
    pkt[20] = 0x00; pkt[21] = 0x01;

    for (int i = 0; i < 6; i++) pkt[22 + i] = mac_addr[i];
    pkt[28] = 10; pkt[29] = 0; pkt[30] = 2; pkt[31] = 15;

    for (int i = 0; i < 6; i++) pkt[32 + i] = 0x00;
    pkt[38] = 10; pkt[39] = 0; pkt[40] = 2; pkt[41] = 2;

    rtl8139_send_packet(pkt, 42);
}

int rtl8139_poll_arp_reply(uint8_t out_sender_mac[6], uint8_t out_sender_ip[4]) {
    if (!nic_ready) return 0;

    // 受信バッファが空(BUFE == 1)になるまで最大16パケット走査
    int guard = 16;
    while (guard-- && !(inb(io_base + REG_CMD) & 0x01)) {
        uint8_t *hdr = &rx_buffer[rx_offset];
        uint16_t rx_status = (uint16_t)(hdr[0] | (hdr[1] << 8));
        uint16_t pkt_len   = (uint16_t)(hdr[2] | (hdr[3] << 8));

        if (!(rx_status & 0x01) || pkt_len < 46 || pkt_len > 1600) {
            // 受信エラー時はリングをリセット
            rx_offset = 0;
            outw(io_base + REG_CAPR, (uint16_t)(rx_offset - 16));
            outw(io_base + REG_ISR, 0x0005);
            return 0;
        }

        const uint8_t *eth = hdr + 4;
        uint16_t eth_type = (uint16_t)((eth[12] << 8) | eth[13]);
        uint16_t arp_oper = (uint16_t)((eth[20] << 8) | eth[21]);

        int found_arp_reply = 0;
        // EtherType == 0x0806 (ARP) かつ ARP OPER == 2 (Reply)
        if (eth_type == 0x0806 && arp_oper == 2) {
            for (int i = 0; i < 6; i++) out_sender_mac[i] = eth[22 + i];
            for (int i = 0; i < 4; i++) out_sender_ip[i]  = eth[28 + i];
            found_arp_reply = 1;
        }

        // 次のパケット位置へ CAPR を進める (4バイト境界アライメント + 8192ラップ)
        rx_offset = (uint16_t)((rx_offset + pkt_len + 4 + 3) & ~3);
        rx_offset %= 8192;
        outw(io_base + REG_CAPR, (uint16_t)(rx_offset - 16));
        outw(io_base + REG_ISR, 0x0005);

        if (found_arp_reply) return 1;
    }
    return 0;
}

extern volatile uint64_t ticks;

static uint16_t net_checksum(const void *data, int len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t sum = 0;
    for (int i = 0; i + 1 < len; i += 2) {
        sum += (uint32_t)((p[i] << 8) | p[i + 1]);
    }
    if (len & 1) {
        sum += (uint32_t)(p[len - 1] << 8);
    }
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (uint16_t)(~sum);
}

int rtl8139_ping_gateway(uint16_t seq, uint32_t *out_rtt_ms) {
    if (!nic_ready) return -1;

    // 1. まず ARP でゲートウェイ (10.0.2.2) の MAC アドレスを解決
    uint8_t gw_mac[6], gw_ip[4];
    rtl8139_send_arp_probe();
    uint64_t start_t = ticks;
    int arp_ok = 0;
    while (ticks - start_t < 100) {
        if (rtl8139_poll_arp_reply(gw_mac, gw_ip)) {
            arp_ok = 1;
            break;
        }
        __asm__ volatile ("pause");
    }
    if (!arp_ok) return -2;

    // 2. Ethernet (14B) + IPv4 (20B) + ICMP Echo Request (16B) = 50バイト構築
    uint8_t pkt[50];
    for (int i = 0; i < 50; i++) pkt[i] = 0;

    // Ethernet ヘッダ
    for (int i = 0; i < 6; i++) pkt[i] = gw_mac[i];
    for (int i = 0; i < 6; i++) pkt[6 + i] = mac_addr[i];
    pkt[12] = 0x08; pkt[13] = 0x00; // IPv4

    // IPv4 ヘッダ (14..33)
    pkt[14] = 0x45; // Version 4, IHL 5
    pkt[16] = 0x00; pkt[17] = 36; // Total Length = 20 + 16 = 36
    pkt[18] = (uint8_t)(seq >> 8); pkt[19] = (uint8_t)(seq & 0xFF);
    pkt[22] = 64;   // TTL
    pkt[23] = 1;    // Protocol: ICMP (1)
    pkt[26] = 10; pkt[27] = 0; pkt[28] = 2; pkt[29] = 15; // Src: 10.0.2.15
    pkt[30] = 10; pkt[31] = 0; pkt[32] = 2; pkt[33] = 2;  // Dst: 10.0.2.2

    uint16_t ip_csum = net_checksum(&pkt[14], 20);
    pkt[24] = (uint8_t)(ip_csum >> 8);
    pkt[25] = (uint8_t)(ip_csum & 0xFF);

    // ICMP Echo Request (34..49)
    pkt[34] = 8; // Type: Echo Request
    pkt[35] = 0; // Code: 0
    pkt[38] = 0x12; pkt[39] = 0x34; // Identifier
    pkt[40] = (uint8_t)(seq >> 8); pkt[41] = (uint8_t)(seq & 0xFF);
    const char *payload = "sakatsOS";
    for (int i = 0; i < 8; i++) pkt[42 + i] = (uint8_t)payload[i];

    uint16_t icmp_csum = net_checksum(&pkt[34], 16);
    pkt[36] = (uint8_t)(icmp_csum >> 8);
    pkt[37] = (uint8_t)(icmp_csum & 0xFF);

    // 3. ICMP パケット送信＆Echo Reply 受信待ち
    uint64_t ping_start = ticks;
    rtl8139_send_packet(pkt, 50);

    while (ticks - ping_start < 150) {
        if (!(inb(io_base + REG_CMD) & 0x01)) {
            uint8_t *hdr = &rx_buffer[rx_offset];
            uint16_t rx_status = (uint16_t)(hdr[0] | (hdr[1] << 8));
            uint16_t pkt_len   = (uint16_t)(hdr[2] | (hdr[3] << 8));

            if (!(rx_status & 0x01) || pkt_len < 46 || pkt_len > 1600) {
                rx_offset = 0;
                outw(io_base + REG_CAPR, (uint16_t)(rx_offset - 16));
                outw(io_base + REG_ISR, 0x0005);
                continue;
            }

            const uint8_t *eth = hdr + 4;
            uint16_t eth_type = (uint16_t)((eth[12] << 8) | eth[13]);
            int is_pong = 0;
            // IPv4 (0x0800) かつ Protocol ICMP (1) かつ ICMP Type == 0 (Echo Reply)
            if (eth_type == 0x0800 && eth[23] == 1 && eth[34] == 0) {
                is_pong = 1;
            }

            rx_offset = (uint16_t)((rx_offset + pkt_len + 4 + 3) & ~3);
            rx_offset %= 8192;
            outw(io_base + REG_CAPR, (uint16_t)(rx_offset - 16));
            outw(io_base + REG_ISR, 0x0005);

            if (is_pong) {
                if (out_rtt_ms) *out_rtt_ms = (uint32_t)((ticks - ping_start) * 10);
                return 0;
            }
        }
        __asm__ volatile ("pause");
    }
    return -3; // タイムアウト
}

// ドメイン名 ("example.com") を DNS ラベル形式 (\x07example\x03com\x00) へ変換
static int encode_dns_name(const char *domain, uint8_t *out) {
    int pos = 0;
    int label_len_pos = 0;
    int count = 0;
    pos++; // 最初の長さバイト分を空ける

    for (int i = 0; ; i++) {
        char c = domain[i];
        if (c == '.' || c == '\0') {
            if (count == 0 || count > 63) return -1;
            out[label_len_pos] = (uint8_t)count;
            if (c == '\0') {
                out[pos++] = 0x00; // 終端ルートラベル
                break;
            }
            label_len_pos = pos++;
            count = 0;
        } else {
            out[pos++] = (uint8_t)c;
            count++;
            if (pos > 120) return -1;
        }
    }
    return pos;
}

int rtl8139_dns_lookup(const char *domain, uint8_t out_ip[4]) {
    if (!nic_ready) return -1;

    // 1. ARP でゲートウェイ (10.0.2.2) の MAC を取得（10.0.2.3 宛てフレームもここへ送る）
    uint8_t gw_mac[6], gw_ip[4];
    rtl8139_send_arp_probe();
    uint64_t t0 = ticks;
    int arp_ok = 0;
    while (ticks - t0 < 100) {
        if (rtl8139_poll_arp_reply(gw_mac, gw_ip)) {
            arp_ok = 1;
            break;
        }
        __asm__ volatile ("pause");
    }
    if (!arp_ok) return -2;

    // 2. DNS ペイロード構築 (Header 12B + QNAME + QTYPE 2B + QCLASS 2B)
    static uint8_t dns_buf[160];
    for (int i = 0; i < 160; i++) dns_buf[i] = 0;

    dns_buf[0] = 0xAB; dns_buf[1] = 0xCD; // Transaction ID: 0xABCD
    dns_buf[2] = 0x01; dns_buf[3] = 0x00; // Flags: Standard Query + Recursion Desired
    dns_buf[4] = 0x00; dns_buf[5] = 0x01; // QDCOUNT: 1 question

    int qname_len = encode_dns_name(domain, &dns_buf[12]);
    if (qname_len < 0) return -3;

    int q_end = 12 + qname_len;
    dns_buf[q_end + 0] = 0x00; dns_buf[q_end + 1] = 0x01; // QTYPE = A (IPv4)
    dns_buf[q_end + 2] = 0x00; dns_buf[q_end + 3] = 0x01; // QCLASS = IN
    uint16_t dns_len = (uint16_t)(q_end + 4);

    // 3. Ethernet (14B) + IPv4 (20B) + UDP (8B) + DNS (dns_len)
    static uint8_t pkt[256];
    uint16_t udp_len = (uint16_t)(8 + dns_len);
    uint16_t ip_total_len = (uint16_t)(20 + udp_len);
    uint16_t eth_total_len = (uint16_t)(14 + ip_total_len);
    if (eth_total_len > 256) return -4;

    for (int i = 0; i < 256; i++) pkt[i] = 0;

    // Ethernet ヘッダ
    for (int i = 0; i < 6; i++) pkt[i] = gw_mac[i];
    for (int i = 0; i < 6; i++) pkt[6 + i] = mac_addr[i];
    pkt[12] = 0x08; pkt[13] = 0x00;

    // IPv4 ヘッダ (14..33)
    pkt[14] = 0x45;
    pkt[16] = (uint8_t)(ip_total_len >> 8);
    pkt[17] = (uint8_t)(ip_total_len & 0xFF);
    pkt[18] = 0x55; pkt[19] = 0x01;
    pkt[22] = 64;
    pkt[23] = 17; // Protocol: UDP (17)
    pkt[26] = 10; pkt[27] = 0; pkt[28] = 2; pkt[29] = 15; // Src: 10.0.2.15
    pkt[30] = 10; pkt[31] = 0; pkt[32] = 2; pkt[33] = 3;  // Dst: 10.0.2.3 (QEMU DNS)

    uint16_t ip_csum = net_checksum(&pkt[14], 20);
    pkt[24] = (uint8_t)(ip_csum >> 8);
    pkt[25] = (uint8_t)(ip_csum & 0xFF);

    // UDP ヘッダ (34..41)
    pkt[34] = (uint8_t)(12345 >> 8); pkt[35] = (uint8_t)(12345 & 0xFF); // Src Port: 12345
    pkt[36] = 0x00; pkt[37] = 53;                                       // Dst Port: 53 (DNS)
    pkt[38] = (uint8_t)(udp_len >> 8);
    pkt[39] = (uint8_t)(udp_len & 0xFF);
    pkt[40] = 0x00; pkt[41] = 0x00; // Checksum: 0 (optional in IPv4 UDP)

    // DNS ペイロードコピー
    for (uint16_t i = 0; i < dns_len; i++) {
        pkt[42 + i] = dns_buf[i];
    }

    // 4. 送信＆ DNS 応答パケット受信待ち (最大 3秒)
    uint64_t dns_start = ticks;
    rtl8139_send_packet(pkt, eth_total_len);

    while (ticks - dns_start < 80) {
        if (!(inb(io_base + REG_CMD) & 0x01)) {
            uint8_t *hdr = &rx_buffer[rx_offset];
            uint16_t rx_status = (uint16_t)(hdr[0] | (hdr[1] << 8));
            uint16_t pkt_len   = (uint16_t)(hdr[2] | (hdr[3] << 8));

            if (!(rx_status & 0x01) || pkt_len < 46 || pkt_len > 1600) {
                rx_offset = 0;
                outw(io_base + REG_CAPR, (uint16_t)(rx_offset - 16));
                outw(io_base + REG_ISR, 0x0005);
                continue;
            }

            const uint8_t *eth = hdr + 4;
            uint16_t eth_type = (uint16_t)((eth[12] << 8) | eth[13]);
            int resolved = 0;

            // IPv4 (0x0800), UDP (17), Src Port == 53, DNS ID == 0xABCD
            if (eth_type == 0x0800 && eth[23] == 17) {
                uint16_t src_port = (uint16_t)((eth[34] << 8) | eth[35]);
                const uint8_t *dns_resp = &eth[42];
                if (src_port == 53 && dns_resp[0] == 0xAB && dns_resp[1] == 0xCD) {
                    uint16_t ancount = (uint16_t)((dns_resp[6] << 8) | dns_resp[7]);
                    if (ancount > 0) {
                        // Answer レコード内の TYPE=0x0001(A), CLASS=0x0001(IN), RDLENGTH=0x0004 を走査
                        int max_scan = (int)pkt_len - 46 - 10;
                        for (int k = 12; k < max_scan; k++) {
                            if (dns_resp[k] == 0x00 && dns_resp[k+1] == 0x01 &&
                                dns_resp[k+2] == 0x00 && dns_resp[k+3] == 0x01 &&
                                dns_resp[k+8] == 0x00 && dns_resp[k+9] == 0x04) {
                                out_ip[0] = dns_resp[k + 10];
                                out_ip[1] = dns_resp[k + 11];
                                out_ip[2] = dns_resp[k + 12];
                                out_ip[3] = dns_resp[k + 13];
                                resolved = 1;
                                break;
                            }
                        }
                    }
                }
            }

            rx_offset = (uint16_t)((rx_offset + pkt_len + 4 + 3) & ~3);
            rx_offset %= 8192;
            outw(io_base + REG_CAPR, (uint16_t)(rx_offset - 16));
            outw(io_base + REG_ISR, 0x0005);

            if (resolved) return 0;
        }
        __asm__ volatile ("pause");
    }
    return -5; // タイムアウト
}
