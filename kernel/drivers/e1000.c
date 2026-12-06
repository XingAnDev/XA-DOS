#include "xa.h"
#include "xa_e1000.h"
#include "xa_e1000_status.h"
#include "xa_memory.h"
#include "xa_pci.h"

#define E1000_VENDOR_ID 0x8086u
#define E1000_DEVICE_ID 0x100Fu /* Intel 82545EM copper; VMware PRO/1000 MT */

#define E1000_REG_WINDOW 0x6000u
#define E1000_MMIO_VIRTUAL_BASE 0xFFFFC00000000000ULL
#define E1000_DMA_PAGES 18u
#define E1000_RX_RING_COUNT 16u
#define E1000_TX_RING_COUNT 16u
#define E1000_BUFFER_SIZE 2048u
#define E1000_POLL_LIMIT 1000000u

#define E1000_CTRL       0x0000u
#define E1000_STATUS     0x0008u
#define E1000_EECD       0x0010u
#define E1000_IMC        0x00D8u
#define E1000_RCTL       0x0100u
#define E1000_TCTL       0x0400u
#define E1000_TIPG       0x0410u
#define E1000_RDBAL      0x2800u
#define E1000_RDBAH      0x2804u
#define E1000_RDLEN      0x2808u
#define E1000_RDH        0x2810u
#define E1000_RDT        0x2818u
#define E1000_TDBAL      0x3800u
#define E1000_TDBAH      0x3804u
#define E1000_TDLEN      0x3808u
#define E1000_TDH        0x3810u
#define E1000_TDT        0x3818u
#define E1000_RAL0       0x5400u
#define E1000_RAH0       0x5404u
#define E1000_MTA        0x5200u

#define E1000_CTRL_SLU   (1u << 6)
#define E1000_CTRL_RST   (1u << 26)
#define E1000_EECD_AUTO_RD (1u << 9)
#define E1000_STATUS_LU  (1u << 1)
#define E1000_RCTL_EN    (1u << 1)
#define E1000_RCTL_BAM   (1u << 15)
#define E1000_RCTL_SECRC (1u << 26)
#define E1000_TCTL_EN    (1u << 1)
#define E1000_TCTL_PSP   (1u << 3)
#define E1000_TXD_EOP    (1u << 0)
#define E1000_TXD_IFCS   (1u << 1)
#define E1000_TXD_RS     (1u << 3)
#define E1000_RAH_AV     (1u << 31)
#define PCI_COMMAND_MSE  0x0002u
#define PCI_COMMAND_BME  0x0004u
#define PCI_BAR_MEM_MASK 0xFFFFFFF0u

struct e1000_rx_desc {
    uint64_t buffer_address;
    uint16_t length;
    uint16_t checksum;
    uint8_t status;
    uint8_t errors;
    uint16_t special;
};

struct e1000_tx_desc {
    uint64_t buffer_address;
    uint16_t length;
    uint8_t checksum_offset;
    uint8_t command;
    uint8_t status;
    uint8_t checksum_start;
    uint16_t special;
};

_Static_assert(sizeof(struct e1000_rx_desc) == 16u, "E1000 RX descriptor must be 16 bytes");
_Static_assert(sizeof(struct e1000_tx_desc) == 16u, "E1000 TX descriptor must be 16 bytes");

struct e1000_state {
    bool up;
    bool mmio_mapped;
    bool pci_command_changed;
    bool dma_quarantined;
    bool mapping_fault;
    uint8_t last_error;
    uint8_t bus;
    uint8_t device;
    uint8_t function;
    uint16_t original_pci_command;
    uint64_t mmio_physical_page;
    uint64_t mmio_virtual_page;
    size_t mmio_mapping_length;
    size_t mmio_offset;
    volatile uint32_t *registers;
    uint64_t dma_physical;
    uint8_t *dma_virtual;
    volatile struct e1000_rx_desc *rx_descriptors;
    volatile struct e1000_tx_desc *tx_descriptors;
    uint8_t *rx_buffers;
    uint8_t *tx_buffers;
    uint8_t rx_head;
    uint8_t tx_tail;
    bool tx_inflight[E1000_TX_RING_COUNT];
    uint8_t mac[6];
};

