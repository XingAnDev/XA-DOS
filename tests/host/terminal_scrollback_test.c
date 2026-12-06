#include "xa.h"
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

void speaker_beep_ms(uint32_t ms) { (void)ms; }

int main(void) {
    const uint32_t width = 800u, height = 600u;
    uint32_t *fb = (uint32_t *)calloc((size_t)width * height, sizeof(uint32_t));
    assert(fb != NULL);
    assert(terminal_init(fb, width, height, (uint64_t)width * 4u, 32u, 1u,
                         8u, 16u, 8u, 8u, 8u, 0u));
    for (unsigned i = 0; i < 100u; ++i) {
        terminal_write("LINE "); terminal_write_u64(i); terminal_newline();
    }
    assert(!terminal_scrollback_is_viewing());
    assert(terminal_scrollback_handle_key(XA_KEY_PAGEUP));
    assert(terminal_scrollback_is_viewing());
    assert(terminal_scrollback_handle_key(XA_KEY_PAGEUP));
    assert(terminal_scrollback_is_viewing());
    assert(terminal_scrollback_handle_key(XA_KEY_PAGEDOWN));
    assert(terminal_scrollback_is_viewing());
    /* Any ordinary key exits the viewer and remains available to the shell editor. */
    assert(!terminal_scrollback_handle_key('x'));
    assert(!terminal_scrollback_is_viewing());
    terminal_scrollback_clear();
    assert(terminal_scrollback_handle_key(XA_KEY_PAGEUP));
    assert(!terminal_scrollback_is_viewing());
    free(fb);
    return 0;
}
