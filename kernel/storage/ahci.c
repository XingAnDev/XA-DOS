#include "xa_ahci.h"
#include "xa_memory.h"
#include "xa_pci.h"
#include "xa.h"

#define AHCI_PCI_CLASS 0x01u
#define AHCI_PCI_SUBCLASS 0x06u
#define AHCI_PCI_PROGIF 0x01u
#define AHCI_MMIO_VIRTUAL_BASE 0xFFFFC10000000000ULL
#define AHCI_MMIO_MAP_BYTES 0x3000u
#define AHCI_POLL_LIMIT 10000000u
#define AHCI_DMA_PAGES 4u
#define AHCI_REG_GHC 0x04u
#define AHCI_REG_CAP 0x00u
#define AHCI_REG_PI 0x0Cu
#define AHCI_REG_CAP2 0x24u
#define AHCI_REG_BOHC 0x28u
#define AHCI_REG_PORTS 0x100u
#define AHCI_PORT_STRIDE 0x80u
#define AHCI_PX_CLB 0x00u
#define AHCI_PX_CLBU 0x04u
#define AHCI_PX_FB 0x08u
#define AHCI_PX_FBU 0x0Cu
#define AHCI_PX_IS 0x10u
#define AHCI_PX_IE 0x14u
#define AHCI_PX_CMD 0x18u
#define AHCI_PX_TFD 0x20u
#define AHCI_PX_SIG 0x24u
#define AHCI_PX_SSTS 0x28u
#define AHCI_PX_SERR 0x30u
#define AHCI_PX_CI 0x38u
#define AHCI_CMD_ST (1u << 0)
#define AHCI_CMD_FRE (1u << 4)
#define AHCI_CMD_FR (1u << 14)
#define AHCI_CMD_CR (1u << 15)
#define AHCI_GHC_AE (1u << 31)
#define AHCI_CAP_S64A (1u << 31)
#define AHCI_CAP2_BOH (1u << 0)
#define AHCI_BOHC_OOS (1u << 1)
#define AHCI_BOHC_BOS (1u << 0)
#define AHCI_BOHC_OOC (1u << 3)
#define AHCI_PXIS_TFES (1u << 30)
#define AHCI_TFD_BSY (1u << 7)
#define AHCI_TFD_DRQ (1u << 3)
#define AHCI_SIG_ATA 0x00000101u
#define AHCI_FIS_REG_H2D 0x27u
#define AHCI_CMD_IDENTIFY 0xECu
#define AHCI_CMD_READ_DMA 0xC8u
#define AHCI_CMD_READ_DMA_EXT 0x25u

struct ahci_prdt {
    uint32_t dba;
    uint32_t dbau;
    uint32_t reserved;
    uint32_t dbc;
};

struct ahci_command_header {
    uint32_t flags;
    uint32_t prdt_length;
    uint32_t transferred;
    uint32_t table_base;
    uint32_t table_base_upper;
    uint32_t reserved[3];
};

struct ahci_command_table {
    uint8_t command_fis[64];
    uint8_t atapi_command[16];
    uint8_t reserved[48];
    struct ahci_prdt prdt[1];
};

struct ahci_device {
    xa_ata_info_t info;
    xa_block_device_t block;
    volatile uint8_t *port;
    uint64_t dma_physical;
    uint8_t *dma_virtual;
    uint8_t *identify_data;
    bool allocated;
};

static struct ahci_device ahci_devices[XA_AHCI_MAX_DEVICES];
static size_t ahci_device_count;
static xa_ahci_stats_t ahci_stats;
static volatile uint8_t *abar;
static uint64_t abar_physical_page;
static size_t abar_mapped_bytes;
static bool abar_mapped;
static bool controller_bus_master_enabled;
static bool ahci_probe_complete;
static xa_pci_device_t active_controller;

static uint32_t mmio_read(const volatile uint8_t *base, uint32_t offset) {
    return *(volatile const uint32_t *)(const volatile void *)(base + offset);
}

static void mmio_write(volatile uint8_t *base, uint32_t offset, uint32_t value) {
    *(volatile uint32_t *)(volatile void *)(base + offset) = value;
}

static void copy_bytes(void *destination, const void *source, size_t length) {
    uint8_t *d = (uint8_t *)destination;
    const uint8_t *s = (const uint8_t *)source;
    for (size_t i = 0; i < length; ++i) d[i] = s[i];
}

