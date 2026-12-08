#ifndef XA_ATA_IDENTIFY_H
#define XA_ATA_IDENTIFY_H

#include <stdbool.h>
#include <stdint.h>

#define XA_ATA_CMD_FLUSH_CACHE 0xE7u
#define XA_ATA_CMD_FLUSH_CACHE_EXT 0xEAu
#define XA_ATA_LBA28_LIMIT 0x10000000ULL

typedef struct {
    bool lba28_supported;
    bool lba48_supported;
    bool word83_valid;
    bool flush_cache_supported;
    bool flush_cache_ext_supported;
    bool write_cache_supported;
    bool write_cache_enabled;
    bool word87_valid;
    bool flush_cache_enabled_reported;
    bool flush_cache_ext_enabled_reported;
    bool identify_checksum_present;
    bool identify_checksum_valid;
    uint16_t word83;
    uint16_t word86;
    uint16_t word87;
    uint8_t flush_command;
    uint64_t lba28_sector_count;
    uint64_t lba48_sector_count;
    uint64_t usable_sector_count;
} xa_ata_identify_info_t;

/* Pure parser for the 256-word ATA IDENTIFY DEVICE payload. */
bool xa_ata_identify_parse(const uint16_t words[256], xa_ata_identify_info_t *out);

#endif
