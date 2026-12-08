#include "xa.h"
#include "xa_tui.h"
#include "xa_command_catalog.h"

#define TUI_MAX_WIDTH 104u
#define TUI_MIN_WIDTH 50u
#define TUI_LEFT_WIDTH 21u
#define TUI_COMMAND_BUFFER  XA_LINE_MAX

static uint8_t selected_category;
static uint8_t focus_commands = 1u;
static size_t selected_commands[XA_CMD_CATEGORY_COUNT];

static size_t text_length(const char *text) {
    size_t n = 0u;
    while (text != NULL && text[n] != '\0') ++n;
    return n;
}

static void copy_text(char *destination, size_t capacity, const char *source) {
    if (capacity == 0u) return;
    size_t i = 0u;
    while (source != NULL && source[i] != '\0' && i + 1u < capacity) {
        destination[i] = source[i];
        ++i;
    }
    destination[i] = '\0';
}

static void fill_row(uint32_t row, uint8_t foreground, uint8_t background) {
    uint32_t columns = terminal_get_columns();
    if (columns == 0u || row >= terminal_get_rows()) return;
    terminal_set_color(foreground, background);
    terminal_set_cursor(0u, row);
    for (uint32_t col = 0u; col + 1u < columns; ++col) terminal_putc(' ');
}

static void write_at(uint32_t row, uint32_t column, const char *text,
                     uint8_t foreground, uint8_t background, uint32_t limit) {
    uint32_t columns = terminal_get_columns();
    if (text == NULL || row >= terminal_get_rows() || column >= columns) return;
    uint32_t available = columns - column;
    if (available > 0u) --available;
    if (limit > available) limit = available;
    terminal_set_color(foreground, background);
    terminal_set_cursor(column, row);
    for (uint32_t i = 0u; i < limit && text[i] != '\0'; ++i) terminal_putc(text[i]);
}

static void write_padded(uint32_t row, uint32_t column, uint32_t width,
                         const char *text, uint8_t foreground, uint8_t background) {
    uint32_t columns = terminal_get_columns();
    if (row >= terminal_get_rows() || column >= columns) return;
    uint32_t available = columns - column;
    if (available > 0u) --available;
    if (width > available) width = available;
    terminal_set_color(foreground, background);
    terminal_set_cursor(column, row);
    uint32_t i = 0u;
    for (; i < width && text != NULL && text[i] != '\0'; ++i) terminal_putc(text[i]);
    for (; i < width; ++i) terminal_putc(' ');
}

static void draw_horizontal(uint32_t x, uint32_t y, uint32_t width,
                            char left, char middle, char right,
                            uint8_t foreground, uint8_t background) {
    uint32_t columns = terminal_get_columns();
    if (width < 2u || y >= terminal_get_rows() || x >= columns) return;
    if (width > columns - x - 1u) width = columns - x - 1u;
    if (width < 2u) return;
    write_at(y, x, &left, foreground, background, 1u);
    if (width > 2u) {
        terminal_set_color(foreground, background);
        terminal_set_cursor(x + 1u, y);
        for (uint32_t i = 0u; i < width - 2u; ++i) terminal_putc(middle);
    }
    write_at(y, x + width - 1u, &right, foreground, background, 1u);
}

static void draw_box(uint32_t x, uint32_t y, uint32_t width, uint32_t height,
                     uint8_t foreground, uint8_t background) {
    uint32_t columns = terminal_get_columns();
    uint32_t rows = terminal_get_rows();
    if (width < 3u || height < 3u || x >= columns || y >= rows) return;
    if (width > columns - x - 1u) width = columns - x - 1u;
    if (height > rows - y) height = rows - y;
    if (width < 3u || height < 3u) return;
    draw_horizontal(x, y, width, '+', '-', '+', foreground, background);
    draw_horizontal(x, y + height - 1u, width, '+', '-', '+', foreground, background);
    for (uint32_t row = y + 1u; row < y + height - 1u; ++row) {
        write_at(row, x, "|", foreground, background, 1u);
        write_at(row, x + width - 1u, "|", foreground, background, 1u);
    }
}

static size_t visible_command_rows(uint32_t rows) {
    /* 80x25 gives ten command rows plus a four-line detail area. */
    if (rows < 22u) return rows > 12u ? (size_t)(rows - 12u) : 1u;
    return (size_t)(rows - 15u);
}

static size_t first_visible_command(size_t selected, size_t count, size_t visible) {
    if (visible == 0u || count <= visible) return 0u;
    size_t first = selected >= visible ? selected - visible + 1u : 0u;
    if (first + visible > count) first = count - visible;
    return first;
}