static struct e1000_state e1000;

enum e1000_error {
    E1000_ERROR_NONE = 0,
    E1000_ERROR_NOT_FOUND,
    E1000_ERROR_PCI_CONFIG,
    E1000_ERROR_UNSUPPORTED_BAR,
    E1000_ERROR_MMIO_MAP,
    E1000_ERROR_DMA_MEMORY,
    E1000_ERROR_PCI_ENABLE,
    E1000_ERROR_MMIO_UNRESPONSIVE,
    E1000_ERROR_RESET_TIMEOUT,
    E1000_ERROR_EEPROM_TIMEOUT,
    E1000_ERROR_INVALID_MAC,
    E1000_ERROR_DMA_QUARANTINED,
    E1000_ERROR_MAPPING_FAULT
};

static uint32_t reg_read(uint32_t offset) {
    if (e1000.registers == NULL || offset >= E1000_REG_WINDOW || (offset & 3u) != 0u)
        return 0xFFFFFFFFu;
    uint32_t value = e1000.registers[offset / 4u];
    __asm__ volatile ("lfence" ::: "memory");
    return value;
}

static void reg_write(uint32_t offset, uint32_t value) {
    if (e1000.registers == NULL || offset >= E1000_REG_WINDOW || (offset & 3u) != 0u)
        return;
    __asm__ volatile ("sfence" ::: "memory");
    e1000.registers[offset / 4u] = value;
    (void)e1000.registers[E1000_STATUS / 4u]; /* posted-write flush */
}

static bool valid_mac(const uint8_t mac[6]) {
    uint8_t any = 0u;
    for (size_t i = 0; i < 6u; ++i) any |= mac[i];
    return any != 0u && (mac[0] & 1u) == 0u;
}

static bool find_card(xa_pci_device_t *found) {
    xa_pci_device_t devices[XA_PCI_MAX_DEVICES];
    xa_pci_scan_stats_t stats;
    if (found == NULL || !xa_pci_scan(devices, XA_PCI_MAX_DEVICES, &stats)) return false;
    for (size_t i = 0; i < stats.stored_devices; ++i) {
        if (devices[i].vendor_id == E1000_VENDOR_ID && devices[i].device_id == E1000_DEVICE_ID &&
            devices[i].class_code == 0x02u) {
            *found = devices[i];
            return true;
        }
    }
    return false;
}

static bool map_registers(uint64_t bar_base) {
    uint64_t page = bar_base & ~(uint64_t)(XA_PAGE_SIZE - 1u);
    size_t offset = (size_t)(bar_base & (XA_PAGE_SIZE - 1u));
    if (page < 0x100000u || offset > XA_PAGE_SIZE - 4u ||
        bar_base > 0x000FFFFFFFFFF000ULL - E1000_REG_WINDOW) return false;
    size_t needed = offset + E1000_REG_WINDOW;
    size_t rounded = (needed + XA_PAGE_SIZE - 1u) & ~(size_t)(XA_PAGE_SIZE - 1u);
    if (rounded == 0u || rounded > 0x20000u || pmm_range_overlaps_usable(page, rounded)) return false;
    if (!vm_map_mmio_range(E1000_MMIO_VIRTUAL_BASE, page, rounded)) return false;
    e1000.mmio_physical_page = page;
    e1000.mmio_virtual_page = E1000_MMIO_VIRTUAL_BASE;
    e1000.mmio_mapping_length = rounded;
    e1000.mmio_offset = offset;
    e1000.registers = (volatile uint32_t *)(uintptr_t)(E1000_MMIO_VIRTUAL_BASE + offset);
    e1000.mmio_mapped = true;
    return true;
}

