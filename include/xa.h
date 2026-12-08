#ifndef XA_H
#define XA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_VERSION "1.0.0-dev15"
#define XA_LINE_MAX 128

void arch_outb(uint16_t port, uint8_t value);
uint8_t arch_inb(uint16_t port);
void arch_outw(uint16_t port, uint16_t value);
uint16_t arch_inw(uint16_t port);
void arch_outl(uint16_t port, uint32_t value);
uint32_t arch_inl(uint16_t port);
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
void terminal_scrollback_clear(void);
/* Shell PgUp/PgDn scrollback; ordinary keys leave history view and are reprocessed. */
void terminal_scrollback_capture(bool enabled);
bool terminal_scrollback_handle_key(int key);
bool terminal_scrollback_is_viewing(void);
void terminal_putc(char c);
void terminal_write(const char *text);
void terminal_write_u64(uint64_t value);
void terminal_newline(void);
void terminal_cursor_set(bool visible);
void terminal_set_cursor(uint32_t column, uint32_t row);
void terminal_set_color(uint8_t foreground, uint8_t background);
uint32_t terminal_get_columns(void);
uint32_t terminal_get_rows(void);

void keyboard_init(void);
#define XA_KEY_UP    0x100
#define XA_KEY_DOWN  0x101
#define XA_KEY_LEFT  0x102
#define XA_KEY_RIGHT 0x103
#define XA_KEY_PAGEUP 0x104
#define XA_KEY_PAGEDOWN 0x105
#define XA_KEY_F1    0x110
#define XA_KEY_F2    0x111
#define XA_KEY_F3    0x112
#define XA_KEY_F4    0x113
#define XA_KEY_F5    0x114
#define XA_KEY_F6    0x115
#define XA_KEY_F7    0x116
#define XA_KEY_F8    0x117
#define XA_KEY_F9    0x118
#define XA_KEY_F10   0x119
#define XA_KEY_F11   0x11A
#define XA_KEY_F12   0x11B
int keyboard_getchar(void);
int keyboard_try_getchar(void);

void speaker_beep_ms(uint32_t duration_ms);
void speaker_off(void);
void timer_init(void);
void timer_wait_ms(uint32_t milliseconds);
uint64_t timer_get_ms(void);

void memory_print_summary(void);

void shell_run(void) __attribute__((noreturn));
void xa_shutdown(void) __attribute__((noreturn));
void xa_reboot(void) __attribute__((noreturn));

#endif
