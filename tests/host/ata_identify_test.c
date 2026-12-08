#include "xa_ata_identify.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void base_identify(uint16_t words[256]) {
    memset(words, 0, 256u * sizeof(uint16_t));
    words[49] = (uint16_t)(1u << 9); /* LBA28 */
    words[60] = 0x2000u;
    words[61] = 0u;
    words[83] = 0x4000u; /* Word 83 validity marker only. */
}

static void test_flush_cache_command(void) {
    uint16_t words[256]; xa_ata_identify_info_t info;
    base_identify(words);
    words[83] = 0x5000u; /* Valid + FLUSH CACHE supported. */
    words[82] = (uint16_t)(1u << 5);
    words[85] = (uint16_t)(1u << 5);
    words[87] = 0x4000u;
    words[86] = (uint16_t)(1u << 12);
    assert(xa_ata_identify_parse(words, &info));
    assert(info.word83_valid && info.flush_cache_supported);
    assert(!info.flush_cache_ext_supported);
    assert(info.flush_command == XA_ATA_CMD_FLUSH_CACHE);
    assert(info.write_cache_supported && info.write_cache_enabled);
    assert(info.word87_valid && info.flush_cache_enabled_reported);
}

static void test_flush_cache_ext_fallback_and_lba48_cap(void) {
    uint16_t words[256]; xa_ata_identify_info_t info;
    base_identify(words);
    words[83] = 0x6400u; /* Valid + LBA48 + FLUSH CACHE EXT, no plain FLUSH CACHE. */
    words[100] = 0x0000u;
    words[101] = 0x0001u;
    words[102] = 0u;
    words[103] = 0u;
    words[87] = 0x4000u;
    words[86] = (uint16_t)(1u << 13);
    assert(xa_ata_identify_parse(words, &info));
    assert(info.lba48_supported && info.flush_cache_ext_supported);
    assert(!info.flush_cache_supported);
    assert(info.flush_command == XA_ATA_CMD_FLUSH_CACHE_EXT);
    assert(info.lba48_sector_count == 65536u);
    assert(info.usable_sector_count == 0x2000u); /* Current PIO path remains LBA28-capable only. */
    assert(info.flush_cache_ext_enabled_reported);
}

static void test_no_flush_support_is_readonly_capability(void) {
    uint16_t words[256]; xa_ata_identify_info_t info;
    base_identify(words);
    words[83] = 0x4400u; /* Valid + LBA48 but no FLUSH CACHE command bits. */
    words[100] = 0x2000u;
    assert(xa_ata_identify_parse(words, &info));
    assert(info.lba48_supported);
    assert(!info.flush_cache_supported && !info.flush_cache_ext_supported);
    assert(info.flush_command == 0u);
}

static void test_invalid_word83_does_not_enable_writes(void) {
    uint16_t words[256]; xa_ata_identify_info_t info;
    base_identify(words);
    words[83] = 0xD000u; /* Bit 15 set: validity marker is invalid. */
    assert(xa_ata_identify_parse(words, &info));
    assert(!info.word83_valid && !info.lba48_supported);
    assert(!info.flush_cache_supported && info.flush_command == 0u);
}

static void test_lba28_capacity_is_capped_and_absent_checksum_is_allowed(void) {
    uint16_t words[256]; xa_ata_identify_info_t info;
    base_identify(words);
    words[60] = 0xFFFFu;
    words[61] = 0xFFFFu;
    assert(xa_ata_identify_parse(words, &info));
    assert(info.lba28_sector_count == 0xFFFFFFFFULL);
    assert(info.usable_sector_count == XA_ATA_LBA28_LIMIT);
    assert(!info.identify_checksum_present && info.identify_checksum_valid);
}

static void test_identify_checksum_if_advertised(void) {
    uint16_t words[256]; xa_ata_identify_info_t info;
    base_identify(words);
    words[255] = 0x00A5u;
    uint8_t sum = 0u;
    const uint8_t *bytes = (const uint8_t *)words;
    for (size_t i = 0; i < 510u; ++i) sum = (uint8_t)(sum + bytes[i]);
    words[255] = (uint16_t)(0x00A5u | ((uint16_t)(uint8_t)(0u - (uint8_t)(sum + 0xA5u)) << 8));
    assert(xa_ata_identify_parse(words, &info));
    assert(info.identify_checksum_present && info.identify_checksum_valid);
    words[20] ^= 0x0100u;
    assert(!xa_ata_identify_parse(words, &info));
}

int main(void) {
    test_flush_cache_command();
    test_flush_cache_ext_fallback_and_lba48_cap();
    test_no_flush_support_is_readonly_capability();
    test_invalid_word83_does_not_enable_writes();
    test_lba28_capacity_is_capped_and_absent_checksum_is_allowed();
    test_identify_checksum_if_advertised();
    puts("ata_identify_test: PASS");
    return 0;
}