static bool allocate_dma(void) {
    e1000.dma_physical = pmm_alloc_pages(E1000_DMA_PAGES);
    if (e1000.dma_physical == 0u) return false;
    uint64_t bytes = (uint64_t)E1000_DMA_PAGES * XA_PAGE_SIZE;
    if (e1000.dma_physical >= 0x100000000ULL ||
        bytes > 0x100000000ULL - e1000.dma_physical) return false;
    e1000.dma_virtual = (uint8_t *)pmm_phys_to_virt(e1000.dma_physical);
    if (e1000.dma_virtual == NULL) return false;

    e1000.rx_descriptors = (volatile struct e1000_rx_desc *)e1000.dma_virtual;
    e1000.tx_descriptors = (volatile struct e1000_tx_desc *)(e1000.dma_virtual + XA_PAGE_SIZE);
    e1000.rx_buffers = e1000.dma_virtual + 2u * XA_PAGE_SIZE;
    e1000.tx_buffers = e1000.rx_buffers + E1000_RX_RING_COUNT * E1000_BUFFER_SIZE;

    for (size_t i = 0; i < E1000_RX_RING_COUNT; ++i) {
        uint64_t buffer_phys = e1000.dma_physical + 2u * XA_PAGE_SIZE +
                               (uint64_t)i * E1000_BUFFER_SIZE;
        e1000.rx_descriptors[i].buffer_address = buffer_phys;
        e1000.rx_descriptors[i].length = 0u;
        e1000.rx_descriptors[i].checksum = 0u;
        e1000.rx_descriptors[i].status = 0u;
        e1000.rx_descriptors[i].errors = 0u;
        e1000.rx_descriptors[i].special = 0u;
    }
    for (size_t i = 0; i < E1000_TX_RING_COUNT; ++i) {
        uint64_t buffer_phys = e1000.dma_physical + 2u * XA_PAGE_SIZE +
            (uint64_t)E1000_RX_RING_COUNT * E1000_BUFFER_SIZE +
            (uint64_t)i * E1000_BUFFER_SIZE;
        e1000.tx_descriptors[i].buffer_address = buffer_phys;
        e1000.tx_descriptors[i].length = 0u;
        e1000.tx_descriptors[i].checksum_offset = 0u;
        e1000.tx_descriptors[i].command = 0u;
        e1000.tx_descriptors[i].status = XA_E1000_TXD_STAT_DD;
        e1000.tx_descriptors[i].checksum_start = 0u;
        e1000.tx_descriptors[i].special = 0u;
        e1000.tx_inflight[i] = false;
    }
    e1000.rx_head = 0u;
    e1000.tx_tail = 0u;
    __asm__ volatile ("mfence" ::: "memory");
    return true;
}

static void release_dma(void) {
    if (e1000.dma_physical != 0u) (void)pmm_free_pages(e1000.dma_physical, E1000_DMA_PAGES);
    e1000.dma_physical = 0u;
    e1000.dma_virtual = NULL;
    e1000.rx_descriptors = NULL;
    e1000.tx_descriptors = NULL;
    e1000.rx_buffers = NULL;
    e1000.tx_buffers = NULL;
}

static bool disable_bus_master(void) {
    if (!e1000.pci_command_changed) return true;
    uint16_t safe_command = (uint16_t)(e1000.original_pci_command & (uint16_t)~PCI_COMMAND_BME);
    if (!xa_pci_config_write16(e1000.bus, e1000.device, e1000.function, 0x04u, safe_command))
        return false;
    uint32_t verify = 0xFFFFFFFFu;
    if (!xa_pci_config_read32(e1000.bus, e1000.device, e1000.function, 0x04u, &verify))
        return false;
    if (((uint16_t)verify & PCI_COMMAND_BME) != 0u) return false;
    e1000.pci_command_changed = false;
    return true;
}

static void unmap_registers(void) {
    if (!e1000.mmio_mapped) return;
    if (!vm_unmap_mmio_range(e1000.mmio_virtual_page, e1000.mmio_mapping_length)) {
        e1000.mapping_fault = true;
        return;
    }
    e1000.mmio_mapped = false;
    e1000.registers = NULL;
    e1000.mmio_physical_page = 0u;
    e1000.mmio_virtual_page = 0u;
    e1000.mmio_mapping_length = 0u;
    e1000.mmio_offset = 0u;
}

static void stop_hardware(void) {
    if (e1000.registers != NULL && e1000.pci_command_changed) {
        reg_write(E1000_IMC, 0xFFFFFFFFu);
        reg_write(E1000_RCTL, 0u);
        reg_write(E1000_TCTL, 0u);
        (void)reg_read(E1000_STATUS);
    }
    e1000.up = false;
    if (!disable_bus_master()) {
        e1000.dma_quarantined = true;
        return; /* DMA ownership is uncertain: retain rings and MMIO mapping. */
    }
    e1000.dma_quarantined = false;
    release_dma();
    unmap_registers();
}

