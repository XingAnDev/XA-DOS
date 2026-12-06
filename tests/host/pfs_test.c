#include "xa_pfs.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DISK_SECTORS 4096u
static uint8_t disk[DISK_SECTORS][XA_BLOCK_SECTOR_SIZE];
static uint64_t fail_write_lba = UINT64_MAX;
static bool fail_once;

static bool mem_read(void *context, uint64_t lba, uint32_t count, void *buffer) {
    (void)context;
    if (buffer == NULL || count == 0u || lba >= DISK_SECTORS || count > DISK_SECTORS - lba) return false;
    memcpy(buffer, &disk[lba][0], (size_t)count * XA_BLOCK_SECTOR_SIZE);
    return true;
}
static bool mem_write(void *context, uint64_t lba, uint32_t count, const void *buffer) {
    (void)context;
    if (buffer == NULL || count == 0u || lba >= DISK_SECTORS || count > DISK_SECTORS - lba) return false;
    if (fail_once && fail_write_lba >= lba && fail_write_lba < lba + count) {
        fail_once = false;
        return false;
    }
    memcpy(&disk[lba][0], buffer, (size_t)count * XA_BLOCK_SECTOR_SIZE);
    return true;
}

static xa_block_device_t make_device(bool read_only) {
    xa_block_device_t device = {NULL, DISK_SECTORS, XA_BLOCK_SECTOR_SIZE,
                                read_only, mem_read, mem_write};
    return device;
}

static void test_format_write_remount_and_crc(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));

    xa_pfs_t fs;
    assert(xa_pfs_mount(&fs, &device));
    uint8_t content[700];
    for (size_t i = 0; i < sizeof(content); ++i) content[i] = (uint8_t)(i ^ 0xA5u);
    assert(xa_pfs_write(&fs, "DATA.BIN", content, sizeof(content)));
    assert(xa_pfs_verify_file(&fs, "DATA.BIN"));
    assert(xa_pfs_rename(&fs, "DATA.BIN", "RENAMED.BIN"));
    assert(!xa_pfs_rename(&fs, "RENAMED.BIN", "RENAMED.BIN"));
    xa_pfs_info_t info;
    assert(xa_pfs_get_info(&fs, &info));
    assert(info.file_count == 1u && info.used_sectors == 2u && info.free_sectors > 0u);
    xa_pfs_check_report_t report;
    assert(xa_pfs_check(&fs, &report));
    assert(report.metadata_valid && report.files_checked == 1u && report.files_failed == 0u);

    xa_pfs_t remounted;
    assert(xa_pfs_mount(&remounted, &device));
    uint8_t readback[700]; size_t actual = 0u;
    assert(xa_pfs_read(&remounted, "RENAMED.BIN", readback, sizeof(readback), &actual));
    assert(actual == sizeof(content) && memcmp(content, readback, sizeof(content)) == 0);

    disk[19u][0] ^= 0x80u;
    assert(!xa_pfs_verify_file(&remounted, "RENAMED.BIN"));
    assert(!xa_pfs_read(&remounted, "RENAMED.BIN", readback, sizeof(readback), &actual));
    assert(!xa_pfs_check(&remounted, &report));
    assert(report.files_failed == 1u);
}

static void test_uncertain_superblock_commit_requires_remount(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));
    xa_pfs_t fs;
    assert(xa_pfs_mount(&fs, &device));

    fail_write_lba = 2u; /* Alternate superblock: completion outcome is uncertain. */
    fail_once = true;
    const char value[] = "atomic commit check";
    assert(!xa_pfs_write(&fs, "COMMIT.TXT", value, sizeof(value)));
    assert(!fs.mounted);

    xa_pfs_t recovered;
    assert(xa_pfs_mount(&recovered, &device));
    xa_pfs_dirent_t entries[XA_PFS_MAX_FILES];
    assert(xa_pfs_list(&recovered, entries, XA_PFS_MAX_FILES) == 0u);
    assert(xa_pfs_write(&recovered, "COMMIT.TXT", value, sizeof(value)));
}

static void test_readonly_and_remove(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));
    xa_pfs_t fs;
    assert(xa_pfs_mount(&fs, &device));
    const char text[] = "persistent";
    assert(xa_pfs_write(&fs, "NOTE.TXT", text, sizeof(text)));
    assert(xa_pfs_remove(&fs, "NOTE.TXT"));
    assert(xa_pfs_list(&fs, NULL, 0u) == 0u);

    xa_block_device_t readonly = make_device(true);
    xa_pfs_t ro_fs;
    assert(xa_pfs_mount(&ro_fs, &readonly));
    assert(!xa_pfs_write(&ro_fs, "RO.TXT", text, sizeof(text)));
    assert(!xa_pfs_remove(&ro_fs, "NOTE.TXT"));
    assert(!xa_pfs_format(&readonly));
}


static void test_corrupt_newest_superblock_falls_back_to_previous_generation(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));
    xa_pfs_t fs;
    assert(xa_pfs_mount(&fs, &device));
    const char text[] = "new generation";
    assert(xa_pfs_write(&fs, "NEW.TXT", text, sizeof(text)));
    /* The first write commits generation 2 to the alternate superblock at LBA 2. */
    disk[2][0] ^= 0x01u;
    xa_pfs_t recovered;
    assert(xa_pfs_mount(&recovered, &device));
    assert(recovered.generation == 1u);
    assert(xa_pfs_list(&recovered, NULL, 0u) == 0u);
}

int main(void) {
    test_format_write_remount_and_crc();
    test_uncertain_superblock_commit_requires_remount();
    test_readonly_and_remove();
    test_corrupt_newest_superblock_falls_back_to_previous_generation();
    puts("XAPFS persistence, CRC, remount, read-only and commit recovery tests: PASS");
    return 0;
}
