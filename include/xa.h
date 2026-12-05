#ifndef XA_H
#define XA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_VERSION "0.0.6"
#define XA_LINE_MAX 128

void arch_outb(uint16_t port, uint8_t value);
uint8_t arch_inb(uint16_t port);
void arch_cli(void);
void arch_halt(void) __attribute__((noreturn));

void serial_init(void);
void serial_write(const char *text);

bool terminal_init(void *framebuffer, uint64_t width, uint64_t height,
                   uint64_t pitch, uint16_t bpp, uint8_t memory_model,
                   uint8_t red_size, uint8_t red_shift,
                   uint8_t green_size, uint8_t green_shift,
                   uint8_t blue_size, uint8_t blue_shift);
void terminal_clear(void);
void terminal_putc(char c);
void terminal_write(const char *text);
void terminal_write_u64(uint64_t value);
void terminal_newline(void);
void terminal_cursor_set(bool visible);

void keyboard_init(void);
#define XA_KEY_UP    0x100
#define XA_KEY_DOWN  0x101
#define XA_KEY_LEFT  0x102
#define XA_KEY_RIGHT 0x103
int keyboard_getchar(void);

void speaker_beep_ms(uint32_t duration_ms);
void speaker_off(void);
void timer_init(void);
void timer_wait_ms(uint32_t milliseconds);

void memory_print_summary(void);

void shell_run(void) __attribute__((noreturn));
void xa_shutdown(void) __attribute__((noreturn));
void xa_reboot(void) __attribute__((noreturn));

#endif
