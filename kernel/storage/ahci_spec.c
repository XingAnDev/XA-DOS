#include "xa_ahci.h"

bool xa_ahci_decode_bar5(uint32_t bar_low, uint64_t *physical_base_out) {
    if (physical_base_out == NULL || (bar_low & 1u) != 0u ||
        ((bar_low >> 1) & 3u) != 0u) return false;
    uint64_t base = (uint64_t)(bar_low & 0xFFFFFFF0u);
    if (base == 0u || base == 0xFFFFFFF0u) return false;
    *physical_base_out = base;
    return true;
}

bool xa_ahci_port_is_sata(uint32_t sata_status, uint32_t signature) {
    return (sata_status & 0x0Fu) == 3u &&
           ((sata_status >> 8) & 0x0Fu) == 1u &&
           signature == 0x00000101u;
}

bool xa_ahci_dma_range_supported(uint64_t physical, uint64_t length, bool dma64) {
    if (physical == 0u || length == 0u || physical > UINT64_MAX - (length - 1u)) return false;
    return dma64 || physical + length - 1u <= UINT32_MAX;
}

bool xa_ahci_identify_sector_size_supported(const uint16_t words[256]) {
    if (words == NULL) return false;
    uint16_t logical_word = words[106];
    if ((logical_word & 0xC000u) != 0x4000u || (logical_word & (1u << 12)) == 0u)
        return true;
    uint32_t logical_words = (uint32_t)words[117] | ((uint32_t)words[118] << 16);
    return logical_words == 256u;
}
