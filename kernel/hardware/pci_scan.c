#include "xa_pci.h"

#define PCI_CLASS_BRIDGE   0x06u
#define PCI_SUBCLASS_PCI_BRIDGE 0x04u
#define PCI_HEADER_TYPE_MASK 0x7fu
#define PCI_HEADER_TYPE_BRIDGE 0x01u
#define PCI_SCAN_QUEUE_SIZE 256u

static bool read_device_id(xa_pci_read32_fn reader, void *context,
                           uint8_t bus, uint8_t device, uint8_t function,
                           uint32_t *id) {
    return reader(context, bus, device, function, 0x00u, id);
}

static bool enqueue_bus(uint8_t bus, uint8_t queue[PCI_SCAN_QUEUE_SIZE],
                        size_t *tail, bool queued[PCI_SCAN_QUEUE_SIZE]) {
    if (queued[bus]) return true;
    if (*tail >= PCI_SCAN_QUEUE_SIZE) return false;
    queue[*tail] = bus;
    ++(*tail);
    queued[bus] = true;
    return true;
}

bool xa_pci_scan_with_reader(xa_pci_read32_fn reader, void *context,
                             xa_pci_device_t *devices, size_t capacity,
                             xa_pci_scan_stats_t *stats) {
    if (stats == NULL) return false;
    stats->total_devices = 0u;
    stats->buses_scanned = 0u;
    stats->stored_devices = 0u;
    stats->truncated = false;
    if (reader == NULL || (capacity != 0u && devices == NULL)) return false;

    xa_pci_device_t staged[XA_PCI_MAX_DEVICES];
    uint8_t bus_queue[PCI_SCAN_QUEUE_SIZE];
    bool queued[PCI_SCAN_QUEUE_SIZE];
    size_t head = 0u;
    size_t tail = 0u;
    uint32_t total = 0u;
    uint16_t buses_scanned = 0u;
    for (size_t i = 0; i < PCI_SCAN_QUEUE_SIZE; ++i) queued[i] = false;
    for (size_t i = 0; i < XA_PCI_MAX_DEVICES; ++i) {
        for (size_t j = 0; j < sizeof(staged[i]); ++j) ((uint8_t *)&staged[i])[j] = 0u;
    }
    if (!enqueue_bus(0u, bus_queue, &tail, queued)) return false;

    while (head < tail) {
        uint8_t bus = bus_queue[head++];
        ++buses_scanned;
        for (uint8_t dev = 0u; dev < 32u; ++dev) {
            uint32_t id0 = 0xffffffffu;
            if (!read_device_id(reader, context, bus, dev, 0u, &id0)) return false;
            if ((id0 & 0xffffu) == 0xffffu) continue;

            uint32_t header0 = 0xffffffffu;
            if (!reader(context, bus, dev, 0u, 0x0cu, &header0)) return false;
            uint8_t header_type0 = (uint8_t)((header0 >> 16) & 0xffu);
            uint8_t function_count = (header_type0 & 0x80u) != 0u ? 8u : 1u;

            for (uint8_t fn = 0u; fn < function_count; ++fn) {
                uint32_t id = id0;
                if (fn != 0u && !read_device_id(reader, context, bus, dev, fn, &id)) return false;
                if ((id & 0xffffu) == 0xffffu) continue;

                uint32_t class_reg = 0xffffffffu;
                uint32_t header_reg = header0;
                if (fn != 0u) {
                    if (!reader(context, bus, dev, fn, 0x08u, &class_reg) ||
                        !reader(context, bus, dev, fn, 0x0cu, &header_reg)) return false;
                } else if (!reader(context, bus, dev, fn, 0x08u, &class_reg)) {
                    return false;
                }

                if (total < XA_PCI_MAX_DEVICES) {
                    xa_pci_device_t *out = &staged[total];
                    out->bus = bus;
                    out->device = dev;
                    out->function = fn;
                    out->vendor_id = (uint16_t)(id & 0xffffu);
                    out->device_id = (uint16_t)(id >> 16);
                    out->revision = (uint8_t)(class_reg & 0xffu);
                    out->programming_interface = (uint8_t)((class_reg >> 8) & 0xffu);
                    out->subclass = (uint8_t)((class_reg >> 16) & 0xffu);
                    out->class_code = (uint8_t)((class_reg >> 24) & 0xffu);
                    out->header_type = (uint8_t)((header_reg >> 16) & PCI_HEADER_TYPE_MASK);
                }
                if (total != UINT32_MAX) ++total;

                /* Follow only well-formed PCI-to-PCI bridges. A bounded
                 * visited queue prevents cycles and untrusted bus loops. */
                uint8_t header_type = (uint8_t)((header_reg >> 16) & PCI_HEADER_TYPE_MASK);
                uint8_t class_code = (uint8_t)(class_reg >> 24);
                uint8_t subclass = (uint8_t)(class_reg >> 16);
                if (class_code == PCI_CLASS_BRIDGE &&
                    subclass == PCI_SUBCLASS_PCI_BRIDGE &&
                    header_type == PCI_HEADER_TYPE_BRIDGE) {
                    uint32_t buses = 0xffffffffu;
                    if (!reader(context, bus, dev, fn, 0x18u, &buses)) return false;
                    uint8_t primary = (uint8_t)buses;
                    uint8_t secondary = (uint8_t)(buses >> 8);
                    uint8_t subordinate = (uint8_t)(buses >> 16);
                    if (primary == bus && secondary != 0u &&
                        secondary <= subordinate &&
                        !enqueue_bus(secondary, bus_queue, &tail, queued)) return false;
                }
            }
        }
    }

    size_t bounded_capacity = capacity;
    if (bounded_capacity > XA_PCI_MAX_DEVICES) bounded_capacity = XA_PCI_MAX_DEVICES;
    size_t stored = (size_t)total;
    if (stored > bounded_capacity) stored = bounded_capacity;
    for (size_t i = 0; i < stored; ++i) devices[i] = staged[i];

    stats->total_devices = total;
    stats->buses_scanned = buses_scanned;
    stats->stored_devices = (uint16_t)stored;
    stats->truncated = total > stored;
    return true;
}

