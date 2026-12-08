#include "xa.h"
#include "xa_tui.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static const int *keys;
static size_t key_count;
static size_t key_position;
static unsigned draw_calls;
static bool history_capture_enabled = true;
static bool cursor_visible;
static uint32_t last_cursor_column;
static uint32_t last_cursor_row;

void terminal_clear(void) { ++draw_calls; }
void terminal_cursor_set(bool visible) { cursor_visible = visible; }
void terminal_scrollback_capture(bool enabled) { history_capture_enabled = enabled; }
void terminal_set_cursor(uint32_t column, uint32_t row) {
    last_cursor_column = column;
    last_cursor_row = row;
}
void terminal_set_color(uint8_t foreground, uint8_t background) { (void)foreground; (void)background; }
void terminal_putc(char c) { (void)c; }
void terminal_write(const char *text) { (void)text; }
uint32_t terminal_get_columns(void) { return 80u; }
uint32_t terminal_get_rows(void) { return 25u; }
void speaker_beep_ms(uint32_t duration_ms) { (void)duration_ms; }
int keyboard_getchar(void) {
    assert(!history_capture_enabled);
    assert(key_position < key_count);
    return keys[key_position++];
}

static void feed(const int *sequence, size_t count) {
    keys = sequence;
    key_count = count;
    key_position = 0u;
}

static void run_expect(const int *sequence, size_t count,
                       xa_tui_action_t expected_action, const char *expected_command) {
    char command[XA_LINE_MAX];
    feed(sequence, count);
    assert(xa_tui_run(command, sizeof(command)) == expected_action);
    if (strcmp(command, expected_command) != 0) { fprintf(stderr, "expected=[%s] actual=[%s]\n", expected_command, command); assert(0); }
    assert(key_position == key_count);
    assert(history_capture_enabled);
    assert(!cursor_visible);
}

int main(void) {
    {
        /* Initial focus is the right pane; Down selects VER and Enter launches it. */
        const int sequence[] = {XA_KEY_DOWN, '\n'};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXECUTE, "VER");
    }
    {
        /* Left pane category navigation, then right pane selection. */
        const int sequence[] = {XA_KEY_LEFT, XA_KEY_DOWN, XA_KEY_RIGHT, '\n', '\n'};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXECUTE, "DIR ");
    }
    {
        /* F2 jumps to Storage; Down selects DISK LIST without probing devices. */
        const int sequence[] = {XA_KEY_F2, XA_KEY_DOWN, '\n'};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXECUTE, "DISK LIST");
    }
    {
        /* F5 + Down reaches APP INFO; argument editor accepts a filename. */
        const int sequence[] = {XA_KEY_F5, XA_KEY_DOWN, '\n',
                                'H','E','L','L','O','.','X','A','E',XA_KEY_LEFT,'\b','A','\n'};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXECUTE,
                   "APP INFO HELLO.XAE");
    }
    {
        /* A required argument cannot be submitted empty; the editor stays open. */
        const int sequence[] = {XA_KEY_F5, XA_KEY_DOWN, '\n', '\n', 'A', '\n'};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXECUTE,
                   "APP INFO A");
    }
    {
        /* Long arguments scroll horizontally and keep the insertion cursor visible. */
        int sequence[96];
        char expected[XA_LINE_MAX] = "APP INFO ";
        size_t position = 0u;
        sequence[position++] = XA_KEY_F5;
        sequence[position++] = XA_KEY_DOWN;
        sequence[position++] = '\n';
        for (size_t i = 0u; i < 84u; ++i) {
            sequence[position++] = 'A';
            expected[9u + i] = 'A';
        }
        expected[9u + 84u] = '\0';
        sequence[position++] = '\n';
        run_expect(sequence, position, XA_TUI_EXECUTE, expected);
        assert(last_cursor_column < 79u);
        assert(last_cursor_row < 25u);
    }
    {
        /* Shutdown is guarded by a Y/N confirmation dialog. */
        const int sequence[] = {XA_KEY_LEFT, XA_KEY_DOWN, XA_KEY_DOWN,
                                XA_KEY_RIGHT, '\n', 'Y'};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXECUTE,
                   "SHUTDOWN");
    }
    {
        const int sequence[] = {27};
        run_expect(sequence, sizeof(sequence) / sizeof(sequence[0]), XA_TUI_EXIT, "");
    }
    assert(draw_calls >= 10u);
    puts("DEV15 dual-pane navigation, command arguments and safety confirmation: PASS");
    return 0;
}
