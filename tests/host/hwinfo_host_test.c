#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "xa.h"
#include "xa_hwinfo.h"
#include "xa_memory.h"
#include "xa_pci.h"

static char output[16384];
static size_t output_len;
static int keys[] = { XA_KEY_PAGEDOWN, XA_KEY_PAGEDOWN, XA_KEY_PAGEDOWN, XA_KEY_PAGEUP, 27 };
static size_t key_pos;

static void append_char(char c) {
    if (output_len + 1 < sizeof(output)) {
        output[output_len++] = c;
        output[output_len] = '\0';
    }
}

void terminal_clear(void) { terminal_write("\n[PAGE CLEAR]\n"); }
void terminal_putc(char c) { append_char(c); }
void terminal_write(const char *s) { if (s) while (*s) append_char(*s++); }
void terminal_write_u64(uint64_t v) {
    char b[32]; size_t n = 0;
    do { b[n++] = (char)('0' + (v % 10u)); v /= 10u; } while (v && n < sizeof(b));
    while (n) append_char(b[--n]);
}
void terminal_newline(void) { append_char('\n'); }
void terminal_cursor_set(bool visible) { (void)visible; }
uint32_t terminal_get_columns(void) { return 40; }
uint32_t terminal_get_rows(void) { return 25; }
int keyboard_getchar(void) { assert(key_pos < sizeof(keys)/sizeof(keys[0])); return keys[key_pos++]; }
void speaker_beep_ms(uint32_t duration_ms) { (void)duration_ms; }
bool xa_pci_scan(xa_pci_device_t *devices, size_t capacity, xa_pci_scan_stats_t *stats) {
    (void)devices; (void)capacity;
    stats->total_devices = 0u;
    stats->buses_scanned = 1u;
    stats->stored_devices = 0u;
    stats->truncated = false;
    return true;
}
void memory_get_stats(xa_memory_stats_t *s) {
    memset(s, 0, sizeof(*s));
    s->total_usable_pages = 1024;
    s->free_pages = 512;
    s->allocated_pages = 512;
}

int main(void) {
    hwinfo_init(1920, 1080, 7680, 32, 1, 7);
    hwinfo_show();
    assert(key_pos == 5);
    const char *vendor_line = strstr(output, "CPU VENDOR  : ");
    const char *model_line = strstr(output, "CPU MODEL   : ");
    assert(vendor_line != NULL && vendor_line[strlen("CPU VENDOR  : ")] != '\n');
    assert(model_line != NULL && model_line[strlen("CPU MODEL   : ")] != '\n');
    assert(strstr(output, "PROCESSOR CAPABILITIES") != NULL);
    assert(strstr(output, "MEMORY INFORMATION") != NULL);
    assert(strstr(output, "DEVICE DISCOVERY STATUS") != NULL);
    assert(strstr(output, "NO NETWORK I/O") != NULL);
    assert(strstr(output, "PCI FUNCTIONS: 0") != NULL);
    size_t line_length = 0;
    for (size_t i = 0; i < output_len; ++i) {
        if (output[i] == '\n') {
            assert(line_length <= 40u);
            line_length = 0;
        } else {
            ++line_length;
        }
    }
    assert(line_length <= 40u);
    puts("hwinfo host test: PASS");
    return 0;
}