static bool enable_pci_memory_decode(const xa_pci_device_t *card, uint16_t *original_command) {
    uint32_t command_status = 0u;
    if (!xa_pci_config_read32(card->bus, card->device, card->function, 0x04u, &command_status))
        return false;
    *original_command = (uint16_t)command_status;
    e1000.original_pci_command = *original_command;
    e1000.bus = card->bus;
    e1000.device = card->device;
    e1000.function = card->function;

    /* Turn on only memory decoding first. Bus mastering remains disabled
     * until rings and their bounded DMA buffers are fully initialized. */
    uint16_t prepared = (uint16_t)((*original_command | PCI_COMMAND_MSE) &
                                   (uint16_t)~PCI_COMMAND_BME);
    if (!xa_pci_config_write16(card->bus, card->device, card->function, 0x04u, prepared))
        return false;
    e1000.pci_command_changed = true;
    uint32_t verify = 0xFFFFFFFFu;
    if (!xa_pci_config_read32(card->bus, card->device, card->function, 0x04u, &verify))
        return false;
    return (((uint16_t)verify & PCI_COMMAND_MSE) != 0u) &&
           (((uint16_t)verify & PCI_COMMAND_BME) == 0u);
}

static bool enable_bus_master(void) {
    uint16_t command = (uint16_t)(e1000.original_pci_command | PCI_COMMAND_MSE | PCI_COMMAND_BME);
    if (!xa_pci_config_write16(e1000.bus, e1000.device, e1000.function, 0x04u, command))
        return false;
    uint32_t verify = 0xFFFFFFFFu;
    if (!xa_pci_config_read32(e1000.bus, e1000.device, e1000.function, 0x04u, &verify))
        return false;
    return (((uint16_t)verify & (PCI_COMMAND_MSE | PCI_COMMAND_BME)) ==
            (PCI_COMMAND_MSE | PCI_COMMAND_BME));
}

static bool reset_controller(void) {
    uint32_t ctrl = reg_read(E1000_CTRL);
    uint32_t status = reg_read(E1000_STATUS);
    if (ctrl == 0xFFFFFFFFu || status == 0xFFFFFFFFu) {
        e1000.last_error = E1000_ERROR_MMIO_UNRESPONSIVE;
        return false;
    }
    reg_write(E1000_IMC, 0xFFFFFFFFu);
    reg_write(E1000_CTRL, ctrl | E1000_CTRL_RST);
    bool done = false;
    for (uint32_t i = 0u; i < E1000_POLL_LIMIT; ++i) {
        uint32_t value = reg_read(E1000_CTRL);
        if (value == 0xFFFFFFFFu) {
            e1000.last_error = E1000_ERROR_MMIO_UNRESPONSIVE;
            return false;
        }
        if ((value & E1000_CTRL_RST) == 0u) { done = true; break; }
        __asm__ volatile ("pause");
    }
    if (!done) {
        e1000.last_error = E1000_ERROR_RESET_TIMEOUT;
        return false;
    }
    reg_write(E1000_IMC, 0xFFFFFFFFu);
    (void)reg_read(E1000_STATUS);

    /* EEPROM auto-read supplies the factory MAC address in RAL0/RAH0.
     * Do not consume those registers before AUTO_RD reports completion. */
    bool eeprom_ready = false;
    for (uint32_t i = 0u; i < E1000_POLL_LIMIT; ++i) {
        uint32_t eecd = reg_read(E1000_EECD);
        if (eecd == 0xFFFFFFFFu) {
            e1000.last_error = E1000_ERROR_MMIO_UNRESPONSIVE;
            return false;
        }
        if ((eecd & E1000_EECD_AUTO_RD) != 0u) { eeprom_ready = true; break; }
        __asm__ volatile ("pause");
    }
    if (!eeprom_ready) {
        e1000.last_error = E1000_ERROR_EEPROM_TIMEOUT;
        return false;
    }
    return true;
}

