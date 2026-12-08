#ifndef XA_BLOCK_H
#define XA_BLOCK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_BLOCK_SECTOR_SIZE 512u
#define XA_BLOCK_MAX_TRANSFER_SECTORS 128u
#define XA_PARTITION_MAX_RESULTS 16u

typedef bool (*xa_block_read_fn)(void *context, uint64_t lba,
                                 uint32_t sector_count, void *buffer);
typedef bool (*xa_block_write_fn)(void *context, uint64_t lba,
                                  uint32_t sector_count, const void *buffer);

typedef struct {
    void *context;
    uint64_t sector_count;
    uint32_t sector_size;
    bool read_only;
    xa_block_read_fn read;
    xa_block_write_fn write;
} xa_block_device_t;

typedef struct { const xa_block_device_t *parent; uint64_t start_lba; uint64_t sector_count; } xa_block_slice_t;

typedef enum {
    XA_PARTITION_NONE = 0,
    XA_PARTITION_MBR,
    XA_PARTITION_GPT
} xa_partition_table_t;

typedef struct {
    uint8_t type_guid[16];
    uint8_t unique_guid[16];
    uint8_t mbr_type;
    uint64_t first_lba;
    uint64_t sector_count;
    bool bootable;
} xa_partition_t;

bool xa_block_read(const xa_block_device_t *device, uint64_t lba,
                   uint32_t sector_count, void *buffer);
bool xa_block_write(const xa_block_device_t *device, uint64_t lba,
                    uint32_t sector_count, const void *buffer);
uint32_t xa_crc32(const void *data, size_t length);
/* Returns the number of valid partitions, 0 for an empty disk, or SIZE_MAX on error. */
bool xa_block_slice_init(xa_block_slice_t *slice, xa_block_device_t *view,
                         const xa_block_device_t *parent, const xa_partition_t *partition);
size_t xa_partition_scan(const xa_block_device_t *device,
                         xa_partition_t *partitions, size_t capacity,
                         xa_partition_table_t *table_type);

#endif
