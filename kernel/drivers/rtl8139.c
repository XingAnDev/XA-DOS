#include "xa.h"
#include "xa_memory.h"
#include "xa_pci.h"
#include "xa_rtl8139.h"
#include "xa_rtl8139_status.h"

#define RTL_VENDOR 0x10ECu
#define RTL_DEVICE 0x8139u
#define RTL_RX_RING_SIZE 32768u
#define RTL_RX_ALLOC_PAGES 9u
#define RTL_TX_ALLOC_PAGES 2u
#define RTL_TX_BUFFER_SIZE 2048u
#define RTL_TX_SLOTS 4u
#define RTL_POLL_LIMIT 300000u

#define RTL_IDR0 0x00u
#define RTL_TSD0 0x10u
#define RTL_TSAD0 0x20u
#define RTL_RBSTART 0x30u
#define RTL_COMMAND 0x37u
#define RTL_CAPR 0x38u
#define RTL_IMR 0x3Cu
#define RTL_ISR 0x3Eu
#define RTL_TCR 0x40u
#define RTL_RCR 0x44u
#define RTL_CONFIG1 0x52u

struct rtl_state {
    bool up;
    uint16_t io_base;
    uint8_t bus, device, function;
    uint64_t rx_phys, tx_phys;
    uint8_t *rx_buffer;
    uint8_t *tx_buffers;
    uint16_t rx_offset;
    uint8_t tx_slot;
    bool tx_busy[RTL_TX_SLOTS];
    uint8_t mac[6];
    uint16_t original_pci_command;
    bool pci_command_changed;
    bool dma_quarantined;
};
static struct rtl_state rtl;

static void out8(uint16_t reg, uint8_t value) { arch_outb((uint16_t)(rtl.io_base + reg), value); }
static uint8_t in8(uint16_t reg) { return arch_inb((uint16_t)(rtl.io_base + reg)); }
static void out16(uint16_t reg, uint16_t value) { arch_outw((uint16_t)(rtl.io_base + reg), value); }
static void out32(uint16_t reg, uint32_t value) { arch_outl((uint16_t)(rtl.io_base + reg), value); }

static uint16_t le16(const uint8_t *p) { return (uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8); }
static void ring_copy_out(uint16_t offset, uint8_t *destination, size_t length) {
    for (size_t i = 0; i < length; ++i) destination[i] = rtl.rx_buffer[(offset + i) % RTL_RX_RING_SIZE];
}
static bool valid_mac(const uint8_t mac[6]) {
    uint8_t any = 0u;
    for (size_t i = 0; i < 6u; ++i) any |= mac[i];
    return any != 0u && (mac[0] & 1u) == 0u;
}

static void release_dma(void) {
    if (rtl.rx_phys != 0u) (void)pmm_free_pages(rtl.rx_phys, RTL_RX_ALLOC_PAGES);
    if (rtl.tx_phys != 0u) (void)pmm_free_pages(rtl.tx_phys, RTL_TX_ALLOC_PAGES);
    rtl.rx_phys = 0u; rtl.tx_phys = 0u;
    rtl.rx_buffer = NULL; rtl.tx_buffers = NULL;
}
/* Disable PCI bus mastering before freeing any memory the NIC could DMA to.
 * On verification failure, the buffers are deliberately quarantined (leaked)
 * and the driver refuses to restart until reboot. Memory safety wins over
 * recovering a few pages after an uncertain hardware stop. */
static bool disable_bus_master(void) {
    if (!rtl.pci_command_changed) return true;
    uint16_t safe_command = (uint16_t)(rtl.original_pci_command & (uint16_t)~0x0004u);
    if (!xa_pci_config_write16(rtl.bus, rtl.device, rtl.function, 0x04u, safe_command))
        return false;
    uint32_t verify = 0xFFFFFFFFu;
    if (!xa_pci_config_read32(rtl.bus, rtl.device, rtl.function, 0x04u, &verify))
        return false;
    if (((uint16_t)verify & 0x0004u) != 0u) return false;
    rtl.pci_command_changed = false;
    return true;
}

static void stop_hardware(void) {
    if (rtl.up || rtl.pci_command_changed) {
        out16(RTL_IMR, 0u);
        out8(RTL_COMMAND, 0u);
        (void)in8(RTL_COMMAND); /* flush the port-I/O sequence */
    }
    rtl.up = false;
    if (!disable_bus_master()) {
        rtl.dma_quarantined = true;
        return; /* never free memory while DMA might still be possible */
    }
    rtl.dma_quarantined = false; /* a later verified stop may safely clear quarantine */
    release_dma();
}