static bool read_mac(void) {
    uint32_t ral = reg_read(E1000_RAL0);
    uint32_t rah = reg_read(E1000_RAH0);
    if (ral == 0xFFFFFFFFu || rah == 0xFFFFFFFFu || (rah & E1000_RAH_AV) == 0u) {
        e1000.last_error = E1000_ERROR_INVALID_MAC;
        return false;
    }
    e1000.mac[0] = (uint8_t)ral;
    e1000.mac[1] = (uint8_t)(ral >> 8);
    e1000.mac[2] = (uint8_t)(ral >> 16);
    e1000.mac[3] = (uint8_t)(ral >> 24);
    e1000.mac[4] = (uint8_t)rah;
    e1000.mac[5] = (uint8_t)(rah >> 8);
    if (!valid_mac(e1000.mac)) {
        e1000.last_error = E1000_ERROR_INVALID_MAC;
        return false;
    }
    return true;
}

static bool setup_rings(void) {
    uint64_t rx_phys = e1000.dma_physical;
    uint64_t tx_phys = e1000.dma_physical + XA_PAGE_SIZE;
    reg_write(E1000_RCTL, 0u);
    reg_write(E1000_TCTL, 0u);

    reg_write(E1000_RDBAL, (uint32_t)rx_phys);
    reg_write(E1000_RDBAH, (uint32_t)(rx_phys >> 32));
    reg_write(E1000_RDLEN, E1000_RX_RING_COUNT * sizeof(struct e1000_rx_desc));
    reg_write(E1000_RDH, 0u);
    reg_write(E1000_RDT, E1000_RX_RING_COUNT - 1u);

    reg_write(E1000_TDBAL, (uint32_t)tx_phys);
    reg_write(E1000_TDBAH, (uint32_t)(tx_phys >> 32));
    reg_write(E1000_TDLEN, E1000_TX_RING_COUNT * sizeof(struct e1000_tx_desc));
    reg_write(E1000_TDH, 0u);
    reg_write(E1000_TDT, 0u);

    /* Disable every multicast hash entry: no promiscuous receive mode. */
    for (uint32_t offset = 0u; offset < 128u * 4u; offset += 4u)
        reg_write(E1000_MTA + offset, 0u);

    /* 82543/82545 copper defaults: IPGT=8, IPGR1=8, IPGR2=6. */
    reg_write(E1000_TIPG, 8u | (8u << 10) | (6u << 20));
    uint32_t ctrl = reg_read(E1000_CTRL);
    if (ctrl == 0xFFFFFFFFu) return false;
    reg_write(E1000_CTRL, ctrl | E1000_CTRL_SLU);

    /* Read back the programmed ring bases and lengths before permitting DMA. */
    if (reg_read(E1000_RDBAL) != (uint32_t)rx_phys ||
        reg_read(E1000_RDBAH) != (uint32_t)(rx_phys >> 32) ||
        reg_read(E1000_RDLEN) != E1000_RX_RING_COUNT * sizeof(struct e1000_rx_desc) ||
        reg_read(E1000_TDBAL) != (uint32_t)tx_phys ||
        reg_read(E1000_TDBAH) != (uint32_t)(tx_phys >> 32) ||
        reg_read(E1000_TDLEN) != E1000_TX_RING_COUNT * sizeof(struct e1000_tx_desc) ||
        (reg_read(E1000_CTRL) & E1000_CTRL_SLU) == 0u) return false;
    return reg_read(E1000_STATUS) != 0xFFFFFFFFu;
}

static bool enable_engines(void) {
    reg_write(E1000_TCTL, E1000_TCTL_EN | E1000_TCTL_PSP | (15u << 4) | (64u << 12));
    reg_write(E1000_RCTL, E1000_RCTL_EN | E1000_RCTL_BAM | E1000_RCTL_SECRC);
    uint32_t tctl = reg_read(E1000_TCTL);
    uint32_t rctl = reg_read(E1000_RCTL);
    (void)reg_read(E1000_STATUS);
    return tctl != 0xFFFFFFFFu && rctl != 0xFFFFFFFFu &&
           (tctl & E1000_TCTL_EN) != 0u && (rctl & E1000_RCTL_EN) != 0u;
}