static void zero_bytes(void *destination, size_t length) {
    uint8_t *d = (uint8_t *)destination;
    for (size_t i = 0; i < length; ++i) d[i] = 0u;
}

static void identify_string(char *out, size_t capacity,
                            const uint16_t *words, size_t count) {
    if (out == NULL || capacity == 0u) return;
    size_t position = 0u;
    for (size_t i = 0; i < count && position + 1u < capacity; ++i) {
        uint8_t pair[2] = {(uint8_t)(words[i] >> 8), (uint8_t)words[i]};
        for (size_t j = 0; j < 2u && position + 1u < capacity; ++j) {
            uint8_t c = pair[j];
            out[position++] = c >= 32u && c <= 126u ? (char)c : ' ';
        }
    }
    while (position != 0u && out[position - 1u] == ' ') --position;
    out[position] = '\0';
}

static bool wait_mask(volatile uint8_t *port, uint32_t offset,
                      uint32_t mask, bool set) {
    for (uint32_t i = 0; i < AHCI_POLL_LIMIT; ++i) {
        bool current = (mmio_read(port, offset) & mask) != 0u;
        if (current == set) return true;
        __asm__ volatile("pause");
    }
    return false;
}

static bool stop_port_engine(volatile uint8_t *port) {
    uint32_t command = mmio_read(port, AHCI_PX_CMD);
    mmio_write(port, AHCI_PX_CMD, command & ~AHCI_CMD_ST);
    if (!wait_mask(port, AHCI_PX_CMD, AHCI_CMD_CR, false)) return false;
    command = mmio_read(port, AHCI_PX_CMD);
    mmio_write(port, AHCI_PX_CMD, command & ~AHCI_CMD_FRE);
    return wait_mask(port, AHCI_PX_CMD, AHCI_CMD_FR, false);
}

static bool wait_bios_handoff(volatile uint8_t *hba, uint32_t cap2) {
    if ((cap2 & AHCI_CAP2_BOH) == 0u) return true;
    uint32_t handoff = mmio_read(hba, AHCI_REG_BOHC);
    mmio_write(hba, AHCI_REG_BOHC, handoff | AHCI_BOHC_OOS);
    for (uint32_t i = 0; i < AHCI_POLL_LIMIT; ++i) {
        handoff = mmio_read(hba, AHCI_REG_BOHC);
        if ((handoff & (AHCI_BOHC_BOS | AHCI_BOHC_OOC)) == 0u) return true;
        __asm__ volatile("pause");
    }
    return false;
}

static bool map_abar(uint64_t physical) {
    uint64_t page = physical & ~(uint64_t)(XA_PAGE_SIZE - 1u);
    uint64_t offset = physical - page;
    size_t bytes = (size_t)(offset + 0x1100u);
    if (abar_mapped) {
        if (page == abar_physical_page && bytes <= abar_mapped_bytes) {
            abar = (volatile uint8_t *)(uintptr_t)(AHCI_MMIO_VIRTUAL_BASE + offset);
            return true;
        }
        /* A second controller cannot safely reuse the same fixed mapping. */
        return false;
    }
    if (!vm_map_mmio_range(AHCI_MMIO_VIRTUAL_BASE, page, bytes)) return false;
    abar_physical_page = page;
    abar_mapped_bytes = bytes;
    abar_mapped = true;
    abar = (volatile uint8_t *)(uintptr_t)(AHCI_MMIO_VIRTUAL_BASE + offset);
    return true;
}

static bool enable_pci_memory_decode(const xa_pci_device_t *controller) {
    uint32_t command_status = 0u;
    if (!xa_pci_config_read32(controller->bus, controller->device,
                              controller->function, 0x04u, &command_status)) return false;
    uint16_t command = (uint16_t)command_status;
    uint16_t enabled = (uint16_t)((command | 0x0002u) & ~0x0004u); /* MSE on; BME held off until DMA is configured. */
    if (!xa_pci_config_write16(controller->bus, controller->device,
                               controller->function, 0x04u, enabled)) return false;
    uint32_t verify = 0u;
    if (!xa_pci_config_read32(controller->bus, controller->device,
                              controller->function, 0x04u, &verify)) return false;
    if (((uint16_t)verify & 0x0002u) == 0u || ((uint16_t)verify & 0x0004u) != 0u) return false;
    return true;
}

