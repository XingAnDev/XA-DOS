#include "xa_partition_edit.h"

#define MBR_ENTRY_OFFSET 446u
#define MBR_ENTRY_SIZE 16u
#define MBR_ALIGN_SECTORS 2048u

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static void put32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
static void copy_bytes(uint8_t *d, const uint8_t *s, size_t n) {
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
}
static bool zero_bytes(const uint8_t *p, size_t n) {
    uint8_t v = 0u; for (size_t i = 0; i < n; ++i) v |= p[i]; return v == 0u;
}
static bool forbidden_type(uint8_t type) {
    return type == 0u || type == 0x05u || type == 0x0fu ||
           type == 0x85u || type == 0xeeu;
}
static bool read_mbr(const xa_block_device_t *dev, uint8_t sector[512]) {
    return dev != NULL && dev->sector_size == 512u && dev->sector_count >= 2u &&
           xa_block_read(dev, 0u, 1u, sector);
}
static bool signature_valid(const uint8_t s[512]) { return s[510] == 0x55u && s[511] == 0xaau; }
static bool is_gpt_protective(const uint8_t s[512]) {
    for (size_t i = 0; i < 4u; ++i) if (s[MBR_ENTRY_OFFSET + i * 16u + 4u] == 0xeeu) return true;
    return false;
}
static bool align_up(uint64_t value, uint64_t alignment, uint64_t *out) {
    uint64_t rem = value % alignment;
    uint64_t add = rem == 0u ? 0u : alignment - rem;
    if (value > UINT64_MAX - add) return false;
    *out = value + add; return true;
}
static xa_mbr_edit_result_t scan_mbr_entries(const xa_block_device_t *dev,
                                              const uint8_t s[512],
                                              xa_partition_t parts[4], size_t *count_out) {
    if (!signature_valid(s)) return XA_MBR_EDIT_INVALID;
    if (is_gpt_protective(s)) return XA_MBR_EDIT_GPT_READ_ONLY;
    size_t count = 0u;
    for (size_t i = 0; i < 4u; ++i) {
        const uint8_t *e = s + MBR_ENTRY_OFFSET + i * MBR_ENTRY_SIZE;
        uint8_t boot = e[0], type = e[4];
        uint64_t start = get32(e + 8), sectors = get32(e + 12);
        if (type == 0u && sectors == 0u && start == 0u) continue;
        if (type == 0u || sectors == 0u || start == 0u ||
            (boot != 0u && boot != 0x80u) || start >= dev->sector_count ||
            sectors > dev->sector_count - start ||
            type == 0x05u || type == 0x0fu || type == 0x85u) return XA_MBR_EDIT_INVALID;
        uint64_t end = start + sectors;
        for (size_t j = 0; j < count; ++j) {
            uint64_t other_start = parts[j].first_lba;
            uint64_t other_end = other_start + parts[j].sector_count;
            if (!(end <= other_start || other_end <= start)) return XA_MBR_EDIT_INVALID;
        }
        parts[count].mbr_type = type;
        parts[count].first_lba = start;
        parts[count].sector_count = sectors;
        parts[count].bootable = boot == 0x80u;
        ++count;
    }
    *count_out = count;
    return XA_MBR_EDIT_OK;
}

xa_mbr_edit_result_t xa_mbr_plan_init(const xa_block_device_t *dev, uint8_t out[512]) {
    uint8_t old[512];
    if (out == NULL || !read_mbr(dev, old)) return XA_MBR_EDIT_INVALID;
    if (is_gpt_protective(old)) return XA_MBR_EDIT_GPT_READ_ONLY;
    /* Do not overwrite an existing partition map. An empty MBR may be reinitialized. */
    if (signature_valid(old)) {
        for (size_t i = 0; i < 4u; ++i) {
            const uint8_t *e = old + MBR_ENTRY_OFFSET + i * MBR_ENTRY_SIZE;
            if (e[4] != 0u || get32(e + 8u) != 0u || get32(e + 12u) != 0u)
                return XA_MBR_EDIT_HAS_PARTITIONS;
        }
    } else if (!zero_bytes(old, sizeof(old))) {
        /* Preserve a non-empty/unknown boot sector; require a genuinely blank disk. */
        return XA_MBR_EDIT_INVALID;
    }
    copy_bytes(out, old, sizeof(old));
    for (size_t i = MBR_ENTRY_OFFSET; i < 510u; ++i) out[i] = 0u;
    out[510] = 0x55u; out[511] = 0xaau;
    return XA_MBR_EDIT_OK;
}