static void draw_tabs(uint32_t x, uint32_t width) {
    uint32_t tab_x = x + 2u;
    for (size_t i = 0u; i < xa_command_category_count(); ++i) {
        const char *name = xa_command_category_name(i);
        uint32_t tab_width = (uint32_t)text_length(name) + 2u;
        if (tab_x + tab_width >= x + width - 1u) break;
        write_padded(1u, tab_x, tab_width, name, 0u,
                     i == selected_category ? 7u : 11u);
        tab_x += tab_width + 1u;
    }
}

static void draw_screen(void) {
    uint32_t columns = terminal_get_columns();
    uint32_t rows = terminal_get_rows();
    uint32_t width = columns;
    uint32_t x = 0u;
    uint32_t panel_top = 4u;
    uint32_t panel_bottom = rows > 5u ? rows - 4u : rows - 1u;
    uint32_t left_width;
    uint32_t right_x;
    uint32_t right_width;
    uint32_t list_top;
    uint32_t separator_row;
    size_t count = xa_command_category_entry_count(selected_category);
    size_t selected = selected_commands[selected_category];
    size_t visible;
    size_t first;
    bool compact;

    if (columns == 0u || rows == 0u) return;
    if (width > TUI_MAX_WIDTH) {
        width = TUI_MAX_WIDTH;
        x = (columns - width) / 2u;
    }
    if (width >= columns) width = columns - 1u;
    compact = rows < 22u || width < TUI_MIN_WIDTH;

    terminal_set_color(7u, 1u);
    terminal_clear();
    for (uint32_t row = 0u; row < rows; ++row) fill_row(row, 7u, 1u);

    fill_row(0u, 15u, 1u);
    write_at(0u, x + 2u, "XA-DOS SYSTEM MANAGER", 15u, 1u, 34u);
    if (width > 43u) write_at(0u, x + width - 12u, "DEV15 / TUI", 11u, 1u, 11u);
    fill_row(1u, 0u, 11u);
    draw_tabs(x, width);
    draw_horizontal(x, 2u, width, '+', '=', '+', 7u, 0u);
    write_at(3u, x + 2u, "COMMAND CENTER", 14u, 1u, 24u);
    write_at(3u, x + 29u, "NORTON-STYLE COMMAND CATALOG", 7u, 1u,
             width > 31u ? width - 31u : 0u);

    if (!compact) {
        uint32_t body_height = panel_bottom - panel_top + 1u;
        left_width = TUI_LEFT_WIDTH;
        if (width < 76u) left_width = 18u;
        right_x = x + left_width + 2u;
        right_width = x + width - 1u - right_x;
        draw_box(x, panel_top, width, body_height, 7u, 1u);
        for (uint32_t row = panel_top + 1u; row < panel_bottom; ++row)
            write_at(row, x + left_width + 1u, "|", 8u, 1u, 1u);
        write_at(panel_top + 1u, x + 2u, "CATEGORIES", 14u, 1u, left_width - 2u);
        write_at(panel_top + 1u, right_x + 1u, "COMMANDS", 14u, 1u, right_width - 2u);

        for (size_t i = 0u; i < xa_command_category_count(); ++i) {
            uint32_t row = panel_top + 3u + (uint32_t)i;
            bool active = i == selected_category;
            bool focused = active && focus_commands == 0u;
            uint8_t fg = focused ? 0u : (active ? 15u : 7u);
            uint8_t bg = focused ? 7u : (active ? 9u : 1u);
            write_padded(row, x + 2u, left_width - 2u,
                         xa_command_category_name(i), fg, bg);
        }

        list_top = panel_top + 2u;
        separator_row = panel_bottom > 5u ? panel_bottom - 5u : panel_top + 5u;
        visible = (size_t)(separator_row > list_top ? separator_row - list_top : 1u);
        first = first_visible_command(selected, count, visible);
        for (size_t i = 0u; i < visible; ++i) {
            size_t index = first + i;
            const xa_command_entry_t *entry = xa_command_category_entry(selected_category, index);
            uint32_t row = list_top + (uint32_t)i;
            if (entry == NULL) break;
            bool active = index == selected;
            uint8_t fg = active && focus_commands ? 0u : (active ? 15u : 11u);
            uint8_t bg = active && focus_commands ? 7u : 1u;
            char line[64];
            copy_text(line, sizeof(line), entry->label);
            write_padded(row, right_x + 1u, right_width - 2u, line, fg, bg);
        }

        draw_horizontal(right_x, separator_row, right_width, '+', '-', '+', 8u, 1u);
        {
            const xa_command_entry_t *entry = xa_command_category_entry(selected_category, selected);
            uint32_t detail_x = right_x + 1u;
            uint32_t detail_width = right_width > 3u ? right_width - 3u : 0u;
            if (entry != NULL) {
                write_at(separator_row + 1u, detail_x, entry->command, 14u, 1u, detail_width);
                write_at(separator_row + 2u, detail_x, entry->description, 7u, 1u, detail_width);
                write_at(separator_row + 3u, detail_x, "USAGE:", 8u, 1u, 7u);
                write_at(separator_row + 3u, detail_x + 7u, entry->usage, 7u, 1u,
                         detail_width > 7u ? detail_width - 7u : 0u);
            }
        }
    } else {
        /* Small framebuffer fallback: keep the same focus model in one column. */
        right_x = x + 1u;
        right_width = width > 2u ? width - 2u : 1u;
        list_top = 5u;
        separator_row = rows > 7u ? rows - 4u : rows - 2u;
        visible = separator_row > list_top ? separator_row - list_top : 1u;
        first = first_visible_command(selected, count, visible);
        write_at(4u, right_x, xa_command_category_name(selected_category), 14u, 1u, right_width);
        for (size_t i = 0u; i < visible; ++i) {
            size_t index = first + i;
            const xa_command_entry_t *entry = xa_command_category_entry(selected_category, index);
            if (entry == NULL) break;
            bool active = index == selected;
            write_padded(list_top + (uint32_t)i, right_x, right_width,
                         entry->label, active && focus_commands ? 0u : 15u,
                         active && focus_commands ? 7u : 1u);
        }
        if (separator_row + 1u < rows - 3u) {
            const xa_command_entry_t *entry = xa_command_category_entry(selected_category, selected);
            if (entry != NULL) write_at(separator_row + 1u, right_x, entry->command, 14u, 1u, right_width);
        }
    }

    fill_row(rows - 3u, 0u, 7u);
    write_at(rows - 3u, x + 1u, focus_commands ? "READY | COMMAND LIST FOCUSED | DISK WRITE PROTECTION DEFAULT" :
             "READY | CATEGORY LIST FOCUSED | DISK WRITE PROTECTION DEFAULT",
             0u, 7u, width - 2u);
    fill_row(rows - 2u, 15u, 1u);
    write_at(rows - 2u, x + 1u,
             "F1 HELP F2 DISK F3 HW F4 DIAG F5 APPS F6 FILES F7 NET F10 EXIT",
             15u, 1u, width - 2u);
    fill_row(rows - 1u, 7u, 0u);
    write_at(rows - 1u, x + 1u,
             "UP/DN SELECT  LEFT/RIGHT PANE  TAB FOCUS  ENTER OPEN  ESC RETURN",
             7u, 0u, width - 2u);
}