static bool enable_pci_bus_master(void) {
    uint32_t command_status = 0u;
    if (!xa_pci_config_read32(active_controller.bus, active_controller.device,
                              active_controller.function, 0x04u, &command_status)) return false;
    uint16_t enabled = (uint16_t)((uint16_t)command_status | 0x0004u);
    if (!xa_pci_config_write16(active_controller.bus, active_controller.device,
                               active_controller.function, 0x04u, enabled)) return false;
    uint32_t verify = 0u;
    if (!xa_pci_config_read32(active_controller.bus, active_controller.device,
                              active_controller.function, 0x04u, &verify) ||
        ((uint16_t)verify & 0x0004u) == 0u) return false;
    controller_bus_master_enabled = true;
    return true;
}

static bool port_dma_init(struct ahci_device *device, volatile uint8_t *port,
                          bool dma64) {
    uint64_t physical = pmm_alloc_pages(AHCI_DMA_PAGES);
    if (physical == 0u) return false;
    uint8_t *virtual_address = (uint8_t *)pmm_phys_to_virt(physical);
    if (virtual_address == NULL) {
        (void)pmm_free_pages(physical, AHCI_DMA_PAGES);
        return false;
    }
    if (!xa_ahci_dma_range_supported(physical,
                                    AHCI_DMA_PAGES * XA_PAGE_SIZE, dma64)) {
        (void)pmm_free_pages(physical, AHCI_DMA_PAGES);
        return false;
    }

    device->dma_physical = physical;
    device->dma_virtual = virtual_address;
    device->identify_data = virtual_address + 3u * XA_PAGE_SIZE;
    device->port = port;
    device->allocated = true;

    /* Page 0: command list; page 1: received FIS; page 2: command table;
       page 3: a single-sector DMA buffer. All regions are page aligned. */
    zero_bytes(virtual_address, AHCI_DMA_PAGES * XA_PAGE_SIZE);
    mmio_write(port, AHCI_PX_CLB, (uint32_t)physical);
    mmio_write(port, AHCI_PX_CLBU, (uint32_t)(physical >> 32));
    mmio_write(port, AHCI_PX_FB, (uint32_t)(physical + XA_PAGE_SIZE));
    mmio_write(port, AHCI_PX_FBU, (uint32_t)((physical + XA_PAGE_SIZE) >> 32));

    struct ahci_command_header *header = (struct ahci_command_header *)virtual_address;
    header[0].flags = 5u; /* Register H2D FIS, 5 DWORDs, read direction. */
    header[0].prdt_length = 1u;
    header[0].table_base = (uint32_t)(physical + 2u * XA_PAGE_SIZE);
    header[0].table_base_upper = (uint32_t)((physical + 2u * XA_PAGE_SIZE) >> 32);
    if (!enable_pci_bus_master()) return false;
    uint32_t command = mmio_read(port, AHCI_PX_CMD);
    mmio_write(port, AHCI_PX_CMD, command | AHCI_CMD_FRE);
    if (!wait_mask(port, AHCI_PX_CMD, AHCI_CMD_FR, true)) return false;
    command = mmio_read(port, AHCI_PX_CMD);
    mmio_write(port, AHCI_PX_CMD, command | AHCI_CMD_ST);
    return wait_mask(port, AHCI_PX_CMD, AHCI_CMD_CR, true);
}

