#include "xa.h"
#include "limine_min.h"
#include "xa_firmware.h"
#include <stddef.h>

#define SMBIOS_TABLE_LIMIT (1024u * 1024u)
#define SMBIOS_STRUCT_LIMIT 512u
#define SMBIOS_STRING_LIMIT 4096u
#define ACPI_TABLE_LIMIT (1024u * 1024u)
#define ACPI_ENTRY_LIMIT 256u

static xa_smbios_info_t g_smbios;
static xa_acpi_info_t g_acpi;

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8);
}
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}
static uint8_t checksum8(const uint8_t *p, size_t n) {
    uint8_t sum = 0u;
    for (size_t i = 0; i < n; ++i) sum = (uint8_t)(sum + p[i]);
    return sum;
}
static bool add_u64(uint64_t a, uint64_t b, uint64_t *out) {
    if (out == NULL || a > UINT64_MAX - b) return false;
    *out = a + b;
    return true;
}
static void clear_bytes(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; i < n; ++i) b[i] = 0u;
}
static void copy_sanitized(char *out, size_t cap, const char *in, size_t len) {
    if (out == NULL || cap == 0u) return;
    size_t n = 0u;
    while (n + 1u < cap && n < len && in[n] != '\0') {
        unsigned char c = (unsigned char)in[n];
        out[n] = (c >= 32u && c <= 126u) ? (char)c : '?';
        ++n;
    }
    out[n] = '\0';
}
static bool read_checked(xa_fw_read_fn reader, void *ctx, uint64_t base,
                          uint64_t offset, void *dst, size_t len) {
    uint64_t address;
    if (reader == NULL || !add_u64(base, offset, &address)) return false;
    return reader(ctx, address, dst, len);
}

static bool smbios_string_at(const uint8_t *strings, size_t length,
                             uint8_t index, char *out, size_t out_cap) {
    if (out == NULL || out_cap == 0u) return false;
    out[0] = '\0';
    if (index == 0u) return true;
    size_t pos = 0u;
    uint8_t current = 1u;
    while (pos < length) {
        size_t start = pos;
        while (pos < length && strings[pos] != 0u) ++pos;
        if (pos >= length) return false;
        if (current == index) {
            copy_sanitized(out, out_cap, (const char *)&strings[start], pos - start);
            return true;
        }
        ++current;
        ++pos;
        if (pos < length && strings[pos] == 0u) break;
    }
    return false;
}

