#ifndef XA_AHCI_H
#define XA_AHCI_H

#include "xa_ata.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_AHCI_MAX_DEVICES 12u

typedef struct {
    bool controller_found;
    bool controller_ready;
    bool supports_64bit_dma;
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint8_t revision;
    uint32_t capabilities;
    uint32_t ports_implemented;
    uint32_t sata_ports;
    uint32_t devices_found;
    uint32_t port_failures;
} xa_ahci_stats_t;

/* AHCI devices are exposed read-only until DMA writes and cache-flush
 * semantics have dedicated fault-injection and hardware validation. */
size_t xa_ahci_probe(void);
bool xa_ahci_get_info(size_t index, xa_ata_info_t *out);
const xa_block_device_t *xa_ahci_get_block(size_t index);
void xa_ahci_get_stats(xa_ahci_stats_t *out);

/* Pure validation helpers shared with host-side AHCI tests. */
bool xa_ahci_decode_bar5(uint32_t bar_low, uint64_t *physical_base_out);
bool xa_ahci_port_is_sata(uint32_t sata_status, uint32_t signature);
bool xa_ahci_dma_range_supported(uint64_t physical, uint64_t length, bool dma64);
bool xa_ahci_identify_sector_size_supported(const uint16_t words[256]);

#endif
