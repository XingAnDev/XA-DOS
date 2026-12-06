#ifndef XA_RTL8139_H
#define XA_RTL8139_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool xa_rtl8139_start(void);
void xa_rtl8139_stop(void);
bool xa_rtl8139_is_up(void);
bool xa_rtl8139_is_dma_quarantined(void);
bool xa_rtl8139_get_mac(uint8_t mac[6]);
bool xa_rtl8139_send(const void *frame, size_t length);
bool xa_rtl8139_receive(void *frame, size_t capacity, size_t *length_out);

#endif
