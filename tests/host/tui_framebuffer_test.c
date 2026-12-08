#include "xa.h"
#include "xa_tui.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

int keyboard_getchar(void) { return 27; }
void speaker_beep_ms(uint32_t duration_ms) { (void)duration_ms; }

static void render_size(uint32_t width, uint32_t height) {
    const size_t guard = 64u;
    size_t pixel_bytes = (size_t)width * height * sizeof(uint32_t);
    uint8_t *allocation = malloc(pixel_bytes + guard * 2u);
    assert(allocation != NULL);
    for (size_t i = 0u; i < guard; ++i) {
        allocation[i] = 0xA5u;
        allocation[guard + pixel_bytes + i] = 0x5Au;
    }
    uint32_t *framebuffer = (uint32_t *)(void *)(allocation + guard);
    assert(terminal_init(framebuffer, width, height, (uint64_t)width * 4u,
                         32u, 1u, 8u, 16u, 8u, 8u, 8u, 0u));
    char command[XA_LINE_MAX];
    assert(xa_tui_run(command, sizeof(command)) == XA_TUI_EXIT);
    assert(command[0] == '\0');
    terminal_write("SCROLLBACK RESUMED");
    terminal_newline();
    assert(terminal_scrollback_handle_key(XA_KEY_PAGEUP));
    assert(terminal_scrollback_is_viewing());
    assert(!terminal_scrollback_handle_key('x'));
    assert(!terminal_scrollback_is_viewing());
    for (size_t i = 0u; i < guard; ++i) {
        assert(allocation[i] == 0xA5u);
        assert(allocation[guard + pixel_bytes + i] == 0x5Au);
    }
    free(allocation);
}

int main(void) {
    render_size(480u, 320u);   /* 40x20 compact fallback */
    render_size(960u, 400u);   /* 80x25 classic DOS layout */
    render_size(1920u, 1280u);/* 160x80 expanded framebuffer */
    puts("DOS TUI framebuffer bounds at compact, classic and expanded sizes: PASS");
    return 0;
}
