#ifndef XA_E1000_H
#define XA_E1000_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Current support is intentionally limited to the VMware-friendly Intel
 * 82545EM copper controller (PCI 8086:100F). */
bool xa_e1000_start(void);
void xa_e1000_stop(void);
bool xa_e1000_is_up(void);
bool xa_e1000_is_dma_quarantined(void);
const char *xa_e1000_last_error(void);
bool xa_e1000_get_mac(uint8_t mac[6]);
bool xa_e1000_get_link(void);
bool xa_e1000_send(const void *frame, size_t length);
bool xa_e1000_receive(void *frame, size_t capacity, size_t *length_out);

#endif
