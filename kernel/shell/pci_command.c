#include "xa.h"
#include "xa_pci.h"

#define PCI_DISPLAY_ROWS 8u

static void write_hex(uint32_t value, uint8_t digits) {
    static const char hex[] = "0123456789ABCDEF";
    for (int shift = (int)(digits - 1u) * 4; shift >= 0; shift -= 4) {
        terminal_putc(hex[(value >> (unsigned)shift) & 0x0fu]);
    }
}

static const char *class_name(uint8_t class_code, uint8_t subclass) {
    switch (class_code) {
        case 0x01u:
            if (subclass == 0x06u) return "SATA STORAGE";
            if (subclass == 0x08u) return "NVME STORAGE";
            return "MASS STORAGE";
        case 0x02u: return "NETWORK";
        case 0x03u: return "DISPLAY";
        case 0x04u: return "MULTIMEDIA";
        case 0x06u:
            if (subclass == 0x04u) return "PCI BRIDGE";
            return "BRIDGE";
        case 0x0cu:
            if (subclass == 0x03u) return "USB CONTROLLER";
            return "SERIAL BUS";
        default: return "OTHER DEVICE";
    }
}

void xa_pci_show(void) {
    xa_pci_device_t devices[XA_PCI_MAX_DEVICES];
    xa_pci_scan_stats_t stats;
    if (!xa_pci_scan(devices, XA_PCI_MAX_DEVICES, &stats)) {
        terminal_write("PCI SCAN FAILED: CONFIG READ ERROR.\n");
        return;
    }
    if (stats.total_devices == 0u) {
        terminal_write("NO PCI FUNCTIONS FOUND ON DISCOVERED BUSES.\n");
        terminal_write("PCI CONFIGURATION MECHANISM #1 MAY BE UNAVAILABLE.\n");
        return;
    }

    size_t page = 0u;
    size_t page_count = ((size_t)stats.stored_devices + PCI_DISPLAY_ROWS - 1u) / PCI_DISPLAY_ROWS;
    if (page_count == 0u) page_count = 1u;
    for (;;) {
        size_t first = page * PCI_DISPLAY_ROWS;
        size_t end = first + PCI_DISPLAY_ROWS;
        if (end > stats.stored_devices) end = stats.stored_devices;
        terminal_clear();
        terminal_write("XA-DOS PCI DEVICE DISCOVERY\n");
        terminal_write("READ-ONLY CONFIGURATION ENUMERATION\nPAGE ");
        terminal_write_u64(page + 1u);
        terminal_write(" / ");
        terminal_write_u64(page_count);
        terminal_newline();
        terminal_write("TOTAL: ");
        terminal_write_u64(stats.total_devices);
        terminal_write("  STORED: ");
        terminal_write_u64(stats.stored_devices);
        terminal_write("  BUSES: ");
        terminal_write_u64(stats.buses_scanned);
        if (stats.truncated) terminal_write("  TRUNCATED");
        terminal_write("\n\nBDF       VENDOR:DEVICE  CLASS / SUBCLASS\n");
        for (size_t i = first; i < end; ++i) {
            const xa_pci_device_t *d = &devices[i];
            write_hex(d->bus, 2u); terminal_putc(':');
            write_hex(d->device, 2u); terminal_putc('.');
            write_hex(d->function, 1u);
            terminal_write("  ");
            write_hex(d->vendor_id, 4u); terminal_putc(':');
            write_hex(d->device_id, 4u);
            terminal_write("  ");
            write_hex(d->class_code, 2u); terminal_putc('/');
            write_hex(d->subclass, 2u);
            terminal_write(" ");
            terminal_write(class_name(d->class_code, d->subclass));
            terminal_newline();
        }
        terminal_newline();
        terminal_write("PGUP: PREV  PGDN: NEXT  ESC: EXIT\n");
        int key = keyboard_getchar();
        if (key == 27) {
            terminal_clear();
            return;
        }
        if (key == XA_KEY_PAGEUP) {
            if (page > 0u) --page;
            else speaker_beep_ms(35u);
        } else if (key == XA_KEY_PAGEDOWN) {
            if (page + 1u < page_count) ++page;
            else speaker_beep_ms(35u);
        }
    }
}