static void draw_command_dialog(const char *heading, const char *command,
                                const char *message) {
    uint32_t rows = terminal_get_rows();
    uint32_t columns = terminal_get_columns();
    terminal_set_color(7u, 1u);
    terminal_clear();
    for (uint32_t row = 0u; row < rows; ++row) fill_row(row, 7u, 1u);
    fill_row(0u, 15u, 1u);
    write_at(0u, 2u, "XA-DOS COMMAND LAUNCHER", 15u, 1u, columns > 4u ? columns - 4u : 0u);
    if (rows > 5u) {
        draw_box(2u, 3u, columns > 8u ? columns - 4u : columns - 1u,
                 rows >= 18u ? 12u : rows - 5u, 7u, 1u);
        write_at(4u, 4u, heading, 14u, 1u, columns > 8u ? columns - 8u : 1u);
        write_at(6u, 4u, message, 7u, 1u, columns > 8u ? columns - 8u : 1u);
        write_at(8u, 4u, command, 15u, 1u, columns > 8u ? columns - 8u : 1u);
    }
    fill_row(rows - 2u, 15u, 1u);
    write_at(rows - 2u, 2u, "ENTER CONTINUE   ESC CANCEL", 15u, 1u,
             columns > 4u ? columns - 4u : 0u);
}

