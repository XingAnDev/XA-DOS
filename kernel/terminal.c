#include "xa.h"

#define CELL_W 12u
#define CELL_H 16u
#define MAX_COLS 160u
#define MAX_ROWS 80u
#define SCROLLBACK_LINES 256u

struct glyph5x7 {
    char ch;
    uint8_t row[7];
};

/* Small hand-authored 5x7 bitmap alphabet; no external font runtime. */
static const struct glyph5x7 glyphs[] = {
    {'A',{14,17,17,31,17,17,17}}, {'B',{30,17,17,30,17,17,30}},
    {'C',{14,17,16,16,16,17,14}}, {'D',{30,17,17,17,17,17,30}},
    {'E',{31,16,16,30,16,16,31}}, {'F',{31,16,16,30,16,16,16}},
    {'G',{14,17,16,23,17,17,15}}, {'H',{17,17,17,31,17,17,17}},
    {'I',{14,4,4,4,4,4,14}},       {'J',{7,2,2,2,18,18,12}},
    {'K',{17,18,20,24,20,18,17}},  {'L',{16,16,16,16,16,16,31}},
    {'M',{17,27,21,21,17,17,17}},  {'N',{17,25,21,19,17,17,17}},
    {'O',{14,17,17,17,17,17,14}},  {'P',{30,17,17,30,16,16,16}},
    {'Q',{14,17,17,17,21,18,13}},  {'R',{30,17,17,30,20,18,17}},
    {'S',{15,16,16,14,1,1,30}},    {'T',{31,4,4,4,4,4,4}},
    {'U',{17,17,17,17,17,17,14}},  {'V',{17,17,17,17,17,10,4}},
    {'W',{17,17,17,21,21,21,10}},  {'X',{17,17,10,4,10,17,17}},
    {'Y',{17,17,10,4,4,4,4}},      {'Z',{31,1,2,4,8,16,31}},
    {'0',{14,17,19,21,25,17,14}},  {'1',{4,12,4,4,4,4,14}},
    {'2',{14,17,1,2,4,8,31}},      {'3',{30,1,1,14,1,1,30}},
    {'4',{2,6,10,18,31,2,2}},      {'5',{31,16,16,30,1,1,30}},
    {'6',{14,16,16,30,17,17,14}},  {'7',{31,1,2,4,8,8,8}},
    {'8',{14,17,17,14,17,17,14}},  {'9',{14,17,17,15,1,1,14}},
    {':',{0,4,4,0,4,4,0}},         {';',{0,4,4,0,4,4,8}},
    {'.',{0,0,0,0,0,12,12}},       {',',{0,0,0,0,4,4,8}},
    {'-',{0,0,0,31,0,0,0}},        {'_',{0,0,0,0,0,0,31}},
    {'/',{1,2,2,4,8,8,16}},        {'\\',{16,8,8,4,2,2,1}},
    {'>',{16,8,4,2,4,8,16}},       {'<',{1,2,4,8,4,2,1}},
    {'=',{0,31,0,31,0,0,0}},       {'+',{0,4,4,31,4,4,0}},
    {'?',{14,17,1,2,4,0,4}},       {'!',{4,4,4,4,4,0,4}},
    {'(',{2,4,8,8,8,4,2}},         {')',{8,4,2,2,2,4,8}},
    {'[',{14,8,8,8,8,8,14}},       {']',{14,2,2,2,2,2,14}},
    {'\'', {4,4,2,0,0,0,0}},       {'"',{10,10,5,0,0,0,0}},
    {'*',{0,17,10,31,10,17,0}},    {'#',{10,31,10,10,31,10,0}},
    {'%',{17,2,4,8,17,0,0}},        {'@',{14,17,23,21,23,16,14}},
    {'|',{4,4,4,4,4,4,4}},         {'~',{0,0,9,22,0,0,0}},
    {' ',{0,0,0,0,0,0,0}}
};