static bool find_card(xa_pci_device_t *found) {
    xa_pci_device_t devices[XA_PCI_MAX_DEVICES];
    xa_pci_scan_stats_t stats;
    if (!xa_pci_scan(devices, XA_PCI_MAX_DEVICES, &stats)) return false;
    for (size_t i = 0; i < stats.stored_devices; ++i) {
        if (devices[i].vendor_id == RTL_VENDOR && devices[i].device_id == RTL_DEVICE) {
            *found = devices[i]; return true;
        }
    }
    return false;
}

bool xa_rtl8139_start(void) {
    if (rtl.up) return true;
    if (rtl.dma_quarantined) return false;
    release_dma();
    xa_pci_device_t card;
    if (!find_card(&card)) return false;
    uint32_t bar0 = 0u, command_status = 0u;
    if (!xa_pci_config_read32(card.bus, card.device, card.function, 0x10u, &bar0) ||
        !xa_pci_config_read32(card.bus, card.device, card.function, 0x04u, &command_status)) return false;
    if ((bar0 & 1u) == 0u) return false;
    uint32_t io = bar0 & ~3u;
    if (io == 0u || io > 0xFF00u) return false;

    rtl.io_base = (uint16_t)io; rtl.bus = card.bus; rtl.device = card.device; rtl.function = card.function;
    rtl.original_pci_command = (uint16_t)command_status;
    rtl.pci_command_changed = false;
    rtl.rx_phys = pmm_alloc_pages(RTL_RX_ALLOC_PAGES);
    if (rtl.rx_phys == 0u) goto fail;
    rtl.tx_phys = pmm_alloc_pages(RTL_TX_ALLOC_PAGES);
    if (rtl.tx_phys == 0u) goto fail;
    if (rtl.rx_phys + RTL_RX_ALLOC_PAGES * XA_PAGE_SIZE > 0x100000000ULL ||
        rtl.tx_phys + RTL_TX_ALLOC_PAGES * XA_PAGE_SIZE > 0x100000000ULL) goto fail;
    rtl.rx_buffer = (uint8_t *)pmm_phys_to_virt(rtl.rx_phys);
    rtl.tx_buffers = (uint8_t *)pmm_phys_to_virt(rtl.tx_phys);
    if (rtl.rx_buffer == NULL || rtl.tx_buffers == NULL) goto fail;
    for (size_t i = 0; i < RTL_RX_ALLOC_PAGES * XA_PAGE_SIZE; ++i) rtl.rx_buffer[i] = 0u;
    for (size_t i = 0; i < RTL_TX_ALLOC_PAGES * XA_PAGE_SIZE; ++i) rtl.tx_buffers[i] = 0u;

    uint16_t command = (uint16_t)(rtl.original_pci_command | 0x0005u);
    if (!xa_pci_config_write16(card.bus, card.device, card.function, 0x04u, command)) goto fail;
    rtl.pci_command_changed = true;

    out8(RTL_COMMAND, 0u);
    out8(RTL_CONFIG1, 0x00u);
    out8(RTL_COMMAND, 0x10u);
    bool reset_done = false;
    for (uint32_t i = 0; i < RTL_POLL_LIMIT; ++i) {
        if ((in8(RTL_COMMAND) & 0x10u) == 0u) { reset_done = true; break; }
        __asm__ volatile("pause");
    }
    if (!reset_done) goto fail;

    for (size_t i = 0; i < 6u; ++i) rtl.mac[i] = in8((uint16_t)(RTL_IDR0 + i));
    if (!valid_mac(rtl.mac)) goto fail;

    out32(RTL_RBSTART, (uint32_t)rtl.rx_phys);
    out16(RTL_CAPR, 0xFFF0u);
    out16(RTL_IMR, 0u); /* polling mode: no IRQ dependency */
    out16(RTL_ISR, 0xFFFFu);
    out32(RTL_TCR, 0x03000700u);
    /* Accept physical, multicast and broadcast frames; use a bounded 32 KiB ring. */
    out32(RTL_RCR, (2u << 11) | (6u << 8) | (1u << 7) |
                  (1u << 3) | (1u << 2) | (1u << 1));
    for (size_t i = 0; i < RTL_TX_SLOTS; ++i) {
        out32((uint16_t)(RTL_TSAD0 + i * 4u), (uint32_t)(rtl.tx_phys + i * RTL_TX_BUFFER_SIZE));
        rtl.tx_busy[i] = false;
    }
    rtl.rx_offset = 0u; rtl.tx_slot = 0u;
    out8(RTL_COMMAND, 0x0Cu); /* receiver + transmitter enable */
    rtl.up = true;
    return true;

fail:
    stop_hardware();
    return false;
}

