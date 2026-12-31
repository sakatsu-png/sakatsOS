#ifndef RTL8139_H
#define RTL8139_H

#include <stdint.h>

int rtl8139_init(void);
int rtl8139_is_ready(void);
void rtl8139_get_mac(uint8_t out_mac[6]);
int rtl8139_send_packet(const void *data, uint16_t len);
void rtl8139_send_arp_probe(void);

#endif
