#ifndef XA_E1000_STATUS_H
#define XA_E1000_STATUS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_E1000_TXD_STAT_DD 0x01u
#define XA_E1000_TXD_STAT_EC 0x02u
#define XA_E1000_TXD_STAT_LC 0x04u
#define XA_E1000_RXD_STAT_DD 0x01u
#define XA_E1000_RXD_STAT_EOP 0x02u

static inline bool xa_e1000_tx_dma_complete(uint8_t status) {
    return (status & XA_E1000_TXD_STAT_DD) != 0u;
}

static inline bool xa_e1000_tx_success(uint8_t status) {
    return (status & XA_E1000_TXD_STAT_DD) != 0u &&
           (status & (XA_E1000_TXD_STAT_EC | XA_E1000_TXD_STAT_LC)) == 0u;
}

static inline bool xa_e1000_rx_descriptor_done(uint8_t status) {
    return (status & XA_E1000_RXD_STAT_DD) != 0u;
}

static inline bool xa_e1000_rx_packet_complete(uint8_t status) {
    return (status & (XA_E1000_RXD_STAT_DD | XA_E1000_RXD_STAT_EOP)) ==
           (XA_E1000_RXD_STAT_DD | XA_E1000_RXD_STAT_EOP);
}

static inline bool xa_e1000_rx_length_valid(uint16_t length, size_t capacity) {
    return length >= 14u && (size_t)length <= capacity && length <= 1518u;
}

/* Decode a memory BAR without probing it by writing all ones. */
static inline bool xa_e1000_decode_mmio_bar(uint32_t bar_low, uint32_t bar_high,
                                            uint64_t *base_out) {
    if (base_out == NULL || (bar_low & 1u) != 0u) return false;
    uint32_t type = (bar_low >> 1) & 3u;
    if (type == 1u || type == 3u) return false;
    uint64_t base = (uint64_t)(bar_low & 0xFFFFFFF0u);
    if (type == 2u) base |= (uint64_t)bar_high << 32;
    if (base == 0u || base > 0x000FFFFFFFFFF000ULL) return false;
    *base_out = base;
    return true;
}

#endif
