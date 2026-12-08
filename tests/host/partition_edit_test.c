#include "xa_partition_edit.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SECTORS 16384u
static uint8_t disk[SECTORS][512];
static uint64_t fail_write_lba = UINT64_MAX;
static bool fail_once;
static bool corrupt_after_write;
static bool rd(void *ctx, uint64_t lba, uint32_t n, void *buf) {
    (void)ctx; if (buf == NULL || n == 0u || lba >= SECTORS || n > SECTORS - lba) return false;
    memcpy(buf, disk[lba], (size_t)n * 512u); return true;
}
static bool wr(void *ctx, uint64_t lba, uint32_t n, const void *buf) {
    (void)ctx; if (buf == NULL || n == 0u || lba >= SECTORS || n > SECTORS - lba) return false;
    if (fail_once && fail_write_lba >= lba && fail_write_lba < lba + n) { fail_once = false; return false; }
    memcpy(disk[lba], buf, (size_t)n * 512u);
    if (corrupt_after_write) { disk[lba][0] ^= 0x01u; corrupt_after_write = false; }
    return true;
}
static xa_block_device_t dev(bool ro) { xa_block_device_t d = {NULL, SECTORS, 512u, ro, rd, wr}; return d; }
static void test_init_create_delete_type(void) {
    memset(disk, 0, sizeof(disk)); xa_block_device_t d = dev(false); uint8_t preview[512];
    assert(xa_mbr_plan_init(&d, preview) == XA_MBR_EDIT_OK);
    assert(disk[0][510] == 0u); /* Planning must not touch media. */
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_OK);
    xa_partition_t created;
    assert(xa_mbr_plan_create(&d, 0x0cu, 2u, preview, &created) == XA_MBR_EDIT_OK);
    assert(created.first_lba == 2048u && created.sector_count == 4096u);
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_OK);
    xa_partition_t parts[16]; xa_partition_table_t table;
    assert(xa_partition_scan(&d, parts, 16u, &table) == 1u && table == XA_PARTITION_MBR);
    assert(parts[0].first_lba % 2048u == 0u);
    assert(xa_mbr_plan_create(&d, 0x83u, 1u, preview, &created) == XA_MBR_EDIT_OK);
    assert(created.first_lba == 6144u);
    assert(xa_mbr_plan_set_type(&d, 0u, 0x83u, preview, NULL) == XA_MBR_EDIT_OK);
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_OK);
    uint8_t old_type = 0u;
    assert(xa_mbr_plan_set_type(&d, 0u, 0x07u, preview, &old_type) == XA_MBR_EDIT_OK && old_type == 0x83u);
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_OK);
    assert(xa_mbr_plan_delete(&d, 0u, preview, NULL) == XA_MBR_EDIT_OK);
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_OK);
    assert(xa_partition_scan(&d, parts, 16u, &table) == 0u);
}
static void test_refuse_gpt_and_readonly_commit(void) {
    memset(disk, 0, sizeof(disk)); xa_block_device_t d = dev(false); uint8_t preview[512];
    disk[0][446 + 4] = 0xeeu; disk[0][510] = 0x55u; disk[0][511] = 0xaau;
    assert(xa_mbr_plan_init(&d, preview) == XA_MBR_EDIT_GPT_READ_ONLY);
    d.read_only = true;
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_INVALID);
}
static void test_reject_extended_and_bad_partition(void) {
    memset(disk, 0, sizeof(disk)); xa_block_device_t d = dev(false); uint8_t preview[512];
    disk[0][510] = 0x55u; disk[0][511] = 0xaau;
    disk[0][446 + 4] = 0x0fu;
    disk[0][446 + 8] = 8u; disk[0][446 + 12] = 16u;
    assert(xa_mbr_plan_create(&d, 0x83u, 1u, preview, NULL) == XA_MBR_EDIT_INVALID);
}

static void test_mbr_commit_write_failure_and_readback_mismatch(void) {
    memset(disk, 0, sizeof(disk));
    xa_block_device_t d = dev(false);
    uint8_t preview[512];
    assert(xa_mbr_plan_init(&d, preview) == XA_MBR_EDIT_OK);
    fail_write_lba = 0u; fail_once = true;
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_IO_ERROR);
    assert(disk[0][510] == 0u && disk[0][511] == 0u);

    corrupt_after_write = true;
    assert(xa_mbr_commit(&d, preview) == XA_MBR_EDIT_VERIFY_ERROR);
}

int main(void) {
    test_init_create_delete_type(); test_refuse_gpt_and_readonly_commit(); test_reject_extended_and_bad_partition();
    test_mbr_commit_write_failure_and_readback_mismatch();
    puts("partition_edit_test: PASS"); return 0;
}
