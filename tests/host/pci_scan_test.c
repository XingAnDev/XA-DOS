#include "xa_pci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    uint8_t bus, device, function;
    uint16_t vendor, device_id;
    uint8_t class_code, subclass, prog_if, revision, header_type;
    uint8_t primary_bus, secondary_bus, subordinate_bus;
} fake_function_t;

static const fake_function_t fake_functions[] = {
    {0, 0, 0, 0x8086, 0x1237, 0x06, 0x00, 0x00, 0x02, 0x00, 0, 0, 0},
    {0, 1, 0, 0x8086, 0x244e, 0x06, 0x04, 0x00, 0x01, 0x01, 0, 1, 2},
    {1, 0, 0, 0x8086, 0x2922, 0x01, 0x06, 0x01, 0x02, 0x00, 0, 0, 0},
    {1, 2, 0, 0x10ec, 0x8168, 0x02, 0x00, 0x00, 0x15, 0x00, 0, 0, 0},
    {1, 3, 0, 0x1234, 0x1111, 0x03, 0x00, 0x00, 0x01, 0x00, 0, 0, 0},
    {1, 4, 0, 0x1111, 0x2222, 0x0c, 0x03, 0x30, 0x01, 0x80, 0, 0, 0},
    {1, 4, 1, 0x1111, 0x3333, 0x0c, 0x03, 0x20, 0x01, 0x00, 0, 0, 0},
    {1, 5, 0, 0x8086, 0x2448, 0x06, 0x04, 0x00, 0x01, 0x01, 1, 2, 2},
    {2, 0, 0, 0x1af4, 0x1001, 0x01, 0x00, 0x00, 0x00, 0x00, 0, 0, 0},
    /* Invalid secondary/subordinate interval must not enqueue bus 9. */
    {2, 1, 0, 0x8086, 0x244e, 0x06, 0x04, 0x00, 0x01, 0x01, 2, 9, 8},
    {2, 2, 0, 0x8086, 0x244e, 0x06, 0x04, 0x00, 0x01, 0x01, 2, 1, 2}
};

static bool fake_read32(void *context, uint8_t bus, uint8_t device,
                        uint8_t function, uint8_t offset, uint32_t *value) {
    (void)context;
    if (value == NULL || (offset & 3u) != 0u) return false;
    *value = 0xffffffffu;
    for (size_t i = 0; i < sizeof(fake_functions) / sizeof(fake_functions[0]); ++i) {
        const fake_function_t *f = &fake_functions[i];
        if (f->bus != bus || f->device != device || f->function != function) continue;
        if (offset == 0x00u) {
            *value = (uint32_t)f->vendor | ((uint32_t)f->device_id << 16);
        } else if (offset == 0x08u) {
            *value = (uint32_t)f->revision | ((uint32_t)f->prog_if << 8) |
                     ((uint32_t)f->subclass << 16) | ((uint32_t)f->class_code << 24);
        } else if (offset == 0x0cu) {
            *value = (uint32_t)f->header_type << 16;
        } else if (offset == 0x18u && f->class_code == 0x06u && f->subclass == 0x04u) {
            *value = (uint32_t)f->primary_bus |
                     ((uint32_t)f->secondary_bus << 8) |
                     ((uint32_t)f->subordinate_bus << 16);
        }
        return true;
    }
    return true;
}

static bool failing_reader(void *context, uint8_t bus, uint8_t device,
                           uint8_t function, uint8_t offset, uint32_t *value) {
    if (bus == 0u && device == 0u && function == 0u && offset == 0x08u) return false;
    return fake_read32(context, bus, device, function, offset, value);
}

int main(void) {
    xa_pci_device_t devices[XA_PCI_MAX_DEVICES];
    xa_pci_scan_stats_t stats;
    memset(devices, 0xa5, sizeof(devices));
    assert(xa_pci_scan_with_reader(fake_read32, NULL, devices,
                                   XA_PCI_MAX_DEVICES, &stats));
    assert(stats.total_devices == 11u);
    assert(stats.stored_devices == 11u);
    assert(stats.buses_scanned == 3u);
    assert(!stats.truncated);

    bool saw_ahci = false, saw_nic = false, saw_fn1 = false, saw_bus2 = false;
    for (size_t i = 0; i < stats.stored_devices; ++i) {
        const xa_pci_device_t *d = &devices[i];
        if (d->bus == 1u && d->device == 0u && d->class_code == 0x01u &&
            d->subclass == 0x06u && d->programming_interface == 0x01u) saw_ahci = true;
        if (d->bus == 1u && d->device == 2u && d->class_code == 0x02u) saw_nic = true;
        if (d->bus == 1u && d->device == 4u && d->function == 1u) saw_fn1 = true;
        if (d->bus == 2u && d->device == 0u) saw_bus2 = true;
    }
    assert(saw_ahci && saw_nic && saw_fn1 && saw_bus2);

    xa_pci_device_t small[2];
    assert(xa_pci_scan_with_reader(fake_read32, NULL, small, 2u, &stats));
    assert(stats.total_devices == 11u);
    assert(stats.stored_devices == 2u);
    assert(stats.truncated);

    memset(devices, 0x5a, sizeof(devices));
    stats.total_devices = 999u;
    stats.buses_scanned = 999u;
    stats.stored_devices = 999u;
    stats.truncated = true;
    assert(!xa_pci_scan_with_reader(failing_reader, NULL, devices,
                                    XA_PCI_MAX_DEVICES, &stats));
    assert(stats.total_devices == 0u && stats.buses_scanned == 0u &&
           stats.stored_devices == 0u && !stats.truncated);
    for (size_t i = 0; i < sizeof(devices); ++i) assert(((uint8_t *)devices)[i] == 0x5au);

    assert(!xa_pci_scan_with_reader(NULL, NULL, devices,
                                    XA_PCI_MAX_DEVICES, &stats));
    assert(!xa_pci_scan_with_reader(fake_read32, NULL, NULL, 1u, &stats));
    puts("pci_scan_test: PASS");
    return 0;
}
