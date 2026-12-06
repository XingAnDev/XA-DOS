#ifndef XA_RTL8139_STATUS_H
#define XA_RTL8139_STATUS_H

#include <stdbool.h>
#include <stdint.h>

/* RTL8139 TSD status bits (Transmit Status Descriptor). */
#define XA_RTL8139_TSD_OWN (1u << 13)
#define XA_RTL8139_TSD_TUN (1u << 14)
#define XA_RTL8139_TSD_TOK (1u << 15)

/* OWN means the controller has finished DMA-reading the host buffer.
 * TOK is the separate indication that transmission completed successfully. */
static inline bool xa_rtl8139_tx_dma_complete(uint32_t status) {
    return (status & XA_RTL8139_TSD_OWN) != 0u;
}

static inline bool xa_rtl8139_tx_success(uint32_t status) {
    return (status & XA_RTL8139_TSD_TOK) != 0u;
}

/* RX status bits: ROK is bit 0; FAE/CRC/LONG/RUNT/ISE are bits 1..5. */
static inline bool xa_rtl8139_rx_status_good(uint16_t status) {
    return (status & 0x0001u) != 0u && (status & 0x003Eu) == 0u;
}

#endif
