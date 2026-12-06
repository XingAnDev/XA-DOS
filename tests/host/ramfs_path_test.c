#include "xa_fs.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

void terminal_write(const char *text) { (void)text; }
void terminal_write_u64(uint64_t value) { (void)value; }
void terminal_putc(char value) { (void)value; }
void terminal_newline(void) { }

int main(void) {
    xa_fs_init();
    assert(xa_fs_mkdir("OS:\\TEMP") == XA_FS_OK);
    assert(xa_fs_write("OS:\\TEMP\\A.TXT", "safe", false) == XA_FS_OK);

    char data[16] = {0};
    size_t size = 0u;
    assert(xa_fs_read_bytes("OS:\\TEMP\\A.TXT", data, sizeof(data), &size) == XA_FS_OK);
    assert(size == 4u && data[0] == 's' && data[3] == 'e');

    /* Bounded path parsing rejects a non-terminated buffer at the limit. */
    char long_path[XA_FS_PATH_MAX];
    for (size_t i = 0; i < sizeof(long_path); ++i) long_path[i] = 'A';
    assert(xa_fs_chdir(long_path) == XA_FS_INVALID_PATH);

    /* Bounded text scanning rejects oversized content before copying it. */
    char long_text[XA_FS_FILE_MAX + 1u];
    for (size_t i = 0; i < sizeof(long_text); ++i) long_text[i] = 'X';
    assert(xa_fs_write("OS:\\TEMP\\TOO-LONG.TXT", long_text, false) == XA_FS_FILE_TOO_LARGE);

    /* Short drive-like strings must not be indexed past their terminator. */
    assert(xa_fs_chdir("O") == XA_FS_NOT_FOUND);
    assert(xa_fs_chdir("OS") == XA_FS_NOT_FOUND);
    assert(xa_fs_chdir("C:") == XA_FS_NOT_FOUND);

    puts("RAMFS bounded path/text and basic persistence-in-RAM tests: PASS");
    return 0;
}
