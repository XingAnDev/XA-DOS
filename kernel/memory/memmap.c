#include "xa.h"
#include "xa_memory.h"

static void print_hex_u64(uint64_t value) {
    static const char digits[] = "0123456789ABCDEF";
    bool started = false;
    for (int shift = 60; shift >= 0; shift -= 4) {
        uint8_t digit = (uint8_t)((value >> (unsigned)shift) & 0xFu);
        if (digit != 0 || started || shift == 0) {
            terminal_putc(digits[digit]);
            started = true;
        }
    }
}

void memory_print_summary(void) {
    xa_memory_stats_t stats;
    memory_get_stats(&stats);
    terminal_write("PHYSICAL MEMORY MANAGER\n");
    terminal_write("-----------------------\n");
    terminal_write("PAGE SIZE:        ");
    terminal_write_u64(XA_PAGE_SIZE);
    terminal_write(" BYTES\n");
    terminal_write("USABLE PAGES:     ");
    terminal_write_u64(stats.total_usable_pages);
    terminal_newline();
    terminal_write("FREE PAGES:       ");
    terminal_write_u64(stats.free_pages);
    terminal_newline();
    terminal_write("ALLOCATED PAGES:  ");
    terminal_write_u64(stats.allocated_pages);
    terminal_newline();
    terminal_write("FREE RAM:         ");
    terminal_write_u64((stats.free_pages * XA_PAGE_SIZE) / (1024u * 1024u));
    terminal_write(" MiB\n");
    terminal_write("HHDM OFFSET:      0x");
    print_hex_u64(stats.hhdm_offset);
    terminal_newline();
    terminal_write("PMM LIMIT:        64 GiB PHYSICAL ADDRESS SPACE\n");
}
