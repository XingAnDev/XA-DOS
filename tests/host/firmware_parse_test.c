#include "limine_min.h"
#include "xa_firmware.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define TEST_BASE 0x100000u
#define TEST_MEMORY_SIZE 0x10000u
static uint8_t memory_image[TEST_MEMORY_SIZE];

void terminal_write(const char *text) { (void)text; }
void terminal_write_u64(uint64_t value) { (void)value; }
void terminal_newline(void) {}

static bool fake_read(void *context, uint64_t address, void *destination, size_t length) {
    (void)context;
    if (destination == NULL || address < TEST_BASE) return false;
    uint64_t offset = address - TEST_BASE;
    if (offset > TEST_MEMORY_SIZE || length > TEST_MEMORY_SIZE - (size_t)offset) return false;
    memcpy(destination, memory_image + (size_t)offset, length);
    return true;
}

static uint8_t sum8(const uint8_t *p, size_t n) {
    uint8_t sum = 0u;
    for (size_t i = 0; i < n; ++i) sum = (uint8_t)(sum + p[i]);
    return sum;
}
static void finish_checksum(uint8_t *p, size_t n, size_t checksum_offset) {
    p[checksum_offset] = 0u;
    p[checksum_offset] = (uint8_t)(0u - sum8(p, n));
}
static void put_le32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value; p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16); p[3] = (uint8_t)(value >> 24);
}
static void put_le64(uint8_t *p, uint64_t value) {
    put_le32(p, (uint32_t)value); put_le32(p + 4u, (uint32_t)(value >> 32));
}

static void build_smbios3(void) {
    const uint64_t entry_address = TEST_BASE + 0x100u;
    const uint64_t table_address = TEST_BASE + 0x1000u;
    uint8_t *entry = memory_image + 0x100u;
    memcpy(entry, "_SM3_", 5u);
    entry[6] = 24u; entry[7] = 3u; entry[8] = 5u;
    put_le32(entry + 12u, 37u);
    put_le64(entry + 16u, table_address);
    finish_checksum(entry, 24u, 5u);

    uint8_t *table = memory_image + 0x1000u;
    table[0] = 1u; table[1] = 8u; table[4] = 1u; table[5] = 2u;
    memcpy(table + 8u, "Acme Systems\0Model-X1\0\0", 23u);
    size_t end = 8u + 23u;
    table[end] = 127u; table[end + 1u] = 4u;
    table[end + 4u] = 0u; table[end + 5u] = 0u;
    (void)entry_address;
}

static void build_acpi(void) {
    const uint64_t rsdp_address = TEST_BASE + 0x200u;
    const uint64_t xsdt_address = TEST_BASE + 0x300u;
    const uint64_t apic_address = TEST_BASE + 0x400u;
    uint8_t *rsdp = memory_image + 0x200u;
    memcpy(rsdp, "RSD PTR ", 8u);
    memcpy(rsdp + 9u, "XADOS ", 6u);
    rsdp[15] = 2u;
    put_le32(rsdp + 20u, 40u);
    put_le64(rsdp + 24u, xsdt_address);
    rsdp[39] = 0x5Au; /* Make the extended checksum cover bytes past byte 35. */
    finish_checksum(rsdp, 20u, 8u);
    finish_checksum(rsdp, 40u, 32u);

    uint8_t *xsdt = memory_image + 0x300u;
    memcpy(xsdt, "XSDT", 4u); put_le32(xsdt + 4u, 44u); xsdt[8] = 1u;
    put_le64(xsdt + 36u, apic_address);
    finish_checksum(xsdt, 44u, 9u);

    uint8_t *apic = memory_image + 0x400u;
    memcpy(apic, "APIC", 4u); put_le32(apic + 4u, 36u); apic[8] = 1u;
    finish_checksum(apic, 36u, 9u);
    (void)rsdp_address;
}

static void test_smbios_valid_and_corrupt(void) {
    memset(memory_image, 0, sizeof(memory_image));
    build_smbios3();
    xa_smbios_info_t info;
    assert(xa_smbios_parse(TEST_BASE + 0x100u, fake_read, NULL, &info));
    assert(info.valid && info.major == 3u && info.minor == 5u);
    assert(strcmp(info.vendor, "Acme Systems") == 0);
    assert(strcmp(info.product, "Model-X1") == 0);

    memory_image[0x100u + 5u] ^= 1u;
    assert(!xa_smbios_parse(TEST_BASE + 0x100u, fake_read, NULL, &info));
}

static void test_acpi_full_rsdp_checksum(void) {
    memset(memory_image, 0, sizeof(memory_image));
    build_acpi();
    xa_acpi_info_t info;
    assert(xa_acpi_parse(TEST_BASE + 0x200u, fake_read, NULL, &info));
    assert(info.valid && info.revision == 2u && info.xsdt);
    assert(info.table_count == 1u && info.apic_count == 1u);

    memory_image[0x200u + 39u] ^= 1u;
    assert(!xa_acpi_parse(TEST_BASE + 0x200u, fake_read, NULL, &info));
}

static void test_limine_direct_reader_map_guard(void) {
    memset(memory_image, 0, sizeof(memory_image));
    build_smbios3();
    build_acpi();
    uint64_t base = (uint64_t)(uintptr_t)memory_image;
    uint8_t *entry = memory_image + 0x100u;
    put_le64(entry + 16u, base + 0x1000u);
    finish_checksum(entry, 24u, 5u);
    uint8_t *rsdp = memory_image + 0x200u;
    put_le64(rsdp + 24u, base + 0x300u);
    finish_checksum(rsdp, 20u, 8u);
    finish_checksum(rsdp, 40u, 32u);
    uint8_t *xsdt = memory_image + 0x300u;
    put_le64(xsdt + 36u, base + 0x400u);
    finish_checksum(xsdt, 44u, 9u);

    struct limine_memmap_entry mapped = {base, sizeof(memory_image), LIMINE_MEMMAP_RESERVED_MAPPED};
    struct limine_memmap_entry *entries[] = {&mapped};
    struct limine_memmap_response map = {0u, 1u, entries};
    xa_firmware_init(base + 0x100u, 0u, base + 0x200u, 0u, &map);
    xa_smbios_info_t smbios; xa_acpi_info_t acpi;
    xa_firmware_get_smbios(&smbios); xa_firmware_get_acpi(&acpi);
    assert(smbios.valid && strcmp(smbios.product, "Model-X1") == 0);
    assert(acpi.valid && acpi.apic_count == 1u);

    mapped.type = LIMINE_MEMMAP_USABLE;
    xa_firmware_init(base + 0x100u, 0u, base + 0x200u, 0u, &map);
    xa_firmware_get_smbios(&smbios); xa_firmware_get_acpi(&acpi);
    assert(!smbios.valid && !acpi.valid);
}

int main(void) {
    test_smbios_valid_and_corrupt();
    test_acpi_full_rsdp_checksum();
    test_limine_direct_reader_map_guard();
    puts("SMBIOS/ACPI parsing, HHDM translation and mapped-region tests: PASS");
    return 0;
}
