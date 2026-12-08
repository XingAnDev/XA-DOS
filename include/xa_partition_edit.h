#ifndef XA_PARTITION_EDIT_H
#define XA_PARTITION_EDIT_H

#include "xa_block.h"
#include <stdbool.h>
#include <stdint.h>

typedef enum {
    XA_MBR_EDIT_OK = 0,
    XA_MBR_EDIT_INVALID,
    XA_MBR_EDIT_GPT_READ_ONLY,
    XA_MBR_EDIT_HAS_PARTITIONS,
    XA_MBR_EDIT_NO_SLOT,
    XA_MBR_EDIT_NO_SPACE,
    XA_MBR_EDIT_UNALIGNED,
    XA_MBR_EDIT_IO_ERROR,
    XA_MBR_EDIT_VERIFY_ERROR
} xa_mbr_edit_result_t;

/* Build a preview sector. These functions never write to disk. */
xa_mbr_edit_result_t xa_mbr_plan_init(const xa_block_device_t *device,
                                      uint8_t sector_out[XA_BLOCK_SECTOR_SIZE]);
xa_mbr_edit_result_t xa_mbr_plan_create(const xa_block_device_t *device,
                                        uint8_t type, uint32_t size_mib,
                                        uint8_t sector_out[XA_BLOCK_SECTOR_SIZE],
                                        xa_partition_t *created_out);
xa_mbr_edit_result_t xa_mbr_plan_delete(const xa_block_device_t *device,
                                        size_t partition_index,
                                        uint8_t sector_out[XA_BLOCK_SECTOR_SIZE],
                                        xa_partition_t *deleted_out);
xa_mbr_edit_result_t xa_mbr_plan_set_type(const xa_block_device_t *device,
                                          size_t partition_index, uint8_t type,
                                          uint8_t sector_out[XA_BLOCK_SECTOR_SIZE],
                                          uint8_t *old_type_out);
/* Commit is deliberately separate so the caller can show a preview and confirm. */
xa_mbr_edit_result_t xa_mbr_commit(const xa_block_device_t *device,
                                   const uint8_t sector[XA_BLOCK_SECTOR_SIZE]);

#endif
