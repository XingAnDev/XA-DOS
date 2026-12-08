#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include "xa.h"

static const uint8_t sequence[] = {
    0xE0, 0x49, 0xE0, 0xC9, 0xE0, 0x51, 0xE0, 0xD1,
    0x01, 0x81, 0x1E, 0x3B, 0xBB, 0x44
};
static size_t position;

uint8_t arch_inb(uint16_t port) {
    if (port == 0x64) return 0x01;
    if (port == 0x60) {
        if (position < sizeof(sequence)) return sequence[position++];
    }
    return 0;
}
void arch_outb(uint16_t port, uint8_t value) {(void)port; (void)value;}
void terminal_cursor_set(bool visible) {(void)visible;}
void timer_wait_ms(uint32_t milliseconds) {(void)milliseconds;}
uint64_t timer_get_ms(void) { static uint64_t now; return ++now; }

int main(void) {
    assert(keyboard_getchar() == XA_KEY_PAGEUP);
    assert(keyboard_getchar() == XA_KEY_PAGEDOWN);
    assert(keyboard_getchar() == 27); /* Escape make code exits HW/PCI views. */
    assert(keyboard_getchar() == 'a');
    assert(keyboard_getchar() == XA_KEY_F1);
    assert(keyboard_getchar() == XA_KEY_F10);
    assert(position == sizeof(sequence));
    puts("keyboard PgUp/PgDn/Escape/F1/F10 scan-code test: PASS");
    return 0;
}
