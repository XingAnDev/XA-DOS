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

static void put32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static uint32_t crc32_local(const uint8_t *data, size_t length) {
    return xa_crc32(data, length);
}
static void recalc_superblock_crc(uint8_t *sb) {
    put32le(sb + 508u, 0u);
    put32le(sb + 508u, crc32_local(sb, XA_BLOCK_SECTOR_SIZE));
}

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
    assert(xa_pfs_verify_file(&fs, "data.bin"));
    assert(xa_pfs_rename(&fs, "DATA.BIN", "RENAMED.BIN"));
    assert(!xa_pfs_rename(&fs, "RENAMED.BIN", "RENAMED.BIN"));
    xa_pfs_info_t info;
    assert(xa_pfs_get_info(&fs, &info));
    assert(info.file_count == 1u && info.used_sectors == 2u && info.free_sectors > 0u);
    assert(info.version == 2u && info.dirty && !info.recovery_required);
    xa_pfs_check_report_t report;
    assert(xa_pfs_check(&fs, &report));
    assert(report.metadata_valid && report.files_checked == 1u && report.files_failed == 0u);

    xa_pfs_t remounted;
    assert(xa_pfs_mount(&remounted, &device));
    uint8_t readback[700]; size_t actual = 0u;
    assert(xa_pfs_read(&remounted, "renamed.bin", readback, sizeof(readback), &actual));
    assert(actual == sizeof(content) && memcmp(content, readback, sizeof(content)) == 0);
    xa_pfs_info_t remount_info;
    assert(xa_pfs_get_info(&remounted, &remount_info));
    assert(remount_info.version == 2u && remount_info.dirty && remount_info.recovery_required);
    assert(remount_info.read_only);
    assert(xa_pfs_check(&remounted, &report));
    assert(xa_pfs_acknowledge_check(&remounted));
    assert(xa_pfs_get_info(&remounted, &remount_info));
    assert(!remount_info.dirty && !remount_info.recovery_required && !remount_info.read_only);
    assert(xa_pfs_finish_unmount(&remounted));
    xa_pfs_t clean_remount;
    assert(xa_pfs_mount(&clean_remount, &device));
    assert(!clean_remount.dirty && !clean_remount.recovery_required);

    disk[19u][0] ^= 0x80u;
    assert(!xa_pfs_verify_file(&clean_remount, "RENAMED.BIN"));
    assert(!xa_pfs_read(&clean_remount, "RENAMED.BIN", readback, sizeof(readback), &actual));
    assert(!xa_pfs_check(&clean_remount, &report));
    assert(report.files_failed == 1u);
}

static void test_uncertain_superblock_commit_requires_remount(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));
    xa_pfs_t fs;
    assert(xa_pfs_mount(&fs, &device));

    fail_write_lba = 2u; /* Dirty-state superblock: completion outcome is uncertain. */
    fail_once = true;
    const char value[] = "atomic commit check";
    assert(!xa_pfs_write(&fs, "COMMIT.TXT", value, sizeof(value)));
    assert(!fs.mounted);

    xa_pfs_t recovered;
    assert(xa_pfs_mount(&recovered, &device));
    xa_pfs_dirent_t entries[XA_PFS_MAX_FILES];
    assert(xa_pfs_list(&recovered, entries, XA_PFS_MAX_FILES) == 0u);
    assert(!recovered.recovery_required);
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
    /* The dirty marker is committed before file data; the data/table commit
       then lands in the other superblock. Corrupting it falls back to the
       previous empty generation, which must remain read-only until checked. */
    disk[1][0] ^= 0x01u;
    xa_pfs_t recovered;
    assert(xa_pfs_mount(&recovered, &device));
    assert(recovered.generation == 2u);
    assert(recovered.dirty && recovered.recovery_required);
    assert(xa_pfs_list(&recovered, NULL, 0u) == 0u);
    xa_pfs_check_report_t report;
    assert(xa_pfs_check(&recovered, &report));
    assert(xa_pfs_acknowledge_check(&recovered));
    assert(!recovered.recovery_required);
}


static void test_legacy_v1_mount_compatibility(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));
    uint8_t *sb = &disk[1][0];
    memcpy(sb, "XAPFS1\0\0", 8u);
    put32le(sb + 8u, 1u);
    put32le(sb + 48u, 0u);
    put32le(sb + 52u, 0u);
    recalc_superblock_crc(sb);
    xa_pfs_t legacy;
    assert(xa_pfs_mount(&legacy, &device));
    assert(legacy.version == 1u && !legacy.dirty && !legacy.recovery_required);
    const char value[] = "legacy volume remains writable";
    assert(xa_pfs_write(&legacy, "LEGACY.TXT", value, sizeof(value)));
    assert(xa_pfs_finish_unmount(&legacy));
    xa_pfs_t again;
    assert(xa_pfs_mount(&again, &device));
    assert(again.version == 1u);
    assert(xa_pfs_list(&again, NULL, 0u) == 1u);
}

static void test_mount_diagnostics_and_transactional_failure(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    xa_pfs_t fs;
    memset(&fs, 0, sizeof(fs));
    assert(xa_pfs_mount_ex(&fs, &device) == XA_PFS_MOUNT_NO_VALID_SUPERBLOCK);
    assert(!fs.mounted);

    assert(xa_pfs_format(&device));
    assert(xa_pfs_mount_ex(&fs, &device) == XA_PFS_MOUNT_OK);
    uint64_t generation = fs.generation;

    /* An invalid replacement device must not erase the currently mounted state. */
    xa_block_device_t invalid = device;
    invalid.sector_size = 4096u;
    assert(xa_pfs_mount_ex(&fs, &invalid) == XA_PFS_MOUNT_BAD_GEOMETRY);
    assert(fs.mounted && fs.generation == generation && fs.device == &device);

    /* Corrupt both superblocks: distinguish an unformatted/corrupt volume. */
    disk[1][0] ^= 0xFFu;
    disk[2][0] ^= 0xFFu;
    xa_pfs_t failed;
    memset(&failed, 0, sizeof(failed));
    assert(xa_pfs_mount_ex(&failed, &device) == XA_PFS_MOUNT_NO_VALID_SUPERBLOCK);
    assert(!failed.mounted);
}

static void test_unknown_version_diagnostic_requires_valid_superblock_crc(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t device = make_device(false);
    assert(xa_pfs_format(&device));

    /* An intact signature + checksum lets us identify a newer format safely. */
    put32le(&disk[1][8], 99u);
    recalc_superblock_crc(&disk[1][0]);
    xa_pfs_t fs;
    memset(&fs, 0, sizeof(fs));
    assert(xa_pfs_mount_ex(&fs, &device) == XA_PFS_MOUNT_UNSUPPORTED_VERSION);
    assert(!fs.mounted);

    /* Corrupt metadata must not be misreported as a valid unsupported format. */
    disk[1][508] ^= 0x80u;
    assert(xa_pfs_mount_ex(&fs, &device) == XA_PFS_MOUNT_NO_VALID_SUPERBLOCK);
}

int main(void) {
    test_format_write_remount_and_crc();
    test_uncertain_superblock_commit_requires_remount();
    test_readonly_and_remove();
    test_corrupt_newest_superblock_falls_back_to_previous_generation();
    test_legacy_v1_mount_compatibility();
    test_mount_diagnostics_and_transactional_failure();
    test_unknown_version_diagnostic_requires_valid_superblock_crc();
    puts("XAPFS v1/v2, case-insensitive names, dirty-state recovery, CRC, and mount diagnostic tests: PASS");
    return 0;
}