xa_mbr_edit_result_t xa_mbr_plan_create(const xa_block_device_t *dev, uint8_t type,
                                        uint32_t size_mib, uint8_t out[512],
                                        xa_partition_t *created) {
    uint8_t s[512]; xa_partition_t parts[4]; size_t count = 0u;
    if (out == NULL || size_mib == 0u || forbidden_type(type) || !read_mbr(dev, s))
        return XA_MBR_EDIT_INVALID;
    xa_mbr_edit_result_t r = scan_mbr_entries(dev, s, parts, &count);
    if (r != XA_MBR_EDIT_OK) return r;
    if (count >= 4u) return XA_MBR_EDIT_NO_SLOT;
    if (dev->sector_count > 0x10000000ULL) return XA_MBR_EDIT_INVALID; /* Current ATA LBA28 limit. */
    uint64_t wanted = (uint64_t)size_mib * 2048u;
    if (wanted / 2048u != size_mib || wanted > 0xffffffffULL) return XA_MBR_EDIT_INVALID;

    uint64_t candidate = MBR_ALIGN_SECTORS;
    for (size_t step = 0; step <= count; ++step) {
        uint64_t nearest_start = UINT64_MAX, nearest_end = 0u;
        bool candidate_occupied = false;
        for (size_t i = 0; i < count; ++i) {
            uint64_t start = parts[i].first_lba;
            uint64_t end = start + parts[i].sector_count;
            if (start <= candidate && candidate < end) {
                candidate_occupied = true;
                nearest_end = end;
                break;
            }
            if (start > candidate && start < nearest_start) {
                nearest_start = start;
                nearest_end = end;
            }
        }
        if (!candidate_occupied && (nearest_start == UINT64_MAX || wanted <= nearest_start - candidate)) break;
        if (!align_up(nearest_end, MBR_ALIGN_SECTORS, &candidate)) return XA_MBR_EDIT_NO_SPACE;
    }
    if (candidate >= dev->sector_count || wanted > dev->sector_count - candidate ||
        candidate > 0xffffffffULL || wanted > 0xffffffffULL) return XA_MBR_EDIT_NO_SPACE;

    size_t slot = 0u;
    while (slot < 4u && s[MBR_ENTRY_OFFSET + slot * 16u + 4u] != 0u) ++slot;
    if (slot == 4u) return XA_MBR_EDIT_NO_SLOT;
    uint8_t *e = s + MBR_ENTRY_OFFSET + slot * 16u;
    for (size_t i = 0; i < 16u; ++i) e[i] = 0u;
    e[4] = type; put32(e + 8u, (uint32_t)candidate); put32(e + 12u, (uint32_t)wanted);
    copy_bytes(out, s, sizeof(s));
    if (created != NULL) {
        created->mbr_type = type; created->first_lba = candidate;
        created->sector_count = wanted; created->bootable = false;
        for (size_t i = 0; i < 16u; ++i) { created->type_guid[i] = 0u; created->unique_guid[i] = 0u; }
    }
    return XA_MBR_EDIT_OK;
}

xa_mbr_edit_result_t xa_mbr_plan_delete(const xa_block_device_t *dev, size_t index,
                                        uint8_t out[512], xa_partition_t *deleted) {
    uint8_t s[512]; xa_partition_t parts[4]; size_t count = 0u;
    if (out == NULL || !read_mbr(dev, s)) return XA_MBR_EDIT_INVALID;
    xa_mbr_edit_result_t r = scan_mbr_entries(dev, s, parts, &count);
    if (r != XA_MBR_EDIT_OK) return r;
    if (index >= count) return XA_MBR_EDIT_INVALID;
    size_t ordinal = 0u, slot = 4u;
    for (size_t i = 0; i < 4u; ++i) {
        if (s[MBR_ENTRY_OFFSET + i * 16u + 4u] == 0u) continue;
        if (ordinal++ == index) { slot = i; break; }
    }
    if (slot == 4u) return XA_MBR_EDIT_INVALID;
    if (deleted != NULL) *deleted = parts[index];
    for (size_t i = 0; i < 16u; ++i) s[MBR_ENTRY_OFFSET + slot * 16u + i] = 0u;
    copy_bytes(out, s, sizeof(s)); return XA_MBR_EDIT_OK;
}

xa_mbr_edit_result_t xa_mbr_plan_set_type(const xa_block_device_t *dev, size_t index,
                                          uint8_t type, uint8_t out[512],
                                          uint8_t *old_type) {
    uint8_t s[512]; xa_partition_t parts[4]; size_t count = 0u;
    if (out == NULL || forbidden_type(type) || !read_mbr(dev, s)) return XA_MBR_EDIT_INVALID;
    xa_mbr_edit_result_t r = scan_mbr_entries(dev, s, parts, &count);
    if (r != XA_MBR_EDIT_OK) return r;
    if (index >= count) return XA_MBR_EDIT_INVALID;
    size_t ordinal = 0u;
    for (size_t i = 0; i < 4u; ++i) {
        uint8_t *e = s + MBR_ENTRY_OFFSET + i * 16u;
        if (e[4] == 0u) continue;
        if (ordinal++ == index) {
            if (old_type != NULL) *old_type = e[4];
            e[4] = type; copy_bytes(out, s, sizeof(s)); return XA_MBR_EDIT_OK;
        }
    }
    return XA_MBR_EDIT_INVALID;
}

xa_mbr_edit_result_t xa_mbr_commit(const xa_block_device_t *dev, const uint8_t sector[512]) {
    uint8_t verify[512];
    if (dev == NULL || sector == NULL || dev->read_only || dev->write == NULL)
        return XA_MBR_EDIT_INVALID;
    if (!xa_block_write(dev, 0u, 1u, sector)) return XA_MBR_EDIT_IO_ERROR;
    if (!xa_block_read(dev, 0u, 1u, verify)) return XA_MBR_EDIT_VERIFY_ERROR;
    for (size_t i = 0; i < 512u; ++i) if (verify[i] != sector[i]) return XA_MBR_EDIT_VERIFY_ERROR;
    return XA_MBR_EDIT_OK;
}