static volatile uint32_t *fb_pixels;
static uint64_t fb_width, fb_height, fb_pitch_pixels;
static uint8_t red_size, red_shift, green_size, green_shift, blue_size, blue_shift;
static uint32_t bg_pixel, fg_pixel;

static uint32_t cursor_col, cursor_row, columns, rows;
static bool cursor_visible;

/* Bounded DOS-style terminal history. 256 lines * 160 chars = 40 KiB. */
static char scrollback_text[SCROLLBACK_LINES][MAX_COLS];
static uint16_t scrollback_length[SCROLLBACK_LINES];
static uint64_t scrollback_tag[SCROLLBACK_LINES];
static uint64_t live_line_id;
static uint64_t oldest_line_id;
static uint32_t scrollback_offset;
static bool scrollback_viewing;
static bool scrollback_capture_enabled = true;

static uint32_t channel(uint8_t value, uint8_t size, uint8_t shift) {
    if (size == 0 || size > 8) return 0;
    uint64_t max = ((uint64_t)1 << size) - 1;
    return (uint32_t)(((uint64_t)value * max / 255) << shift);
}

static uint32_t make_pixel(uint8_t r, uint8_t g, uint8_t b) {
    return channel(r, red_size, red_shift) |
           channel(g, green_size, green_shift) |
           channel(b, blue_size, blue_shift);
}

static void pixel(uint32_t x, uint32_t y, uint32_t colour) {
    if (x >= fb_width || y >= fb_height) return;
    fb_pixels[(uint64_t)y * fb_pitch_pixels + x] = colour;
}

static void fill_rect(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t colour) {
    uint64_t x_end = (uint64_t)x + w;
    uint64_t y_end = (uint64_t)y + h;
    if (x_end > fb_width) x_end = fb_width;
    if (y_end > fb_height) y_end = fb_height;
    for (uint64_t py = y; py < y_end; ++py) {
        for (uint64_t px = x; px < x_end; ++px) {
            fb_pixels[py * fb_pitch_pixels + px] = colour;
        }
    }
}

static const uint8_t *find_glyph(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i) {
        if (glyphs[i].ch == c) return glyphs[i].row;
    }
    for (size_t i = 0; i < sizeof(glyphs) / sizeof(glyphs[0]); ++i) {
        if (glyphs[i].ch == '?') return glyphs[i].row;
    }
    return glyphs[sizeof(glyphs) / sizeof(glyphs[0]) - 1].row;
}

static void draw_cell(uint32_t col, uint32_t row, char c) {
    uint32_t x0 = col * CELL_W;
    uint32_t y0 = row * CELL_H;
    fill_rect(x0, y0, CELL_W, CELL_H, bg_pixel);
    const uint8_t *bits = find_glyph(c);
    for (uint32_t gy = 0; gy < 7; ++gy) {
        for (uint32_t gx = 0; gx < 5; ++gx) {
            if ((bits[gy] & (uint8_t)(1u << (4u - gx))) == 0) continue;
            uint32_t px = x0 + 1 + gx * 2;
            uint32_t py = y0 + 1 + gy * 2;
            pixel(px, py, fg_pixel);
            pixel(px + 1, py, fg_pixel);
            pixel(px, py + 1, fg_pixel);
            pixel(px + 1, py + 1, fg_pixel);
        }
    }
}

static void history_prepare_line(uint64_t line_id) {
    size_t slot = (size_t)(line_id % SCROLLBACK_LINES);
    if (scrollback_tag[slot] == line_id) return;
    for (size_t i = 0; i < MAX_COLS; ++i) scrollback_text[slot][i] = ' ';
    scrollback_length[slot] = 0u;
    scrollback_tag[slot] = line_id;
}

static void history_reset(void) {
    for (size_t i = 0; i < SCROLLBACK_LINES; ++i) {
        scrollback_tag[i] = UINT64_MAX;
        scrollback_length[i] = 0u;
    }
    live_line_id = 0u;
    oldest_line_id = 0u;
    scrollback_offset = 0u;
    scrollback_viewing = false;
    history_prepare_line(live_line_id);
}