bool xa_e1000_start(void) {
    if (e1000.up) return true;
    if (e1000.dma_quarantined) {
        e1000.last_error = E1000_ERROR_DMA_QUARANTINED;
        return false;
    }
    if (e1000.mapping_fault) {
        e1000.last_error = E1000_ERROR_MAPPING_FAULT;
        return false;
    }
    e1000.last_error = E1000_ERROR_NONE;

    xa_pci_device_t card;
    if (!find_card(&card)) {
        e1000.last_error = E1000_ERROR_NOT_FOUND;
        return false;
    }

    uint32_t bar_low = 0u, bar_high = 0u;
    if (!xa_pci_config_read32(card.bus, card.device, card.function, 0x10u, &bar_low)) {
        e1000.last_error = E1000_ERROR_PCI_CONFIG;
        return false;
    }
    uint32_t bar_type = (bar_low >> 1) & 3u;
    if (bar_type == 2u &&
        !xa_pci_config_read32(card.bus, card.device, card.function, 0x14u, &bar_high)) {
        e1000.last_error = E1000_ERROR_PCI_CONFIG;
        return false;
    }
    uint64_t bar_base = 0u;
    if (!xa_e1000_decode_mmio_bar(bar_low, bar_high, &bar_base)) {
        e1000.last_error = E1000_ERROR_UNSUPPORTED_BAR;
        return false;
    }
    if (!map_registers(bar_base)) {
        e1000.last_error = E1000_ERROR_MMIO_MAP;
        return false;
    }

    if (!allocate_dma()) {
        e1000.last_error = E1000_ERROR_DMA_MEMORY;
        goto fail_before_busmaster;
    }
    uint16_t original = 0u;
    if (!enable_pci_memory_decode(&card, &original)) {
        e1000.last_error = E1000_ERROR_PCI_ENABLE;
        goto fail;
    }
    if (!reset_controller()) goto fail;
    if (!read_mac()) goto fail;
    if (!setup_rings()) {
        e1000.last_error = E1000_ERROR_MMIO_UNRESPONSIVE;
        goto fail;
    }
    if (!enable_bus_master()) {
        e1000.last_error = E1000_ERROR_PCI_ENABLE;
        goto fail;
    }
    if (!enable_engines()) {
        e1000.last_error = E1000_ERROR_MMIO_UNRESPONSIVE;
        goto fail;
    }
    e1000.up = true;
    e1000.last_error = E1000_ERROR_NONE;
    return true;

fail:
    stop_hardware();
    if (e1000.dma_quarantined) e1000.last_error = E1000_ERROR_DMA_QUARANTINED;
    return false;
fail_before_busmaster:
    release_dma();
    unmap_registers();
    return false;
}

void xa_e1000_stop(void) {
    if (e1000.up || e1000.pci_command_changed || e1000.dma_physical != 0u || e1000.mmio_mapped)
        stop_hardware();
}

bool xa_e1000_is_up(void) { return e1000.up; }
bool xa_e1000_is_dma_quarantined(void) { return e1000.dma_quarantined; }
const char *xa_e1000_last_error(void) {
    switch (e1000.last_error) {
        case E1000_ERROR_NONE: return "none";
        case E1000_ERROR_NOT_FOUND: return "PCI 8086:100F not found";
        case E1000_ERROR_PCI_CONFIG: return "PCI configuration read failed";
        case E1000_ERROR_UNSUPPORTED_BAR: return "BAR0 is not a supported memory BAR";
        case E1000_ERROR_MMIO_MAP: return "MMIO mapping rejected (range/cache/VA conflict)";
        case E1000_ERROR_DMA_MEMORY: return "could not allocate contiguous DMA memory below 4 GiB";
        case E1000_ERROR_PCI_ENABLE: return "PCI memory/bus-master enable verification failed";
        case E1000_ERROR_MMIO_UNRESPONSIVE: return "MMIO registers returned all-ones";
        case E1000_ERROR_RESET_TIMEOUT: return "controller reset timed out";
        case E1000_ERROR_EEPROM_TIMEOUT: return "EEPROM auto-read did not complete";
        case E1000_ERROR_INVALID_MAC: return "RAL0/RAH0 did not contain a valid unicast MAC";
        case E1000_ERROR_DMA_QUARANTINED: return "DMA stop could not be verified; reboot required";
        case E1000_ERROR_MAPPING_FAULT: return "MMIO unmap failed; restart refused";
        default: return "unknown initialization error";
    }
}
bool xa_e1000_get_link(void) { return e1000.up && (reg_read(E1000_STATUS) & E1000_STATUS_LU) != 0u; }

