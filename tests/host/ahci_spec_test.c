#include "xa_ahci.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
    uint64_t base = 0u;
    assert(xa_ahci_decode_bar5(0xFEBF0000u, &base) && base == 0xFEBF0000u);
    assert(!xa_ahci_decode_bar5(0x00000001u, &base)); /* I/O BAR */
    assert(!xa_ahci_decode_bar5(0xFEBF0004u, &base)); /* 64-bit type rejected for BAR5 */
    assert(!xa_ahci_decode_bar5(0x00000000u, &base));
    assert(xa_ahci_port_is_sata(0x00000103u, 0x00000101u));
    assert(!xa_ahci_port_is_sata(0x00000003u, 0x00000101u)); /* not active */
    assert(!xa_ahci_port_is_sata(0x00000101u, 0x00000101u)); /* device absent */
    assert(!xa_ahci_port_is_sata(0x00000103u, 0xEB140101u)); /* ATAPI/other */
    assert(xa_ahci_dma_range_supported(0x1000u, 16384u, false));
    assert(!xa_ahci_dma_range_supported(0xFFFFF000u, 8192u, false));
    assert(xa_ahci_dma_range_supported(0x100000000u, 8192u, true));
    assert(!xa_ahci_dma_range_supported(UINT64_MAX - 4u, 8u, true));
    uint16_t identify[256] = {0};
    assert(xa_ahci_identify_sector_size_supported(identify));
    identify[106] = 0x5000u; /* valid + extended logical sector size */
    identify[117] = 256u;
    assert(xa_ahci_identify_sector_size_supported(identify));
    identify[117] = 2048u;
    assert(!xa_ahci_identify_sector_size_supported(identify));
    puts("AHCI BAR, SATA link, DMA address and logical-sector validation tests: PASS");
    return 0;
}
