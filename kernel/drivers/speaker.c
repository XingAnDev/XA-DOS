#include "xa.h"

#define PIT_CHANNEL0 0x40
#define PIT_CHANNEL2 0x42
#define PIT_COMMAND  0x43
#define PC_SPEAKER   0x61
#define PIT_HZ       1193182u

static bool pit_ready;
static uint64_t timer_elapsed_ms;

static uint16_t pit_read_channel0(void) {
    arch_outb(PIT_COMMAND, 0x00); /* latch channel 0 */
    uint8_t lo = arch_inb(PIT_CHANNEL0);
    uint8_t hi = arch_inb(PIT_CHANNEL0);
    return (uint16_t)(((uint16_t)hi << 8) | lo);
}

void timer_init(void) {
    if (pit_ready) return;
    uint16_t divisor = (uint16_t)(PIT_HZ / 1000u);
    arch_outb(PIT_COMMAND, 0x34); /* ch0, lo/hi, mode 2, binary */
    arch_outb(PIT_CHANNEL0, (uint8_t)(divisor & 0xff));
    arch_outb(PIT_CHANNEL0, (uint8_t)(divisor >> 8));
    pit_ready = true;
}

void timer_wait_ms(uint32_t milliseconds) {
    if (milliseconds == 0) return;
    timer_init();

    uint16_t previous = pit_read_channel0();
    uint32_t elapsed = 0;
    while (elapsed < milliseconds) {
        uint16_t current = pit_read_channel0();
        /* Mode 2 counts down and reloads, so an upward jump marks one tick. */
        if (current > previous) ++elapsed;
        previous = current;
        __asm__ volatile ("pause");
    }
    if (timer_elapsed_ms <= UINT64_MAX - milliseconds) timer_elapsed_ms += milliseconds;
}

uint64_t timer_get_ms(void) {
    return timer_elapsed_ms;
}

void speaker_off(void) {
    arch_outb(PC_SPEAKER, (uint8_t)(arch_inb(PC_SPEAKER) & (uint8_t)~0x03u));
}

void speaker_beep_ms(uint32_t duration_ms) {
    if (duration_ms == 0) return;
    timer_init();

    uint32_t divisor = PIT_HZ / 880u;
    arch_outb(PIT_COMMAND, 0xB6); /* ch2, lo/hi, mode 3, binary */
    arch_outb(PIT_CHANNEL2, (uint8_t)(divisor & 0xff));
    arch_outb(PIT_CHANNEL2, (uint8_t)(divisor >> 8));
    arch_outb(PC_SPEAKER, (uint8_t)(arch_inb(PC_SPEAKER) | 0x03u));

    timer_wait_ms(duration_ms);
    speaker_off();
}
