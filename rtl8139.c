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
#define REG_IMR       0x3C
#define REG_RCR       0x44
#define REG_CONFIG1   0x52

static uint16_t io_base = 0;
static int nic_ready = 0;
static uint8_t mac_addr[6];
static int tx_cur = 0;

// 16MB未満の低位物理メモリに送受信バッファを配置
static uint8_t rx_buffer[8192 + 16 + 1500] __attribute__((aligned(4096)));
static uint8_t tx_buffer[2048] __attribute__((aligned(4096)));

int rtl8139_init(void) {
    struct pci_device dev;
    if (!pci_find_device(RTL_VENDOR_ID, RTL_DEVICE_ID, &dev)) {
        nic_ready = 0;
        return -1;
    }

    // I/O ベースアドレス抽出 (下位2ビットをマスク)
    io_base = (uint16_t)(dev.bar0 & 0xFFFC);

    // PCI Bus Mastering と I/O Space を有効化 (offset 0x04 の bit 0 と bit 2)
    uint32_t pci_cmd = pci_read_dword(dev.bus, dev.slot, dev.func, 0x04);
    pci_write_dword(dev.bus, dev.slot, dev.func, 0x04, pci_cmd | 0x05);

    // NIC の電源オン & ソフトウェアリセット
    outb(io_base + REG_CONFIG1, 0x00);
    outb(io_base + REG_CMD, 0x10);
    uint32_t timeout = 100000;
    while (timeout-- && (inb(io_base + REG_CMD) & 0x10)) {}

    // 受信バッファの物理アドレス登録
    outl(io_base + REG_RBSTART, (uint32_t)(uint64_t)rx_buffer);

    // 割り込みマスククリア & 受信フィルタ設定 (全パケット許可 + WRAP)
    outw(io_base + REG_IMR, 0x0005);
    outl(io_base + REG_RCR, 0x0000000F | (1 << 7));

    // 送受信有効化 (RE=bit3, TE=bit2 -> 0x0C)
    outb(io_base + REG_CMD, 0x0C);

    // 6バイトの MAC アドレスを読み取り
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
    // イーサネット最小フレーム長 (60バイト) までゼロパディング
    while (len < 60) tx_buffer[len++] = 0;

    uint16_t tsad_port = io_base + REG_TSAD0 + (tx_cur * 4);
    uint16_t tsd_port  = io_base + REG_TSD0  + (tx_cur * 4);

    outl(tsad_port, (uint32_t)(uint64_t)tx_buffer);
    outl(tsd_port, (uint32_t)len);

    tx_cur = (tx_cur + 1) % 4;
    return 0;
}

// QEMU 仮想ゲートウェイ (10.0.2.2) 宛てに ARP リクエストフレームを送信
void rtl8139_send_arp_probe(void) {
    if (!nic_ready) return;

    uint8_t pkt[42];
    // 1. 宛先 MAC: ブロードキャスト (FF:FF:FF:FF:FF:FF)
    for (int i = 0; i < 6; i++) pkt[i] = 0xFF;
    // 2. 送信元 MAC: 自分の MAC アドレス
    for (int i = 0; i < 6; i++) pkt[6 + i] = mac_addr[i];
    // 3. EtherType: ARP (0x0806)
    pkt[12] = 0x08; pkt[13] = 0x06;

    // 4. ARP ペイロード (Ethernet=1, IPv4=0x0800, HLEN=6, PLEN=4, OPER=1(Request))
    pkt[14] = 0x00; pkt[15] = 0x01;
    pkt[16] = 0x08; pkt[17] = 0x00;
    pkt[18] = 0x06; pkt[19] = 0x04;
    pkt[20] = 0x00; pkt[21] = 0x01;

    // 送信元 MAC & 送信元 IP (10.0.2.15)
    for (int i = 0; i < 6; i++) pkt[22 + i] = mac_addr[i];
    pkt[28] = 10; pkt[29] = 0; pkt[30] = 2; pkt[31] = 15;

    // ターゲット MAC (00:00:00:00:00:00) & ターゲット IP (10.0.2.2 = QEMU Gateway)
    for (int i = 0; i < 6; i++) pkt[32 + i] = 0x00;
    pkt[38] = 10; pkt[39] = 0; pkt[40] = 2; pkt[41] = 2;

    rtl8139_send_packet(pkt, 42);
}