static bool issue_command(struct ahci_device *device, uint8_t command_code,
                          uint64_t lba, uint16_t sectors) {
    if (device == NULL || !device->allocated || device->info.faulted ||
        device->port == NULL || !controller_bus_master_enabled || sectors != 1u)
        return false;
    volatile uint8_t *port = device->port;
    for (uint32_t i = 0; i < AHCI_POLL_LIMIT; ++i) {
        uint32_t task = mmio_read(port, AHCI_PX_TFD);
        if ((task & (AHCI_TFD_BSY | AHCI_TFD_DRQ)) == 0u) break;
        if (i + 1u == AHCI_POLL_LIMIT) {
            ++device->info.timeout_errors;
            device->info.faulted = true;
            return false;
        }
        __asm__ volatile("pause");
    }

    uint64_t table_physical = device->dma_physical + 2u * XA_PAGE_SIZE;
    uint64_t data_physical = device->dma_physical + 3u * XA_PAGE_SIZE;
    struct ahci_command_table *table = (struct ahci_command_table *)(device->dma_virtual + 2u * XA_PAGE_SIZE);
    struct ahci_command_header *header = (struct ahci_command_header *)device->dma_virtual;
    zero_bytes(table, sizeof(*table));
    zero_bytes(device->identify_data, XA_PAGE_SIZE);
    table->command_fis[0] = AHCI_FIS_REG_H2D;
    table->command_fis[1] = 0x80u;
    table->command_fis[2] = command_code;
    if (command_code == AHCI_CMD_READ_DMA_EXT) {
        table->command_fis[4] = (uint8_t)lba;
        table->command_fis[5] = (uint8_t)(lba >> 8);
        table->command_fis[6] = (uint8_t)(lba >> 16);
        table->command_fis[7] = 1u << 6;
        table->command_fis[8] = (uint8_t)(lba >> 24);
        table->command_fis[9] = (uint8_t)(lba >> 32);
        table->command_fis[10] = (uint8_t)(lba >> 40);
        table->command_fis[12] = (uint8_t)sectors;
        table->command_fis[13] = (uint8_t)(sectors >> 8);
    } else if (command_code == AHCI_CMD_READ_DMA) {
        table->command_fis[4] = (uint8_t)lba;
        table->command_fis[5] = (uint8_t)(lba >> 8);
        table->command_fis[6] = (uint8_t)(lba >> 16);
        table->command_fis[7] = (uint8_t)(0x40u | ((lba >> 24) & 0x0Fu));
        table->command_fis[12] = (uint8_t)sectors;
    }
    table->prdt[0].dba = (uint32_t)data_physical;
    table->prdt[0].dbau = (uint32_t)(data_physical >> 32);
    table->prdt[0].reserved = 0u;
    table->prdt[0].dbc = XA_BLOCK_SECTOR_SIZE - 1u;
    header[0].flags = 5u;
    header[0].prdt_length = 1u;
    header[0].transferred = 0u;
    header[0].table_base = (uint32_t)table_physical;
    header[0].table_base_upper = (uint32_t)(table_physical >> 32);
    mmio_write(port, AHCI_PX_IS, 0xFFFFFFFFu);
    __asm__ volatile("mfence" ::: "memory");
    mmio_write(port, AHCI_PX_CI, 1u);

    bool completed = false;
    for (uint32_t i = 0; i < AHCI_POLL_LIMIT; ++i) {
        uint32_t interrupt_status = mmio_read(port, AHCI_PX_IS);
        uint32_t command_issue = mmio_read(port, AHCI_PX_CI);
        if ((interrupt_status & AHCI_PXIS_TFES) != 0u) break;
        if ((command_issue & 1u) == 0u) { completed = true; break; }
        __asm__ volatile("pause");
    }
    __asm__ volatile("mfence" ::: "memory");
    uint32_t interrupt_status = mmio_read(port, AHCI_PX_IS);
    uint32_t task = mmio_read(port, AHCI_PX_TFD);
    uint8_t *received_fis = device->dma_virtual + XA_PAGE_SIZE;
    if (!completed || (interrupt_status & AHCI_PXIS_TFES) != 0u ||
        (task & (AHCI_TFD_BSY | AHCI_TFD_DRQ)) != 0u) {
        device->info.last_status = received_fis[0x42u];
        device->info.last_error = received_fis[0x43u];
        if (!completed) ++device->info.timeout_errors;
        else ++device->info.read_errors;
        device->info.faulted = true;
        return false; /* Keep DMA memory allocated: HBA ownership may be uncertain. */
    }
    mmio_write(port, AHCI_PX_IS, 0xFFFFFFFFu);
    return true;
}

