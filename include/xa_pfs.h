#ifndef XA_PFS_H
#define XA_PFS_H

#include "xa_block.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_PFS_MAX_FILES 64u
#define XA_PFS_NAME_MAX 39u
#define XA_PFS_MAX_FILE_SIZE (1024u * 1024u)
#define XA_PFS_TABLE_BYTES 4096u

typedef struct {
    char name[40];
    uint64_t size_bytes;
} xa_pfs_dirent_t;

typedef struct {
    uint64_t generation;
    uint64_t volume_sectors;
    uint64_t data_sectors;
    uint64_t used_sectors;
    uint64_t free_sectors;
    uint32_t file_count;
    uint32_t version;
    bool read_only;
    bool dirty;
    bool recovery_required;
} xa_pfs_info_t;

typedef enum {
    XA_PFS_MOUNT_OK = 0,
    XA_PFS_MOUNT_BAD_ARGUMENT,
    XA_PFS_MOUNT_BAD_GEOMETRY,
    XA_PFS_MOUNT_IO_ERROR,
    XA_PFS_MOUNT_NO_VALID_SUPERBLOCK,
    XA_PFS_MOUNT_TABLE_CRC_ERROR,
    XA_PFS_MOUNT_METADATA_ERROR,
    XA_PFS_MOUNT_UNSUPPORTED_VERSION,
    XA_PFS_MOUNT_NO_PARTITIONS,
    XA_PFS_MOUNT_PARTITION_NOT_FOUND,
    XA_PFS_MOUNT_PARTITION_TABLE_ERROR
} xa_pfs_mount_result_t;

typedef struct {
    uint32_t files_checked;
    uint32_t files_failed;
    bool metadata_valid;
} xa_pfs_check_report_t;

typedef struct {
    const xa_block_device_t *device;
    uint64_t generation;
    uint32_t version;
    uint8_t active_table;
    uint8_t active_superblock;
    bool mounted;
    bool dirty;
    bool recovery_required;
    bool check_passed;
    uint8_t table[XA_PFS_TABLE_BYTES];
} xa_pfs_t;

bool xa_pfs_format(const xa_block_device_t *device);
bool xa_pfs_mount(xa_pfs_t *fs, const xa_block_device_t *device);
xa_pfs_mount_result_t xa_pfs_mount_ex(xa_pfs_t *fs, const xa_block_device_t *device);
bool xa_pfs_write(xa_pfs_t *fs, const char *name, const void *data, size_t size);
bool xa_pfs_read(xa_pfs_t *fs, const char *name, void *buffer,
                 size_t capacity, size_t *size_out);
bool xa_pfs_read_range(xa_pfs_t *fs, const char *name, uint64_t offset,
                       void *buffer, size_t capacity, size_t *read_out);
bool xa_pfs_verify_file(xa_pfs_t *fs, const char *name);
bool xa_pfs_remove(xa_pfs_t *fs, const char *name);
bool xa_pfs_rename(xa_pfs_t *fs, const char *old_name, const char *new_name);
bool xa_pfs_get_info(const xa_pfs_t *fs, xa_pfs_info_t *info);
bool xa_pfs_check(xa_pfs_t *fs, xa_pfs_check_report_t *report);
/* A dirty v2 volume is writable only after a successful full check and an
 * explicit acknowledgement. Clean unmount writes a clean-state superblock. */
bool xa_pfs_acknowledge_check(xa_pfs_t *fs);
bool xa_pfs_finish_unmount(xa_pfs_t *fs);
size_t xa_pfs_list(const xa_pfs_t *fs, xa_pfs_dirent_t *entries, size_t capacity);

#endif