static void redraw_command_input(const char *out, size_t length, size_t cursor) {
    uint32_t columns = terminal_get_columns();
    uint32_t width = columns > 8u ? columns - 8u : 1u;
    size_t first = 0u;
    size_t visible_cursor;
    if ((size_t)width < length && cursor >= (size_t)width)
        first = cursor - (size_t)width + 1u;
    if (first > length) first = length;
    visible_cursor = cursor - first;
    if (visible_cursor >= (size_t)width) visible_cursor = (size_t)width - 1u;
    terminal_cursor_set(false);
    write_padded(8u, 4u, width, out + first, 15u, 1u);
    terminal_set_cursor(4u + (uint32_t)visible_cursor, 8u);
    terminal_cursor_set(true);
}

static bool read_command_arguments(const xa_command_entry_t *entry,
                                   char *out, size_t capacity) {
    size_t length;
    size_t prefix_length;
    size_t minimum_cursor;
    size_t cursor;
    if (capacity == 0u) return false;
    copy_text(out, capacity, entry->command);
    length = text_length(out);
    prefix_length = length;
    if ((entry->flags & (XA_CMD_NEEDS_ARGS | XA_CMD_OPTIONAL_ARGS)) == 0u) return true;
    if (length + 2u > capacity) return false;
    out[length++] = ' ';
    out[length] = '\0';
    minimum_cursor = prefix_length + 1u;
    cursor = length;
    draw_command_dialog("ENTER COMMAND PARAMETERS", out,
                        (entry->flags & XA_CMD_NEEDS_ARGS) != 0u ?
                        "Type required arguments. LEFT/RIGHT EDIT; ESC CANCELS." :
                        "Optional arguments. LEFT/RIGHT EDIT; ESC CANCELS.");
    redraw_command_input(out, length, cursor);
    for (;;) {
        int key = keyboard_getchar();
        if (key == 27 || key == XA_KEY_F10) {
            terminal_cursor_set(false);
            return false;
        }
        if (key == '\n' || key == '\r') {
            terminal_cursor_set(false);
            if ((entry->flags & XA_CMD_NEEDS_ARGS) != 0u && length == minimum_cursor) {
                speaker_beep_ms(80u);
                draw_command_dialog("ARGUMENT REQUIRED", out, entry->usage);
                redraw_command_input(out, length, cursor);
                continue;
            }
            return true;
        }
        if (key == XA_KEY_LEFT) {
            if (cursor > minimum_cursor) --cursor;
            else speaker_beep_ms(25u);
            redraw_command_input(out, length, cursor);
            continue;
        }
        if (key == XA_KEY_RIGHT) {
            if (cursor < length) ++cursor;
            else speaker_beep_ms(25u);
            redraw_command_input(out, length, cursor);
            continue;
        }
        if (key == '\b') {
            if (cursor > minimum_cursor) {
                for (size_t i = cursor - 1u; i < length; ++i) out[i] = out[i + 1u];
                --cursor;
                --length;
            } else {
                speaker_beep_ms(35u);
            }
            redraw_command_input(out, length, cursor);
            continue;
        }
        if (key >= 32 && key <= 126) {
            if (length + 1u < capacity) {
                for (size_t i = length + 1u; i > cursor; --i) out[i] = out[i - 1u];
                out[cursor++] = (char)key;
                ++length;
                redraw_command_input(out, length, cursor);
            } else {
                speaker_beep_ms(35u);
            }
        }
    }
}

static bool confirm_launcher_command(const xa_command_entry_t *entry,
                                     const char *command) {
    uint32_t columns = terminal_get_columns();
    uint32_t rows = terminal_get_rows();
    draw_command_dialog("CONFIRM COMMAND", command,
                        entry->description);
    if (rows > 10u) {
        write_at(10u, 4u, "THIS ACTION MAY CHANGE DATA OR SYSTEM STATE.", 12u, 1u,
                 columns > 8u ? columns - 8u : 1u);
        write_at(11u, 4u, "PRESS Y TO CONTINUE, ANY OTHER KEY TO CANCEL.", 14u, 1u,
                 columns > 8u ? columns - 8u : 1u);
    }
    int key = keyboard_getchar();
    return key == 'y' || key == 'Y';
}

static bool build_selected_command(char *out, size_t capacity) {
    const xa_command_entry_t *entry = xa_command_category_entry(
        selected_category, selected_commands[selected_category]);
    if (entry == NULL || !read_command_arguments(entry, out, capacity)) return false;
    if ((entry->flags & XA_CMD_CONFIRM) != 0u && !confirm_launcher_command(entry, out)) return false;
    return true;
}

static void choose_category(size_t category) {
    if (category >= xa_command_category_count()) return;
    selected_category = (uint8_t)category;
    focus_commands = 1u;
}

