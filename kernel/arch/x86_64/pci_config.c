#include "xa.h"
#include "xa_pci.h"

#define PCI_CONFIG_ADDRESS 0x0cf8u
#define PCI_CONFIG_DATA    0x0cfcu

static bool pci_config_read32(void *context, uint8_t bus, uint8_t device,
                              uint8_t function, uint8_t offset, uint32_t *value) {
    (void)context;
    if (value == NULL || device >= 32u || function >= 8u ||
        (offset & 3u) != 0u) return false;

    uint32_t address = 0x80000000u |
                       ((uint32_t)bus << 16) |
                       ((uint32_t)device << 11) |
                       ((uint32_t)function << 8) |
                       ((uint32_t)offset & 0xfcu);
    /* CF8 selects the config dword; CFC reads it. No PCI device config
     * register is written. Current early kernel execution is single-core
     * with interrupts disabled, so accesses cannot be interleaved. */
    arch_outl(PCI_CONFIG_ADDRESS, address);
    *value = arch_inl(PCI_CONFIG_DATA);
    return true;
}

bool xa_pci_config_read32(uint8_t bus, uint8_t device, uint8_t function,
                          uint8_t offset, uint32_t *value) {
    return pci_config_read32(NULL, bus, device, function, offset, value);
}

bool xa_pci_config_write16(uint8_t bus, uint8_t device, uint8_t function,
                           uint8_t offset, uint16_t value) {
    if (device >= 32u || function >= 8u || (offset & 1u) != 0u || offset > 0xfeu) return false;
    uint32_t address = 0x80000000u | ((uint32_t)bus << 16) |
                       ((uint32_t)device << 11) | ((uint32_t)function << 8) |
                       ((uint32_t)offset & 0xfcu);
    arch_outl(PCI_CONFIG_ADDRESS, address);
    arch_outw((uint16_t)(PCI_CONFIG_DATA + (offset & 2u)), value);
    return true;
}

bool xa_pci_scan(xa_pci_device_t *devices, size_t capacity,
                 xa_pci_scan_stats_t *stats) {
    return xa_pci_scan_with_reader(pci_config_read32, NULL,
                                   devices, capacity, stats);
}
