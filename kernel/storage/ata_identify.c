#include "xa_ata_identify.h"
#include <stddef.h>

static bool identify_checksum_ok(const uint16_t words[256]) {
    const uint8_t *bytes = (const uint8_t *)words;
    uint8_t sum = 0u;
    for (size_t i = 0; i < 512u; ++i) sum = (uint8_t)(sum + bytes[i]);
    return sum == 0u;
}

bool xa_ata_identify_parse(const uint16_t words[256], xa_ata_identify_info_t *out) {
    if (words == NULL || out == NULL) return false;
    xa_ata_identify_info_t parsed;
    const uint16_t word83 = words[83];
    const uint16_t word86 = words[86];
    const uint16_t word87 = words[87];
    parsed.word83 = word83;
    parsed.word86 = word86;
    parsed.word87 = word87;
    parsed.word83_valid = (word83 & 0xC000u) == 0x4000u;
    parsed.lba28_supported = (words[49] & (1u << 9)) != 0u;
    parsed.lba48_supported = parsed.word83_valid && (word83 & (1u << 10)) != 0u;
    parsed.flush_cache_supported = parsed.word83_valid && (word83 & (1u << 12)) != 0u;
    parsed.flush_cache_ext_supported = parsed.lba48_supported &&
                                       (word83 & (1u << 13)) != 0u;
    parsed.word87_valid = (word87 & 0xC000u) == 0x4000u;
    parsed.flush_cache_enabled_reported = parsed.word87_valid && (word86 & (1u << 12)) != 0u;
    parsed.flush_cache_ext_enabled_reported = parsed.word87_valid && (word86 & (1u << 13)) != 0u;
    parsed.write_cache_supported = (words[82] & (1u << 5)) != 0u;
    parsed.write_cache_enabled = parsed.word87_valid && (words[85] & (1u << 5)) != 0u;
    parsed.lba28_sector_count = (uint64_t)words[60] | ((uint64_t)words[61] << 16);
    parsed.lba48_sector_count = 0u;
    if (parsed.lba48_supported) {
        parsed.lba48_sector_count = (uint64_t)words[100] |
            ((uint64_t)words[101] << 16) | ((uint64_t)words[102] << 32) |
            ((uint64_t)words[103] << 48);
        if (parsed.lba48_sector_count == UINT64_MAX) parsed.lba48_sector_count = 0u;
    }
    parsed.usable_sector_count = parsed.lba28_sector_count;
    if (parsed.usable_sector_count > XA_ATA_LBA28_LIMIT)
        parsed.usable_sector_count = XA_ATA_LBA28_LIMIT;
    parsed.flush_command = 0u;
    if (parsed.flush_cache_supported) parsed.flush_command = XA_ATA_CMD_FLUSH_CACHE;
    else if (parsed.flush_cache_ext_supported) parsed.flush_command = XA_ATA_CMD_FLUSH_CACHE_EXT;

    parsed.identify_checksum_present = ((words[255] & 0x00FFu) == 0x00A5u);
    parsed.identify_checksum_valid = !parsed.identify_checksum_present || identify_checksum_ok(words);
    if (!parsed.identify_checksum_valid) return false;
    if (!parsed.lba28_supported || parsed.lba28_sector_count == 0u ||
        parsed.usable_sector_count == 0u) return false;
    *out = parsed;
    return true;
}