static bool focus_category_for_key(int key) {
    size_t count = xa_command_category_count();
    if (count == 0u) return false;
    if (key == XA_KEY_UP) {
        selected_category = selected_category == 0u ? (uint8_t)(count - 1u) : (uint8_t)(selected_category - 1u);
        focus_commands = 0u;
        return true;
    }
    if (key == XA_KEY_DOWN) {
        selected_category = (uint8_t)((selected_category + 1u) % count);
        focus_commands = 0u;
        return true;
    }
    return false;
}

static bool focus_command_for_key(int key) {
    size_t count = xa_command_category_entry_count(selected_category);
    if (count == 0u) return false;
    if (key == XA_KEY_UP) {
        selected_commands[selected_category] = selected_commands[selected_category] == 0u ?
            count - 1u : selected_commands[selected_category] - 1u;
        return true;
    }
    if (key == XA_KEY_DOWN) {
        selected_commands[selected_category] = (selected_commands[selected_category] + 1u) % count;
        return true;
    }
    if (key == XA_KEY_PAGEUP) {
        size_t step = visible_command_rows(terminal_get_rows());
        selected_commands[selected_category] = selected_commands[selected_category] > step ?
            selected_commands[selected_category] - step : 0u;
        return true;
    }
    if (key == XA_KEY_PAGEDOWN) {
        size_t step = visible_command_rows(terminal_get_rows());
        size_t last = count - 1u;
        selected_commands[selected_category] = selected_commands[selected_category] + step > last ?
            last : selected_commands[selected_category] + step;
        return true;
    }
    return false;
}

static void jump_to_category(size_t category) {
    choose_category(category);
    selected_commands[selected_category] = 0u;
    focus_commands = 1u;
}

xa_tui_action_t xa_tui_run(char *command_out, size_t command_capacity) {
    xa_tui_action_t action = XA_TUI_EXIT;
    if (command_out == NULL || command_capacity == 0u) return XA_TUI_EXIT;
    command_out[0] = '\0';
    terminal_scrollback_capture(false);
    terminal_cursor_set(false);
    draw_screen();
    for (;;) {
        int key = keyboard_getchar();
        size_t category_count = xa_command_category_count();
        if (key == 27 || key == XA_KEY_F10) break;
        if (key == '\t') {
            focus_commands = focus_commands ? 0u : 1u;
            draw_screen();
            continue;
        }
        if (key == XA_KEY_LEFT) {
            if (focus_commands) focus_commands = 0u;
            else if (category_count > 0u)
                selected_category = selected_category == 0u ? (uint8_t)(category_count - 1u) : (uint8_t)(selected_category - 1u);
            draw_screen();
            continue;
        }
        if (key == XA_KEY_RIGHT) {
            if (!focus_commands) {
                focus_commands = 1u;
                draw_screen();
            }
            continue;
        }
        if (key == XA_KEY_F1) { copy_text(command_out, command_capacity, "HELP"); action = XA_TUI_EXECUTE; break; }
        if (key == XA_KEY_F2) { jump_to_category(XA_CMD_STORAGE); draw_screen(); continue; }
        if (key == XA_KEY_F3) { jump_to_category(XA_CMD_HARDWARE); draw_screen(); continue; }
        if (key == XA_KEY_F4) { choose_category(XA_CMD_SYSTEM); selected_commands[XA_CMD_SYSTEM] = 3u; draw_screen(); continue; }
        if (key == XA_KEY_F5) { jump_to_category(XA_CMD_APPS); draw_screen(); continue; }
        if (key == XA_KEY_F6) { jump_to_category(XA_CMD_FILES); draw_screen(); continue; }
        if (key == XA_KEY_F7) { jump_to_category(XA_CMD_NETWORK); draw_screen(); continue; }
        if (key == XA_KEY_F8) { jump_to_category(XA_CMD_HARDWARE); draw_screen(); continue; }
        if (key == XA_KEY_UP || key == XA_KEY_DOWN) {
            bool changed = focus_commands ? focus_command_for_key(key) : focus_category_for_key(key);
            if (changed) draw_screen();
            continue;
        }
        if (key == XA_KEY_PAGEUP || key == XA_KEY_PAGEDOWN) {
            if (focus_commands && focus_command_for_key(key)) draw_screen();
            continue;
        }
        if (key == '\n' || key == '\r') {
            if (!focus_commands) {
                focus_commands = 1u;
                draw_screen();
                continue;
            }
            if (build_selected_command(command_out, command_capacity)) {
                action = XA_TUI_EXECUTE;
                break;
            }
            draw_screen();
        }
    }
    terminal_cursor_set(false);
    terminal_scrollback_capture(true);
    return action;
}
