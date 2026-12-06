#include "xa.h"

#define COM1 0x3F8

void serial_init(void) {
    arch_outb(COM1 + 1, 0x00);
    arch_outb(COM1 + 3, 0x80);
    arch_outb(COM1 + 0, 0x01); /* 115200 baud */
    arch_outb(COM1 + 1, 0x00);
    arch_outb(COM1 + 3, 0x03); /* 8N1 */
    arch_outb(COM1 + 2, 0xC7); /* FIFO */
    arch_outb(COM1 + 4, 0x0B);
}

static void serial_putc(char c) {
    if (c == '\n') {
        serial_putc('\r');
    }
    for (uint32_t spin = 0; spin < 1000000; ++spin) {
        if ((arch_inb(COM1 + 5) & 0x20) != 0) {
            arch_outb(COM1, (uint8_t)c);
            return;
        }
        __asm__ volatile ("pause");
    }
}

void serial_write(const char *text) {
    if (text == NULL) return;
    while (*text != '\0') {
        serial_putc(*text++);
    }
}