bool xa_smbios_parse(uint64_t entry_address, xa_fw_read_fn reader,
                     void *context, xa_smbios_info_t *out) {
    if (entry_address == 0u || reader == NULL || out == NULL) return false;
    clear_bytes(out, sizeof(*out));

    uint8_t entry[32];
    clear_bytes(entry, sizeof(entry));
    if (!reader(context, entry_address, entry, 8u)) return false;

    uint64_t table_address = 0u;
    uint32_t table_length = 0u;
    if (entry[0] == '_' && entry[1] == 'S' && entry[2] == 'M' && entry[3] == '3' && entry[4] == '_') {
        uint8_t ep_len = entry[6];
        if (ep_len < 24u || ep_len > sizeof(entry) || !reader(context, entry_address, entry, ep_len) || checksum8(entry, ep_len) != 0u) return false;
        out->major = entry[7];
        out->minor = entry[8];
        table_length = rd32(&entry[12]);
        table_address = rd64(&entry[16]);
    } else if (entry[0] == '_' && entry[1] == 'S' && entry[2] == 'M' && entry[3] == '_') {
        uint8_t ep_len = entry[5];
        if (ep_len < 31u || ep_len > sizeof(entry) || !reader(context, entry_address, entry, ep_len) || checksum8(entry, ep_len) != 0u ||
            entry[16] != '_' || entry[17] != 'D' || entry[18] != 'M' ||
            entry[19] != 'I' || entry[20] != '_' || checksum8(&entry[16], 15u) != 0u) return false;
        out->major = entry[6];
        out->minor = entry[7];
        table_length = rd16(&entry[22]);
        table_address = rd32(&entry[24]);
    } else {
        return false;
    }
    if (table_address == 0u || table_length < 4u || table_length > SMBIOS_TABLE_LIMIT) return false;

    uint64_t offset = 0u;
    uint32_t structures = 0u;
    bool end_marker_seen = false;
    while (offset + 4u <= table_length && structures < SMBIOS_STRUCT_LIMIT) {
        uint8_t header[4];
        if (!read_checked(reader, context, table_address, offset, header, sizeof(header))) return false;
        uint8_t type = header[0];
        uint8_t formatted_len = header[1];
        if (formatted_len < 4u || offset + formatted_len > table_length) return false;

        uint8_t formatted[255];
        if (!read_checked(reader, context, table_address, offset, formatted, formatted_len)) return false;
        uint64_t string_offset = offset + formatted_len;
        uint8_t strings[SMBIOS_STRING_LIMIT];
        size_t strings_len = 0u;
        bool terminated = false;
        uint8_t previous = 0u;
        while (string_offset + strings_len < table_length && strings_len < sizeof(strings)) {
            uint8_t ch;
            if (!read_checked(reader, context, table_address,
                              string_offset + strings_len, &ch, 1u)) return false;
            strings[strings_len++] = ch;
            if (strings_len >= 2u && previous == 0u && ch == 0u) { terminated = true; break; }
            previous = ch;
        }
        if (!terminated) return false;
        size_t payload_len = strings_len >= 2u ? strings_len - 1u : 0u;

        uint8_t string_index = 0u;
        if (type == 0u && formatted_len >= 9u) {
            string_index = formatted[4]; (void)smbios_string_at(strings, payload_len, string_index, out->bios_vendor, sizeof(out->bios_vendor));
            (void)smbios_string_at(strings, payload_len, formatted[5], out->bios_version, sizeof(out->bios_version));
            (void)smbios_string_at(strings, payload_len, formatted[8], out->bios_date, sizeof(out->bios_date));
        } else if (type == 1u && formatted_len >= 8u) {
            (void)smbios_string_at(strings, payload_len, formatted[4], out->vendor, sizeof(out->vendor));
            (void)smbios_string_at(strings, payload_len, formatted[5], out->product, sizeof(out->product));
        } else if (type == 2u && formatted_len >= 8u) {
            (void)smbios_string_at(strings, payload_len, formatted[4], out->board_vendor, sizeof(out->board_vendor));
            (void)smbios_string_at(strings, payload_len, formatted[5], out->board_product, sizeof(out->board_product));
        } else if (type == 4u && formatted_len >= 18u) {
            (void)smbios_string_at(strings, payload_len, formatted[16], out->processor_version, sizeof(out->processor_version));
        } else if (type == 17u && formatted_len >= 0x0Eu) {
            ++out->memory_devices;
            uint16_t size = rd16(&formatted[0x0C]);
            if (size != 0u && size != 0xFFFFu) ++out->populated_memory_devices;
        }

        offset += formatted_len + strings_len;
        ++structures;
        if (type == 127u) { end_marker_seen = true; break; }
    }
    out->valid = structures != 0u && end_marker_seen;
    return out->valid;
}

static bool acpi_read_header(uint64_t address, xa_fw_read_fn reader, void *ctx,
                             uint8_t header[36], uint32_t *length_out) {
    if (!reader(ctx, address, header, 36u)) return false;
    uint32_t length = rd32(&header[4]);
    if (length < 36u || length > ACPI_TABLE_LIMIT) return false;
    *length_out = length;
    return true;
}

static bool acpi_table_checksum(uint64_t address, uint32_t length,
                                xa_fw_read_fn reader, void *ctx) {
    uint8_t buffer[128];
    uint32_t offset = 0u;
    uint8_t sum = 0u;
    while (offset < length) {
        uint32_t n = length - offset;
        if (n > sizeof(buffer)) n = sizeof(buffer);
        if (!read_checked(reader, ctx, address, offset, buffer, n)) return false;
        sum = (uint8_t)(sum + checksum8(buffer, n));
        offset += n;
    }
    return sum == 0u;
}

static bool acpi_rsdp_checksum(uint64_t address, uint32_t length,
                               xa_fw_read_fn reader, void *ctx) {
    uint8_t buffer[128];
    uint32_t offset = 0u;
    uint8_t sum = 0u;
    while (offset < length) {
        uint32_t n = length - offset;
        if (n > sizeof(buffer)) n = sizeof(buffer);
        if (!read_checked(reader, ctx, address, offset, buffer, n)) return false;
        sum = (uint8_t)(sum + checksum8(buffer, n));
        offset += n;
    }
    return sum == 0u;
}

