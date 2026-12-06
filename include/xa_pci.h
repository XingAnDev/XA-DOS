#ifndef XA_PCI_H
#define XA_PCI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_PCI_MAX_DEVICES 128u
#define XA_PCI_CONFIG_SPACE_SIZE 256u

typedef struct {
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint8_t class_code;
    uint8_t subclass;
    uint8_t programming_interface;
    uint8_t revision;
    uint8_t header_type;
    uint16_t vendor_id;
    uint16_t device_id;
} xa_pci_device_t;

typedef struct {
    uint32_t total_devices;
    uint16_t buses_scanned;
    uint16_t stored_devices;
    bool truncated;
} xa_pci_scan_stats_t;

/* A read callback must return false on an access failure. Missing functions
 * are represented by a successful read of 0xFFFFFFFF at offset 0x00. */
typedef bool (*xa_pci_read32_fn)(void *context, uint8_t bus,
                                 uint8_t device, uint8_t function,
                                 uint8_t offset, uint32_t *value);

bool xa_pci_scan_with_reader(xa_pci_read32_fn reader, void *context,
                             xa_pci_device_t *devices, size_t capacity,
                             xa_pci_scan_stats_t *stats);

/* Uses legacy PCI Configuration Mechanism #1 (CF8/CFC), reads only.
 * It never writes a PCI device configuration register or enables a device. */
bool xa_pci_scan(xa_pci_device_t *devices, size_t capacity,
                 xa_pci_scan_stats_t *stats);
bool xa_pci_config_read32(uint8_t bus, uint8_t device, uint8_t function,
                          uint8_t offset, uint32_t *value);
bool xa_pci_config_write16(uint8_t bus, uint8_t device, uint8_t function,
                            uint8_t offset, uint16_t value);
void xa_pci_show(void);

#endif
