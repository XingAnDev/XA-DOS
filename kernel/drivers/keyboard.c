#include "xa.h"

#define KBD_STATUS 0x64
#define KBD_DATA   0x60

static bool shift_down;
static bool caps_lock;
static bool extended_prefix;

static const char keymap[128] = {
    [0x02]='1',[0x03]='2',[0x04]='3',[0x05]='4',[0x06]='5',
    [0x07]='6',[0x08]='7',[0x09]='8',[0x0A]='9',[0x0B]='0',
    [0x0C]='-',[0x0D]='=',[0x0E]='\b',[0x0F]='\t',
    [0x10]='q',[0x11]='w',[0x12]='e',[0x13]='r',[0x14]='t',
    [0x15]='y',[0x16]='u',[0x17]='i',[0x18]='o',[0x19]='p',
    [0x1A]='[',[0x1B]=']',[0x1C]='\n',
    [0x1E]='a',[0x1F]='s',[0x20]='d',[0x21]='f',[0x22]='g',
    [0x23]='h',[0x24]='j',[0x25]='k',[0x26]='l',[0x27]=';',
    [0x28]='\'',[0x29]='`',[0x2B]='\\',
    [0x2C]='z',[0x2D]='x',[0x2E]='c',[0x2F]='v',[0x30]='b',
    [0x31]='n',[0x32]='m',[0x33]=',',[0x34]='.',[0x35]='/',
    [0x39]=' '
};

static const char keymap_shift[128] = {
    [0x02]='!',[0x03]='@',[0x04]='#',[0x05]='$',[0x06]='%',
    [0x07]='^',[0x08]='&',[0x09]='*',[0x0A]='(',[0x0B]=')',
    [0x0C]='_',[0x0D]='+',[0x0E]='\b',[0x0F]='\t',
    [0x10]='Q',[0x11]='W',[0x12]='E',[0x13]='R',[0x14]='T',
    [0x15]='Y',[0x16]='U',[0x17]='I',[0x18]='O',[0x19]='P',
    [0x1A]='{',[0x1B]='}',[0x1C]='\n',
    [0x1E]='A',[0x1F]='S',[0x20]='D',[0x21]='F',[0x22]='G',
    [0x23]='H',[0x24]='J',[0x25]='K',[0x26]='L',[0x27]=':',
    [0x28]='"',[0x29]='~',[0x2B]='|',
    [0x2C]='Z',[0x2D]='X',[0x2E]='C',[0x2F]='V',[0x30]='B',
    [0x31]='N',[0x32]='M',[0x33]='<',[0x34]='>',[0x35]='?',
    [0x39]=' '
};

void keyboard_init(void) {
    shift_down = false;
    caps_lock = false;
    extended_prefix = false;
    /* Enable the first PS/2 port. The loop is bounded in case no controller exists. */
    for (uint32_t i = 0; i < 100000; ++i) {
        if ((arch_inb(KBD_STATUS) & 0x02) == 0) {
            arch_outb(KBD_STATUS, 0xAE);
            break;
        }
    }
}

int keyboard_try_getchar(void) {
    for (unsigned drained = 0; drained < 32u; ++drained) {
        if ((arch_inb(KBD_STATUS) & 0x01u) == 0u) return -1;
        uint8_t sc = arch_inb(KBD_DATA);
        if (sc == 0xE0u) { extended_prefix = true; continue; }
        if (extended_prefix) {
            extended_prefix = false;
            if ((sc & 0x80u) != 0u) continue;
            int key = 0;
            if (sc == 0x48u) key = XA_KEY_UP;
            else if (sc == 0x50u) key = XA_KEY_DOWN;
            else if (sc == 0x4Bu) key = XA_KEY_LEFT;
            else if (sc == 0x4Du) key = XA_KEY_RIGHT;
            else if (sc == 0x49u) key = XA_KEY_PAGEUP;
            else if (sc == 0x51u) key = XA_KEY_PAGEDOWN;
            if (key != 0) { terminal_cursor_set(false); return key; }
            continue;
        }
        bool released = (sc & 0x80u) != 0u;
        uint8_t code = (uint8_t)(sc & 0x7Fu);
        if (code == 0x2Au || code == 0x36u) { shift_down = !released; continue; }
        if (released) continue;
        if (code == 0x01u) { terminal_cursor_set(false); return 27; }
        if (code >= 0x3Bu && code <= 0x44u) {
            terminal_cursor_set(false);
            return XA_KEY_F1 + (int)(code - 0x3Bu);
        }
        if (code == 0x57u || code == 0x58u) {
            terminal_cursor_set(false);
            return code == 0x57u ? XA_KEY_F11 : XA_KEY_F12;
        }
        if (code == 0x3Au) { caps_lock = !caps_lock; continue; }
        if (code >= 128u) continue;
        char ch = shift_down ? keymap_shift[code] : keymap[code];
        if (ch == '\0') continue;
        if (ch >= 'a' && ch <= 'z' && (caps_lock ^ shift_down)) ch = (char)(ch - 'a' + 'A');
        terminal_cursor_set(false);
        return (unsigned char)ch;
    }
    return -1;
}

int keyboard_getchar(void) {
    uint64_t last_blink = timer_get_ms();
    bool cursor_visible = true;
    terminal_cursor_set(true);
    for (;;) {
        int key = keyboard_try_getchar();
        if (key >= 0) return key;
        uint64_t now = timer_get_ms();
        if (now - last_blink >= 500u) {
            last_blink = now;
            cursor_visible = !cursor_visible;
            terminal_cursor_set(cursor_visible);
        }
        timer_wait_ms(1u);
        __asm__ volatile ("pause");
    }
}