static bool identify_port(struct ahci_device *device, bool dma64) {
    if (!port_dma_init(device, device->port, dma64)) return false;
    if (!issue_command(device, AHCI_CMD_IDENTIFY, 0u, 1u)) return false;
    uint16_t words[256];
    for (size_t i = 0; i < 256u; ++i) {
        words[i] = (uint16_t)device->identify_data[i * 2u] |
                   (uint16_t)((uint16_t)device->identify_data[i * 2u + 1u] << 8);
    }
    xa_ata_identify_info_t parsed;
    if (!xa_ata_identify_parse(words, &parsed)) return false;

    /* This block layer is currently 512-byte-sector only. Refuse devices
       explicitly reporting a different logical sector size. */
    if (!xa_ahci_identify_sector_size_supported(words)) return false;

    device->info.present = true;
    device->info.sata = true;
    device->info.ahci = true;
    device->info.lba28 = parsed.lba28_supported;
    device->info.lba48 = parsed.lba48_supported;
    device->info.flush_cache_supported = parsed.flush_cache_supported || parsed.flush_cache_ext_supported;
    device->info.flush_cache_ext_supported = parsed.flush_cache_ext_supported;
    device->info.write_cache_supported = parsed.write_cache_supported;
    device->info.write_cache_enabled = parsed.write_cache_enabled;
    device->info.word87_valid = parsed.word87_valid;
    device->info.flush_cache_enabled_reported = parsed.flush_cache_enabled_reported;
    device->info.flush_cache_ext_enabled_reported = parsed.flush_cache_ext_enabled_reported;
    device->info.identify_word83_valid = parsed.word83_valid;
    device->info.identify_checksum_present = parsed.identify_checksum_present;
    device->info.identify_checksum_valid = parsed.identify_checksum_valid;
    device->info.identify_word83 = parsed.word83;
    device->info.identify_word86 = parsed.word86;
    device->info.identify_word87 = parsed.word87;
    device->info.flush_command = parsed.flush_command;
    device->info.native_sector_count = parsed.lba48_sector_count != 0u ?
                                       parsed.lba48_sector_count : parsed.lba28_sector_count;
    device->info.sector_count = device->info.native_sector_count;
    device->info.sector_size = XA_BLOCK_SECTOR_SIZE;
    device->info.write_armed = false;
    identify_string(device->info.serial, sizeof(device->info.serial), &words[10], 10u);
    identify_string(device->info.model, sizeof(device->info.model), &words[27], 20u);

    device->block.context = device;
    device->block.sector_count = device->info.sector_count;
    device->block.sector_size = XA_BLOCK_SECTOR_SIZE;
    device->block.read_only = true;
    device->block.read = NULL;
    device->block.write = NULL;
    return true;
}

static bool ahci_read_cb(void *context, uint64_t lba, uint32_t count, void *buffer) {
    struct ahci_device *device = (struct ahci_device *)context;
    if (device == NULL || !device->info.present || device->info.faulted ||
        buffer == NULL || count == 0u || lba >= device->info.sector_count ||
        (uint64_t)count > device->info.sector_count - lba) return false;
    if (!device->info.lba48 &&
        (lba + count > XA_ATA_LBA28_LIMIT)) return false;
    uint8_t *destination = (uint8_t *)buffer;
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t current_lba = lba + i;
        uint8_t command = device->info.lba48 ? AHCI_CMD_READ_DMA_EXT : AHCI_CMD_READ_DMA;
        if (!issue_command(device, command, current_lba, 1u)) {
            ++device->info.read_errors;
            return false;
        }
        copy_bytes(destination + (size_t)i * XA_BLOCK_SECTOR_SIZE,
                   device->identify_data, XA_BLOCK_SECTOR_SIZE);
        device->info.last_lba = current_lba;
    }
    return true;
}

static bool configure_port(struct ahci_device *device, volatile uint8_t *port,
                           bool dma64) {
    if (!stop_port_engine(port)) return false;
    mmio_write(port, AHCI_PX_IS, 0xFFFFFFFFu);
    mmio_write(port, AHCI_PX_SERR, 0xFFFFFFFFu);
    device->port = port;
    if (!identify_port(device, dma64)) return false;
    device->block.read = ahci_read_cb;
    return true;
}

static bool find_controller(xa_pci_device_t *out) {
    xa_pci_device_t devices[XA_PCI_MAX_DEVICES];
    xa_pci_scan_stats_t stats;
    if (!xa_pci_scan(devices, XA_PCI_MAX_DEVICES, &stats)) return false;
    for (size_t i = 0; i < stats.stored_devices; ++i) {
        if (devices[i].class_code == AHCI_PCI_CLASS &&
            devices[i].subclass == AHCI_PCI_SUBCLASS &&
            devices[i].programming_interface == AHCI_PCI_PROGIF) {
            *out = devices[i];
            return true;
        }
    }
    return false;
}