void xa_rtl8139_stop(void) {
    if (rtl.up || rtl.pci_command_changed || rtl.rx_phys != 0u || rtl.tx_phys != 0u)
        stop_hardware();
}

bool xa_rtl8139_is_up(void) { return rtl.up; }
bool xa_rtl8139_is_dma_quarantined(void) { return rtl.dma_quarantined; }
bool xa_rtl8139_get_mac(uint8_t mac[6]) {
    if (!rtl.up || mac == NULL) return false;
    for (size_t i = 0; i < 6u; ++i) mac[i] = rtl.mac[i];
    return true;
}

bool xa_rtl8139_send(const void *frame, size_t length) {
    if (!rtl.up || frame == NULL || length < 14u || length > 1518u) return false;
    uint8_t slot = rtl.tx_slot;
    uint16_t tsd = (uint16_t)(RTL_TSD0 + slot * 4u);
    if (rtl.tx_busy[slot]) {
        bool dma_done = false;
        for (uint32_t i = 0; i < RTL_POLL_LIMIT; ++i) {
            uint32_t status = arch_inl((uint16_t)(rtl.io_base + tsd));
            if (xa_rtl8139_tx_dma_complete(status)) { dma_done = true; break; }
            __asm__ volatile("pause");
        }
        if (!dma_done) return false; /* never overwrite a buffer still read by DMA */
        rtl.tx_busy[slot] = false;
    }
    uint8_t *target = rtl.tx_buffers + (size_t)slot * RTL_TX_BUFFER_SIZE;
    const uint8_t *source = (const uint8_t *)frame;
    for (size_t i = 0; i < length; ++i) target[i] = source[i];
    if (length < 60u) for (size_t i = length; i < 60u; ++i) target[i] = 0u;
    out32(tsd, (uint32_t)((length < 60u ? 60u : length) | (0x3Fu << 16)));
    rtl.tx_busy[slot] = true;
    rtl.tx_slot = (uint8_t)((slot + 1u) % RTL_TX_SLOTS);
    bool dma_done = false;
    bool transmitted = false;
    for (uint32_t i = 0; i < RTL_POLL_LIMIT; ++i) {
        uint32_t status = arch_inl((uint16_t)(rtl.io_base + tsd));
        if (xa_rtl8139_tx_dma_complete(status)) dma_done = true;
        if (xa_rtl8139_tx_success(status)) { transmitted = true; break; }
        __asm__ volatile("pause");
    }
    if (dma_done) rtl.tx_busy[slot] = false;
    /* OWN alone only releases the host DMA buffer; TOK is required for success. */
    return transmitted;
}

bool xa_rtl8139_receive(void *frame, size_t capacity, size_t *length_out) {
    if (!rtl.up || frame == NULL || length_out == NULL || capacity == 0u) return false;
    uint8_t command = in8(RTL_COMMAND);
    if ((command & 1u) != 0u) return false; /* ring empty */
    uint8_t header[4]; ring_copy_out(rtl.rx_offset, header, sizeof(header));
    uint16_t status = le16(header);
    uint16_t wire_length = le16(header + 2);
    if (wire_length < 64u || wire_length > 1522u) {
        /* An impossible length makes the ring offset untrustworthy. */
        xa_rtl8139_stop();
        return false;
    }
    if (!xa_rtl8139_rx_status_good(status)) {
        /* A bad frame is not a corrupt ring: discard it and continue safely. */
        rtl.rx_offset = (uint16_t)((rtl.rx_offset + 4u + wire_length + 3u) & ~3u);
        rtl.rx_offset = (uint16_t)(rtl.rx_offset % RTL_RX_RING_SIZE);
        out16(RTL_CAPR, (uint16_t)(rtl.rx_offset - 16u));
        return false;
    }
    size_t packet_length = (size_t)wire_length - 4u; /* strip Ethernet FCS */
    if (packet_length > capacity) {
        rtl.rx_offset = (uint16_t)((rtl.rx_offset + 4u + wire_length + 3u) & ~3u);
        rtl.rx_offset = (uint16_t)(rtl.rx_offset % RTL_RX_RING_SIZE);
        out16(RTL_CAPR, (uint16_t)(rtl.rx_offset - 16u));
        return false;
    }
    ring_copy_out((uint16_t)((rtl.rx_offset + 4u) % RTL_RX_RING_SIZE), (uint8_t *)frame, packet_length);
    rtl.rx_offset = (uint16_t)((rtl.rx_offset + 4u + wire_length + 3u) & ~3u);
    rtl.rx_offset = (uint16_t)(rtl.rx_offset % RTL_RX_RING_SIZE);
    out16(RTL_CAPR, (uint16_t)(rtl.rx_offset - 16u));
    *length_out = packet_length;
    return true;
}