bool xa_e1000_get_mac(uint8_t mac[6]) {
    if (!e1000.up || mac == NULL) return false;
    for (size_t i = 0; i < 6u; ++i) mac[i] = e1000.mac[i];
    return true;
}

bool xa_e1000_send(const void *frame, size_t length) {
    if (!e1000.up || frame == NULL || length < 14u || length > 1518u) return false;
    uint8_t slot = e1000.tx_tail;
    volatile struct e1000_tx_desc *descriptor = &e1000.tx_descriptors[slot];
    if (e1000.tx_inflight[slot]) {
        bool completed = false;
        for (uint32_t i = 0u; i < E1000_POLL_LIMIT; ++i) {
            uint8_t status = descriptor->status;
            __asm__ volatile ("lfence" ::: "memory");
            if (xa_e1000_tx_dma_complete(status)) { completed = true; break; }
            __asm__ volatile ("pause");
        }
        if (!completed) return false;
        e1000.tx_inflight[slot] = false;
    }

    uint8_t *target = e1000.tx_buffers + (size_t)slot * E1000_BUFFER_SIZE;
    const uint8_t *source = (const uint8_t *)frame;
    for (size_t i = 0; i < length; ++i) target[i] = source[i];
    descriptor->length = (uint16_t)length;
    descriptor->checksum_offset = 0u;
    descriptor->command = E1000_TXD_EOP | E1000_TXD_IFCS | E1000_TXD_RS;
    descriptor->status = 0u;
    descriptor->checksum_start = 0u;
    descriptor->special = 0u;
    __asm__ volatile ("mfence" ::: "memory");

    e1000.tx_inflight[slot] = true;
    e1000.tx_tail = (uint8_t)((slot + 1u) % E1000_TX_RING_COUNT);
    reg_write(E1000_TDT, e1000.tx_tail);

    bool completed = false;
    uint8_t final_status = 0u;
    for (uint32_t i = 0u; i < E1000_POLL_LIMIT; ++i) {
        final_status = descriptor->status;
        __asm__ volatile ("lfence" ::: "memory");
        if (xa_e1000_tx_dma_complete(final_status)) { completed = true; break; }
        __asm__ volatile ("pause");
    }
    if (!completed) return false; /* Retain this descriptor until hardware returns DD. */
    e1000.tx_inflight[slot] = false;
    return xa_e1000_tx_success(final_status);
}

bool xa_e1000_receive(void *frame, size_t capacity, size_t *length_out) {
    if (!e1000.up || frame == NULL || length_out == NULL || capacity == 0u) return false;
    volatile struct e1000_rx_desc *descriptor = &e1000.rx_descriptors[e1000.rx_head];
    uint8_t status = descriptor->status;
    if (!xa_e1000_rx_descriptor_done(status)) return false;
    __asm__ volatile ("lfence" ::: "memory");

    uint16_t length = descriptor->length;
    uint8_t errors = descriptor->errors;
    bool good = xa_e1000_rx_packet_complete(status) && errors == 0u &&
                xa_e1000_rx_length_valid(length, capacity);
    if (good) {
        const uint8_t *source = e1000.rx_buffers + (size_t)e1000.rx_head * E1000_BUFFER_SIZE;
        uint8_t *destination = (uint8_t *)frame;
        for (size_t i = 0; i < length; ++i) destination[i] = source[i];
        *length_out = length;
    }

    descriptor->length = 0u;
    descriptor->checksum = 0u;
    descriptor->errors = 0u;
    descriptor->special = 0u;
    descriptor->status = 0u;
    __asm__ volatile ("mfence" ::: "memory");
    uint8_t rearmed = e1000.rx_head;
    e1000.rx_head = (uint8_t)((e1000.rx_head + 1u) % E1000_RX_RING_COUNT);
    reg_write(E1000_RDT, rearmed);
    return good;
}