static bool controller_init(const xa_pci_device_t *controller) {
    uint32_t bar_low = 0u;
    if (!xa_pci_config_read32(controller->bus, controller->device,
                              controller->function, 0x24u, &bar_low)) return false;
    /* AHCI ABAR must be a 32-bit memory BAR in the final BAR5 slot. */
    uint64_t base = 0u;
    if (!xa_ahci_decode_bar5(bar_low, &base)) return false;
    if (!map_abar(base)) return false;
    if (!enable_pci_memory_decode(controller)) return false;
    active_controller = *controller;

    uint32_t cap = mmio_read(abar, AHCI_REG_CAP);
    uint32_t cap2 = mmio_read(abar, AHCI_REG_CAP2);
    uint32_t pi = mmio_read(abar, AHCI_REG_PI);
    if (cap == 0xFFFFFFFFu || pi == 0xFFFFFFFFu) return false;
    if (!wait_bios_handoff(abar, cap2)) return false;
    uint32_t ghc = mmio_read(abar, AHCI_REG_GHC);
    mmio_write(abar, AHCI_REG_GHC, (ghc | AHCI_GHC_AE) & ~(1u << 1));

    ahci_stats.controller_found = true;
    ahci_stats.controller_ready = true;
    ahci_stats.supports_64bit_dma = (cap & AHCI_CAP_S64A) != 0u;
    ahci_stats.capabilities = cap;
    ahci_stats.ports_implemented = pi;
    ahci_stats.bus = controller->bus;
    ahci_stats.device = controller->device;
    ahci_stats.function = controller->function;
    ahci_stats.revision = controller->revision;
    return true;
}

size_t xa_ahci_probe(void) {
    /* Do not reinitialize a live HBA or orphan its DMA allocations when the
       shell repeats DISK PROBE. This backend does not implement hot-plug. */
    if (ahci_probe_complete) return ahci_device_count;
    zero_bytes(&ahci_stats, sizeof(ahci_stats));
    ahci_device_count = 0u;
    for (size_t i = 0; i < XA_AHCI_MAX_DEVICES; ++i) {
        zero_bytes(&ahci_devices[i], sizeof(ahci_devices[i]));
        ahci_devices[i].block.read_only = true;
        ahci_devices[i].block.sector_size = XA_BLOCK_SECTOR_SIZE;
    }
    controller_bus_master_enabled = false;

    xa_pci_device_t controller;
    if (!find_controller(&controller)) return 0u;
    ahci_stats.controller_found = true;
    if (!controller_init(&controller)) {
        ++ahci_stats.port_failures;
        ahci_probe_complete = true;
        return 0u;
    }

    uint32_t cap = ahci_stats.capabilities;
    bool dma64 = ahci_stats.supports_64bit_dma;
    uint32_t port_count = (cap & 0x1Fu) + 1u;
    if (port_count > 32u) port_count = 32u;
    uint32_t pi = ahci_stats.ports_implemented;
    for (uint32_t port_number = 0u; port_number < port_count &&
         ahci_device_count < XA_AHCI_MAX_DEVICES; ++port_number) {
        if ((pi & (1u << port_number)) == 0u) continue;
        volatile uint8_t *port = abar + AHCI_REG_PORTS + port_number * AHCI_PORT_STRIDE;
        uint32_t ssts = mmio_read(port, AHCI_PX_SSTS);
        uint32_t sig = mmio_read(port, AHCI_PX_SIG);
        if (!xa_ahci_port_is_sata(ssts, sig)) continue;
        ++ahci_stats.sata_ports;
        struct ahci_device *device = &ahci_devices[ahci_device_count];
        if (!configure_port(device, port, dma64)) {
            ++ahci_stats.port_failures;
            device->info.sata = true;
            device->info.ahci = true;
            device->info.channel = (uint8_t)port_number;
            device->info.faulted = true;
            /* Reserve this slot when DMA was allocated: the controller may
               still own its command/FIS buffers after an uncertain failure. */
            if (device->allocated) ++ahci_device_count;
            continue;
        }
        device->info.channel = (uint8_t)port_number;
        ++ahci_device_count;
        ++ahci_stats.devices_found;
    }
    ahci_probe_complete = true;
    return ahci_device_count;
}

bool xa_ahci_get_info(size_t index, xa_ata_info_t *out) {
    if (index >= ahci_device_count || out == NULL || !ahci_devices[index].info.present) return false;
    copy_bytes(out, &ahci_devices[index].info, sizeof(*out));
    return true;
}

const xa_block_device_t *xa_ahci_get_block(size_t index) {
    if (index >= ahci_device_count || !ahci_devices[index].info.present) return NULL;
    return &ahci_devices[index].block;
}

void xa_ahci_get_stats(xa_ahci_stats_t *out) {
    if (out != NULL) copy_bytes(out, &ahci_stats, sizeof(*out));
}
