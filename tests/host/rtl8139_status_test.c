#include "xa_rtl8139_status.h"

#include <assert.h>
#include <stdio.h>

int main(void) {
    /* OWN is the DMA ownership hand-off, not proof of wire transmission. */
    assert(!xa_rtl8139_tx_dma_complete(0u));
    assert(xa_rtl8139_tx_dma_complete(XA_RTL8139_TSD_OWN));
    assert(!xa_rtl8139_tx_success(XA_RTL8139_TSD_OWN));
    assert(xa_rtl8139_tx_success(XA_RTL8139_TSD_OWN | XA_RTL8139_TSD_TOK));
    assert(!xa_rtl8139_tx_success(XA_RTL8139_TSD_OWN | XA_RTL8139_TSD_TUN));

    assert(xa_rtl8139_rx_status_good(0x0001u));
    assert(!xa_rtl8139_rx_status_good(0x0000u));
    assert(!xa_rtl8139_rx_status_good(0x0003u)); /* alignment error */
    assert(!xa_rtl8139_rx_status_good(0x0005u)); /* CRC error */
    assert(!xa_rtl8139_rx_status_good(0x0011u)); /* runt frame */

    puts("RTL8139 descriptor/RX status tests passed.");
    return 0;
}