static void history_advance_line(void) {
    if (!scrollback_capture_enabled) return;
    if (live_line_id != UINT64_MAX) ++live_line_id;
    if (live_line_id >= SCROLLBACK_LINES) {
        uint64_t candidate = live_line_id - (SCROLLBACK_LINES - 1u);
        if (candidate > oldest_line_id) oldest_line_id = candidate;
    }
    history_prepare_line(live_line_id);
    scrollback_offset = 0u;
    scrollback_viewing = false;
}

static void history_put_char(char c) {
    if (!scrollback_capture_enabled || cursor_col >= MAX_COLS) return;
    history_prepare_line(live_line_id);
    size_t slot = (size_t)(live_line_id % SCROLLBACK_LINES);
    scrollback_text[slot][cursor_col] = c;
    if (scrollback_length[slot] <= cursor_col)
        scrollback_length[slot] = (uint16_t)(cursor_col + 1u);
}

static void history_backspace(void) {
    if (!scrollback_capture_enabled) return;
    history_prepare_line(live_line_id);
    size_t slot = (size_t)(live_line_id % SCROLLBACK_LINES);
    if (cursor_col < MAX_COLS && scrollback_length[slot] > cursor_col) {
        scrollback_text[slot][cursor_col] = ' ';
        scrollback_length[slot] = (uint16_t)cursor_col;
    }
}

static uint64_t live_view_top(void) {
    uint64_t top = live_line_id >= (uint64_t)(rows - 1u) ?
                   live_line_id - (uint64_t)(rows - 1u) : oldest_line_id;
    if (top < oldest_line_id) top = oldest_line_id;
    return top;
}

static void draw_history_line(uint64_t line_id, uint32_t screen_row) {
    size_t slot = (size_t)(line_id % SCROLLBACK_LINES);
    if (scrollback_tag[slot] != line_id) return;
    size_t length = scrollback_length[slot];
    if (length > columns) length = columns;
    for (size_t col = 0; col < length; ++col)
        draw_cell((uint32_t)col, screen_row, scrollback_text[slot][col]);
}

static void draw_status_text(uint32_t row, const char *text) {
    uint32_t col = 0u;
    while (*text != '\0' && col < columns) draw_cell(col++, row, *text++);
}

static void render_live_history(void) {
    if (fb_pixels == NULL || rows == 0u) return;
    fill_rect(0, 0, (uint32_t)fb_width, (uint32_t)fb_height, bg_pixel);
    uint64_t top = live_view_top();
    for (uint32_t row = 0; row < rows; ++row) {
        uint64_t line_id = top + row;
        if (line_id <= live_line_id) draw_history_line(line_id, row);
    }
    uint64_t cursor_line = live_line_id >= top ? live_line_id - top : 0u;
    cursor_row = cursor_line < rows ? (uint32_t)cursor_line : rows - 1u;
    if (cursor_col >= columns) cursor_col = columns - 1u;
    cursor_visible = false;
}

static void render_scrollback(void) {
    if (fb_pixels == NULL || rows == 0u) return;
    fill_rect(0, 0, (uint32_t)fb_width, (uint32_t)fb_height, bg_pixel);
    draw_status_text(0u, "SCROLLBACK: PGUP OLDER / PGDN NEWER / ANY OTHER KEY RETURNS");
    if (rows <= 1u) return;
    uint32_t body_rows = rows - 1u;
    uint64_t end = live_line_id - scrollback_offset;
    uint64_t start = end >= (uint64_t)(body_rows - 1u) ?
                     end - (uint64_t)(body_rows - 1u) : oldest_line_id;
    if (start < oldest_line_id) start = oldest_line_id;
    for (uint32_t row = 0; row < body_rows; ++row) {
        uint64_t id = start + row;
        if (id <= end && id <= live_line_id) draw_history_line(id, row + 1u);
    }
    cursor_visible = false;
}