bool xa_acpi_parse(uint64_t rsdp_address, xa_fw_read_fn reader,
                   void *context, xa_acpi_info_t *out) {
    if (rsdp_address == 0u || reader == NULL || out == NULL) return false;
    clear_bytes(out, sizeof(*out));
    uint8_t rsdp[36];
    if (!reader(context, rsdp_address, rsdp, 20u)) return false;
    static const char signature[8] = {'R','S','D',' ','P','T','R',' '};
    for (size_t i = 0; i < 8u; ++i) if (rsdp[i] != (uint8_t)signature[i]) return false;
    if (checksum8(rsdp, 20u) != 0u) return false;
    out->revision = rsdp[15];

    uint64_t root_address = 0u;
    uint32_t entry_size = 4u;
    if (out->revision >= 2u) {
        if (!reader(context, rsdp_address, rsdp, sizeof(rsdp))) return false;
        uint32_t rsdp_len = rd32(&rsdp[20]);
        if (rsdp_len < 36u || rsdp_len > 4096u ||
            !acpi_rsdp_checksum(rsdp_address, rsdp_len, reader, context)) return false;
        root_address = rd64(&rsdp[24]);
        entry_size = 8u;
        out->xsdt = root_address != 0u;
    }
    if (root_address == 0u) {
        root_address = rd32(&rsdp[16]);
        entry_size = 4u;
        out->xsdt = false;
    }
    if (root_address == 0u) return false;

    uint8_t header[36];
    uint32_t root_length = 0u;
    if (!acpi_read_header(root_address, reader, context, header, &root_length) ||
        !acpi_table_checksum(root_address, root_length, reader, context)) return false;
    bool root_is_xsdt = header[0] == 'X' && header[1] == 'S' && header[2] == 'D' && header[3] == 'T';
    bool root_is_rsdt = header[0] == 'R' && header[1] == 'S' && header[2] == 'D' && header[3] == 'T';
    if ((entry_size == 8u && !root_is_xsdt) || (entry_size == 4u && !root_is_rsdt)) return false;
    uint32_t payload_len = root_length - 36u;
    if (payload_len % entry_size != 0u) return false;
    uint32_t entry_count = payload_len / entry_size;
    if (entry_count > ACPI_ENTRY_LIMIT) return false;

    for (uint32_t i = 0; i < entry_count; ++i) {
        uint8_t raw[8];
        uint64_t offset = 36u + (uint64_t)i * entry_size;
        if (!read_checked(reader, context, root_address, offset, raw, entry_size)) return false;
        uint64_t address = entry_size == 8u ? rd64(raw) : rd32(raw);
        if (address == 0u) continue;
        uint8_t child_header[36];
        uint32_t child_length = 0u;
        if (!acpi_read_header(address, reader, context, child_header, &child_length) ||
            !acpi_table_checksum(address, child_length, reader, context)) continue;
        ++out->table_count;
        const uint8_t *sig = child_header;
        if (sig[0]=='A' && sig[1]=='P' && sig[2]=='I' && sig[3]=='C') ++out->apic_count;
        else if (sig[0]=='F' && sig[1]=='A' && sig[2]=='C' && sig[3]=='P') ++out->fadt_count;
        else if (sig[0]=='H' && sig[1]=='P' && sig[2]=='E' && sig[3]=='T') ++out->hpet_count;
        else if (sig[0]=='M' && sig[1]=='C' && sig[2]=='F' && sig[3]=='G') ++out->mcfg_count;
        else if (sig[0]=='D' && sig[1]=='S' && sig[2]=='D' && sig[3]=='T') ++out->dsdt_count;
        else if (sig[0]=='S' && sig[1]=='S' && sig[2]=='D' && sig[3]=='T') ++out->ssdt_count;
    }
    out->valid = true;
    return true;
}

typedef struct {
    uint64_t hhdm_offset;
    const struct limine_memmap_response *memmap;
} direct_reader_context_t;

static bool mapped_firmware_range(const struct limine_memmap_response *memmap,
                                  uint64_t address, size_t length) {
    if (memmap == NULL || memmap->entries == NULL || memmap->entry_count > 4096u ||
        length == 0u || (uint64_t)length > UINT64_MAX - address) return false;
    uint64_t end = address + (uint64_t)length;
    for (uint64_t i = 0u; i < memmap->entry_count; ++i) {
        const struct limine_memmap_entry *entry = memmap->entries[i];
        if (entry == NULL || entry->length == 0u || entry->base > UINT64_MAX - entry->length) continue;
        if (address < entry->base || end > entry->base + entry->length) continue;
        if (entry->type == LIMINE_MEMMAP_RESERVED_MAPPED ||
            entry->type == LIMINE_MEMMAP_ACPI_RECLAIMABLE ||
            entry->type == LIMINE_MEMMAP_ACPI_NVS) return true;
    }
    return false;
}

