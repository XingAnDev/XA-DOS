#include "xa_e1000_status.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    uint64_t base = 0u;

    /* VMware 82545EM implementations commonly expose a 32-bit MMIO BAR. */
    assert(!xa_e1000_decode_mmio_bar(0xFEBC0001u, 0u, &base));
    assert(xa_e1000_decode_mmio_bar(0xFEBC0000u, 0u, &base));
    assert(base == 0xFEBC0000ULL);

    /* 64-bit memory BAR: BAR0 type bits are 10b. */
    assert(xa_e1000_decode_mmio_bar(0x00001004u, 0x00000012u, &base));
    assert(base == 0x0000001200001000ULL);
    assert(!xa_e1000_decode_mmio_bar(0x0000C001u, 0u, &base)); /* I/O BAR */
    assert(!xa_e1000_decode_mmio_bar(0x0000C002u, 0u, &base)); /* reserved memory type */
    assert(!xa_e1000_decode_mmio_bar(0x00000000u, 0u, &base));
    assert(!xa_e1000_decode_mmio_bar(0x00001004u, 0xFFFFFFFFu, &base));

    assert(!xa_e1000_tx_dma_complete(0u));
    assert(xa_e1000_tx_dma_complete(XA_E1000_TXD_STAT_DD));
    assert(xa_e1000_tx_success(XA_E1000_TXD_STAT_DD));
    assert(!xa_e1000_tx_success(XA_E1000_TXD_STAT_DD | XA_E1000_TXD_STAT_EC));
    assert(!xa_e1000_tx_success(XA_E1000_TXD_STAT_DD | XA_E1000_TXD_STAT_LC));
    assert(!xa_e1000_rx_descriptor_done(0u));
    assert(xa_e1000_rx_descriptor_done(XA_E1000_RXD_STAT_DD));
    assert(!xa_e1000_rx_packet_complete(XA_E1000_RXD_STAT_DD));
    assert(xa_e1000_rx_packet_complete(XA_E1000_RXD_STAT_DD | XA_E1000_RXD_STAT_EOP));
    assert(!xa_e1000_rx_length_valid(13u, 2048u));
    assert(xa_e1000_rx_length_valid(1518u, 2048u));
    assert(!xa_e1000_rx_length_valid(1519u, 2048u));
    assert(!xa_e1000_rx_length_valid(1518u, 1500u));

    puts("e1000_status_test: PASS");
    return 0;
}
