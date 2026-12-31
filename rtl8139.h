#ifndef RTL8139_H
#define RTL8139_H

#include <stdint.h>

int rtl8139_init(void);
int rtl8139_is_ready(void);
void rtl8139_get_mac(uint8_t out_mac[6]);
int rtl8139_send_packet(const void *data, uint16_t len);
void rtl8139_send_arp_probe(void);
int rtl8139_poll_arp_reply(uint8_t out_sender_mac[6], uint8_t out_sender_ip[4]);
int rtl8139_ping_gateway(uint16_t seq, uint32_t *out_rtt_ms);
int rtl8139_dns_lookup(const char *domain, uint8_t out_ip[4]);

#endif
