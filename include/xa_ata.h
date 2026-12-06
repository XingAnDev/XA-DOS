#ifndef XA_ATA_H
#define XA_ATA_H

#include "xa_block.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_ATA_MAX_DEVICES 4u

typedef struct {
    bool present;
    bool lba28;
    bool write_armed;
    bool flush_cache_supported;
    uint64_t sector_count;
    uint64_t last_lba;
    uint32_t read_errors;
    uint32_t write_errors;
    uint32_t timeout_errors;
    uint32_t reset_attempts;
    uint32_t reset_successes;
    uint16_t io_base;
    uint8_t channel;
    uint8_t unit;
    uint8_t last_status;
    uint8_t last_error;
    char model[41];
    char serial[21];
} xa_ata_info_t;

size_t xa_ata_probe(void);
bool xa_ata_get_info(size_t index, xa_ata_info_t *out);
const xa_block_device_t *xa_ata_get_block(size_t index);
bool xa_ata_arm_write(size_t index, bool enable);
bool xa_ata_flush(size_t index);
/* Uses ATA READ VERIFY SECTORS; it does not transfer or modify sector data. */
bool xa_ata_verify(size_t index, uint64_t *failed_lba_out);

#endif
