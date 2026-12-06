#include "xa_block.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define DISK_SECTORS 64u
static uint8_t disk[DISK_SECTORS][XA_BLOCK_SECTOR_SIZE];

static bool mem_read(void *context, uint64_t lba, uint32_t count, void *buffer) {
    (void)context;
    if (lba >= DISK_SECTORS || count > DISK_SECTORS - lba) return false;
    memcpy(buffer, &disk[lba][0], (size_t)count * XA_BLOCK_SECTOR_SIZE);
    return true;
}

static bool mem_write(void *context, uint64_t lba, uint32_t count, const void *buffer) {
    (void)context;
    if (lba >= DISK_SECTORS || count > DISK_SECTORS - lba) return false;
    memcpy(&disk[lba][0], buffer, (size_t)count * XA_BLOCK_SECTOR_SIZE);
    return true;
}

static void put_le32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16); p[3] = (uint8_t)(value >> 24);
}

static void put_le64(uint8_t *p, uint64_t value) {
    put_le32(p, (uint32_t)value);
    put_le32(p + 4, (uint32_t)(value >> 32));
}

static void test_block_bounds_and_readonly(void) {
    xa_block_device_t dev = {0, DISK_SECTORS, XA_BLOCK_SECTOR_SIZE, false, mem_read, mem_write};
    uint8_t sector[512] = {0};
    assert(xa_block_read(&dev, 0, 1, sector));
    assert(!xa_block_read(&dev, DISK_SECTORS, 1, sector));
    assert(!xa_block_read(&dev, DISK_SECTORS - 1u, 2, sector));
    assert(!xa_block_read(&dev, 0, XA_BLOCK_MAX_TRANSFER_SECTORS + 1u, sector));
    assert(xa_block_write(&dev, 4, 1, sector));
    dev.read_only = true;
    assert(!xa_block_write(&dev, 4, 1, sector));
}

static void test_mbr_parser(void) {
    memset(disk, 0, sizeof(disk));
    disk[0][446] = 0x80;
    disk[0][450] = 0x0c;
    put_le32(&disk[0][454], 8);
    put_le32(&disk[0][458], 20);
    disk[0][510] = 0x55; disk[0][511] = 0xaa;
    xa_block_device_t dev = {0, DISK_SECTORS, XA_BLOCK_SECTOR_SIZE, true, mem_read, NULL};
    xa_partition_t parts[4];
    xa_partition_table_t type;
    size_t count = xa_partition_scan(&dev, parts, 4, &type);
    assert(count == 1 && type == XA_PARTITION_MBR);
    assert(parts[0].mbr_type == 0x0c && parts[0].first_lba == 8 && parts[0].sector_count == 20);
    assert(parts[0].bootable);

    put_le32(&disk[0][458], 1000);
    assert(xa_partition_scan(&dev, parts, 4, &type) == SIZE_MAX);
    put_le32(&disk[0][458], 20);
    put_le32(&disk[0][470], 12); /* second MBR entry overlaps the first */
    put_le32(&disk[0][474], 10);
    disk[0][466] = 0x83;
    assert(xa_partition_scan(&dev, parts, 4, &type) == SIZE_MAX);
}

static void test_gpt_parser_and_crc_rejection(void) {
    memset(disk, 0, sizeof(disk));
    /* Protective MBR. */
    disk[0][450] = 0xee;
    put_le32(&disk[0][454], 1);
    put_le32(&disk[0][458], DISK_SECTORS - 1u);
    disk[0][510] = 0x55; disk[0][511] = 0xaa;

    /* One standard 128-byte GPT entry in LBA 2. */
    uint8_t *entry = &disk[2][0];
    entry[0] = 0x28; entry[1] = 0x73; entry[2] = 0x2a; entry[3] = 0xc1;
    entry[16] = 0x11;
    put_le64(&entry[32], 4);
    put_le64(&entry[40], 20);
    uint32_t entries_crc = xa_crc32(disk[2], XA_BLOCK_SECTOR_SIZE);

    uint8_t *header = &disk[1][0];
    memcpy(header, "EFI PART", 8);
    put_le32(&header[8], 0x00010000u);
    put_le32(&header[12], 92);
    put_le64(&header[24], 1);
    put_le64(&header[32], DISK_SECTORS - 1u);
    put_le64(&header[40], 3);
    put_le64(&header[48], DISK_SECTORS - 2u);
    put_le64(&header[72], 2);
    put_le32(&header[80], 4);
    put_le32(&header[84], 128);
    put_le32(&header[88], entries_crc);
    put_le32(&header[16], xa_crc32(header, 92));

    xa_block_device_t dev = {0, DISK_SECTORS, XA_BLOCK_SECTOR_SIZE, true, mem_read, NULL};
    xa_partition_t parts[4];
    xa_partition_table_t type;
    assert(xa_partition_scan(&dev, parts, 4, &type) == 1);
    assert(type == XA_PARTITION_GPT);
    assert(parts[0].first_lba == 4 && parts[0].sector_count == 17);

    parts[0].first_lba = 0xdeadbeefu;
    disk[2][0] ^= 1u;
    assert(xa_partition_scan(&dev, parts, 4, &type) == SIZE_MAX);
    assert(parts[0].first_lba == 0xdeadbeefu); /* invalid table is never partially committed */
}

static void test_crc32_vector(void) {
    static const char vector[] = "123456789";
    assert(xa_crc32(vector, sizeof(vector) - 1u) == 0xcbf43926u);
}

int main(void) {
    test_block_bounds_and_readonly();
    test_mbr_parser();
    test_gpt_parser_and_crc_rejection();
    test_crc32_vector();
    puts("block_partition_test: PASS");
    return 0;
}