static bool direct_read(void *context, uint64_t address, void *destination, size_t length) {
    const direct_reader_context_t *reader = (const direct_reader_context_t *)context;
    if (reader == NULL || address == 0u || destination == NULL || length == 0u ||
        !mapped_firmware_range(reader->memmap, address, length) ||
        address > UINT64_MAX - reader->hhdm_offset) return false;
    uint64_t virtual_address = address + reader->hhdm_offset;
    if (virtual_address > UINT64_MAX - (uint64_t)length) return false;
    const volatile uint8_t *src = (const volatile uint8_t *)(uintptr_t)virtual_address;
    uint8_t *dst = (uint8_t *)destination;
    for (size_t i = 0u; i < length; ++i) dst[i] = src[i];
    return true;
}

static uint64_t limine_hhdm_to_physical(uint64_t address, uint64_t hhdm_offset) {
    if (address == 0u || address < hhdm_offset) return 0u;
    return address - hhdm_offset;
}

void xa_firmware_init(uint64_t smbios32_entry, uint64_t smbios64_entry,
                      uint64_t rsdp_address, uint64_t hhdm_offset,
                      const struct limine_memmap_response *memmap) {
    clear_bytes(&g_smbios, sizeof(g_smbios));
    clear_bytes(&g_acpi, sizeof(g_acpi));
    direct_reader_context_t context = {hhdm_offset, memmap};
    uint64_t smbios32_phys = limine_hhdm_to_physical(smbios32_entry, hhdm_offset);
    uint64_t smbios64_phys = limine_hhdm_to_physical(smbios64_entry, hhdm_offset);
    uint64_t rsdp_phys = limine_hhdm_to_physical(rsdp_address, hhdm_offset);
    if (smbios64_phys != 0u)
        (void)xa_smbios_parse(smbios64_phys, direct_read, &context, &g_smbios);
    if (!g_smbios.valid && smbios32_phys != 0u)
        (void)xa_smbios_parse(smbios32_phys, direct_read, &context, &g_smbios);
    if (rsdp_phys != 0u)
        (void)xa_acpi_parse(rsdp_phys, direct_read, &context, &g_acpi);
}

void xa_firmware_get_smbios(xa_smbios_info_t *out) {
    if (out == NULL) return;
    uint8_t *dst = (uint8_t *)out; const uint8_t *src = (const uint8_t *)&g_smbios;
    for (size_t i = 0; i < sizeof(*out); ++i) dst[i] = src[i];
}
void xa_firmware_get_acpi(xa_acpi_info_t *out) {
    if (out == NULL) return;
    uint8_t *dst = (uint8_t *)out; const uint8_t *src = (const uint8_t *)&g_acpi;
    for (size_t i = 0; i < sizeof(*out); ++i) dst[i] = src[i];
}
void xa_firmware_show(void) {
    terminal_write("FIRMWARE TABLES\n----------------\n");
    terminal_write("SMBIOS: "); terminal_write(g_smbios.valid ? "VALID\n" : "UNAVAILABLE / INVALID\n");
    if (g_smbios.valid) {
        terminal_write("SYSTEM: "); terminal_write(g_smbios.vendor); terminal_write(" "); terminal_write(g_smbios.product); terminal_newline();
        terminal_write("BOARD: "); terminal_write(g_smbios.board_vendor); terminal_write(" "); terminal_write(g_smbios.board_product); terminal_newline();
        terminal_write("BIOS: "); terminal_write(g_smbios.bios_vendor); terminal_write(" "); terminal_write(g_smbios.bios_version); terminal_write(" "); terminal_write(g_smbios.bios_date); terminal_newline();
        terminal_write("MEMORY DEVICES: "); terminal_write_u64(g_smbios.populated_memory_devices); terminal_write(" / "); terminal_write_u64(g_smbios.memory_devices); terminal_newline();
    }
    terminal_write("ACPI: "); terminal_write(g_acpi.valid ? "VALID\n" : "UNAVAILABLE / INVALID\n");
    if (g_acpi.valid) {
        terminal_write("REVISION: "); terminal_write_u64(g_acpi.revision);
        terminal_write(g_acpi.xsdt ? " (XSDT)\n" : " (RSDT)\n");
        terminal_write("TABLES: "); terminal_write_u64(g_acpi.table_count);
        terminal_write(" APIC:"); terminal_write_u64(g_acpi.apic_count);
        terminal_write(" FADT:"); terminal_write_u64(g_acpi.fadt_count);
        terminal_write(" HPET:"); terminal_write_u64(g_acpi.hpet_count);
        terminal_write(" MCFG:"); terminal_write_u64(g_acpi.mcfg_count); terminal_newline();
    }
}