bool terminal_scrollback_is_viewing(void) { return scrollback_viewing; }

bool terminal_scrollback_handle_key(int key) {
    bool page_up = key == XA_KEY_PAGEUP;
    bool page_down = key == XA_KEY_PAGEDOWN;
    if (!page_up && !page_down && !scrollback_viewing) return false;
    if (!page_up && !page_down) {
        scrollback_viewing = false;
        scrollback_offset = 0u;
        render_live_history();
        return false; /* Re-process this key in the shell input editor. */
    }
    if (page_up) {
        uint64_t max_offset = live_line_id - oldest_line_id;
        uint32_t step = rows > 2u ? rows - 2u : 1u;
        if (max_offset == 0u) {
            speaker_beep_ms(25u);
            return true;
        }
        if ((uint64_t)scrollback_offset >= max_offset) {
            speaker_beep_ms(25u);
        } else {
            uint64_t next = (uint64_t)scrollback_offset + step;
            scrollback_offset = (uint32_t)(next > max_offset ? max_offset : next);
        }
        scrollback_viewing = scrollback_offset != 0u;
        render_scrollback();
        return true;
    }
    if (!scrollback_viewing || scrollback_offset == 0u) {
        speaker_beep_ms(25u);
        return true;
    }
    uint32_t step = rows > 2u ? rows - 2u : 1u;
    if (scrollback_offset <= step) {
        scrollback_offset = 0u;
        scrollback_viewing = false;
        render_live_history();
    } else {
        scrollback_offset -= step;
        render_scrollback();
    }
    return true;
}

void terminal_scrollback_clear(void) { history_reset(); }

void terminal_scrollback_capture(bool enabled) {
    bool was_enabled = scrollback_capture_enabled;
    scrollback_capture_enabled = enabled;
    if (!was_enabled && enabled) {
        scrollback_viewing = false;
        scrollback_offset = 0u;
        history_prepare_line(live_line_id);
        size_t slot = (size_t)(live_line_id % SCROLLBACK_LINES);
        cursor_col = scrollback_length[slot];
        if (cursor_col >= columns) cursor_col = columns - 1u;
        render_live_history();
    }
}

static void scroll_one_line(void) {
    if (rows == 0 || fb_height <= CELL_H) return;
    uint64_t copy_rows = fb_height - CELL_H;
    for (uint64_t y = 0; y < copy_rows; ++y) {
        volatile uint32_t *dst = fb_pixels + y * fb_pitch_pixels;
        volatile uint32_t *src = fb_pixels + (y + CELL_H) * fb_pitch_pixels;
        for (uint64_t x = 0; x < fb_width; ++x) dst[x] = src[x];
    }
    fill_rect(0, (uint32_t)(fb_height - CELL_H), (uint32_t)fb_width, CELL_H, bg_pixel);
    if (cursor_row > 0) cursor_row--;
}

static void advance_line(void) {
    cursor_col = 0;
    history_advance_line();
    cursor_row++;
    if (cursor_row >= rows) scroll_one_line();
}

bool terminal_init(void *framebuffer, uint64_t width, uint64_t height,
                   uint64_t pitch, uint16_t bpp, uint8_t memory_model,
                   uint8_t r_size, uint8_t r_shift,
                   uint8_t g_size, uint8_t g_shift,
                   uint8_t b_size, uint8_t b_shift) {
    if (framebuffer == NULL || width < CELL_W * 40 || height < CELL_H * 20 ||
        bpp != 32 || memory_model != 1 || (pitch % 4) != 0) return false;

    fb_pixels = (volatile uint32_t *)framebuffer;
    fb_width = width;
    fb_height = height;
    fb_pitch_pixels = pitch / 4;
    red_size = r_size; red_shift = r_shift;
    green_size = g_size; green_shift = g_shift;
    blue_size = b_size; blue_shift = b_shift;
    
    bg_pixel = make_pixel(0, 0, 0);
    fg_pixel = make_pixel(192, 192, 192);
    columns = (uint32_t)(width / CELL_W);
    rows = (uint32_t)(height / CELL_H);
    if (columns > MAX_COLS) columns = MAX_COLS;
    if (rows > MAX_ROWS) rows = MAX_ROWS;
    cursor_col = 0;
    cursor_row = 0;
    cursor_visible = false;
    history_reset();
    terminal_clear();
    return true;
}

void terminal_clear(void) {
    if (fb_pixels == NULL) return;
    fill_rect(0, 0, (uint32_t)fb_width, (uint32_t)fb_height, bg_pixel);
    cursor_col = 0;
    cursor_row = 0;
    cursor_visible = false;
    history_advance_line();
}

void terminal_cursor_set(bool visible) {
    if (fb_pixels == NULL || scrollback_viewing || cursor_col >= columns || cursor_row >= rows) return;
    if (cursor_visible == visible) return;
    uint32_t x = cursor_col * CELL_W;
    uint32_t y = cursor_row * CELL_H;
    if (visible) {
        /* Traditional DOS-style blinking block cursor at the insertion cell. */
        fill_rect(x + 1u, y + 1u, CELL_W - 2u, CELL_H - 2u, fg_pixel);
    } else {
        draw_cell(cursor_col, cursor_row, ' ');
    }
    cursor_visible = visible;
}

void terminal_set_cursor(uint32_t column, uint32_t row) {
    if (columns == 0u || rows == 0u) return;
    if (column >= columns) column = columns - 1u;
    if (row >= rows) row = rows - 1u;
    cursor_col = column;
    cursor_row = row;
    cursor_visible = false;
}

void terminal_set_color(uint8_t foreground, uint8_t background) {
    static const uint8_t palette[16][3] = {
        {0,0,0},{0,0,170},{0,170,0},{0,170,170},
        {170,0,0},{170,0,170},{170,85,0},{192,192,192},
        {85,85,85},{85,85,255},{85,255,85},{85,255,255},
        {255,85,85},{255,85,255},{255,255,85},{255,255,255}
    };
    foreground = foreground & 15u;
    background = background & 15u;
    fg_pixel = make_pixel(palette[foreground][0], palette[foreground][1], palette[foreground][2]);
    bg_pixel = make_pixel(palette[background][0], palette[background][1], palette[background][2]);
}

void terminal_putc(char c) {
    if (fb_pixels == NULL) return;
    if (scrollback_viewing) { scrollback_viewing = false; scrollback_offset = 0u; render_live_history(); }
    if (c == '\r') {
        cursor_col = 0;
        return;
    }
    if (c == '\n') {
        advance_line();
        return;
    }
    if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
        } else if (cursor_row > 0) {
            cursor_row--;
            cursor_col = columns - 1u;
        } else {
            return;
        }
        history_backspace();
        draw_cell(cursor_col, cursor_row, ' ');
        return;
    }
    if (c == '\t') {
        uint32_t target = (cursor_col + 4u) & ~3u;
        while (cursor_col < target) terminal_putc(' ');
        return;
    }
    if ((unsigned char)c < 32 || (unsigned char)c > 126) c = '?';
    history_put_char(c);
    draw_cell(cursor_col, cursor_row, c);
    cursor_col++;
    if (cursor_col >= columns) advance_line();
}

void terminal_write(const char *text) {
    if (text == NULL) return;
    while (*text != '\0') terminal_putc(*text++);
}

void terminal_newline(void) {
    terminal_putc('\n');
}

void terminal_write_u64(uint64_t value) {
    char buffer[21];
    size_t n = 0;
    if (value == 0) {
        terminal_putc('0');
        return;
    }
    while (value != 0 && n < sizeof(buffer)) {
        buffer[n++] = (char)('0' + (value % 10));
        value /= 10;
    }
    while (n > 0) terminal_putc(buffer[--n]);
}

uint32_t terminal_get_columns(void) {
    return columns;
}

uint32_t terminal_get_rows(void) {
    return rows;
}
