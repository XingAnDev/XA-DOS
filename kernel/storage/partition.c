#include "xa_block.h"

#define MBR_PARTITION_OFFSET 446u
#define MBR_ENTRY_SIZE 16u
#define GPT_HEADER_MIN_SIZE 92u
#define GPT_MAX_ENTRIES 128u
#define GPT_ENTRY_MIN_SIZE 128u
#define GPT_ENTRY_MAX_SIZE 512u


static uint32_t get_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t get_le64(const uint8_t *p) {
    return (uint64_t)get_le32(p) | ((uint64_t)get_le32(p + 4) << 32);
}

static bool all_zero(const uint8_t *p, size_t length) {
    uint8_t value = 0u;
    for (size_t i = 0; i < length; ++i) value |= p[i];
    return value == 0u;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *data, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8u; ++bit) {
            uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
            crc = (crc >> 1) ^ (0xedb88320u & mask);
        }
    }
    return crc;
}

uint32_t xa_crc32(const void *data, size_t length) {
    if (data == NULL && length != 0u) return 0u;
    return ~crc32_update(0xffffffffu, (const uint8_t *)data, length);
}

static size_t scan_mbr(const xa_block_device_t *device, const uint8_t sector[512],
                       xa_partition_t *partitions, size_t capacity) {
    size_t found = 0u;
    xa_partition_t temporary[4];
    uint64_t starts[4];
    uint64_t ends[4];
    for (size_t i = 0; i < 4u; ++i) {
        const uint8_t *entry = &sector[MBR_PARTITION_OFFSET + i * MBR_ENTRY_SIZE];
        uint8_t boot = entry[0];
        uint8_t type = entry[4];
        uint64_t start = get_le32(&entry[8]);
        uint64_t count = get_le32(&entry[12]);
        if (type == 0u || count == 0u) continue;
        if ((boot != 0u && boot != 0x80u) || start == 0u ||
            start >= device->sector_count || count > device->sector_count - start) return SIZE_MAX;
        uint64_t end = start + count - 1u;
        for (size_t prior = 0; prior < found; ++prior) {
            if (!(end < starts[prior] || start > ends[prior])) return SIZE_MAX;
        }
        starts[found] = start;
        ends[found] = end;
        if (found < XA_PARTITION_MAX_RESULTS) {
            xa_partition_t *out = &temporary[found];
            for (size_t j = 0; j < sizeof(*out); ++j) ((uint8_t *)out)[j] = 0u;
            out->mbr_type = type;
            out->first_lba = start;
            out->sector_count = count;
            out->bootable = boot == 0x80u;
        }
        ++found;
    }
    size_t copy_count = found < capacity ? found : capacity;
    if (copy_count > XA_PARTITION_MAX_RESULTS) copy_count = XA_PARTITION_MAX_RESULTS;
    for (size_t i = 0; i < copy_count; ++i) partitions[i] = temporary[i];
    return found;
}

static size_t scan_gpt(const xa_block_device_t *device, xa_partition_t *partitions,
                       size_t capacity) {
    uint8_t header[XA_BLOCK_SECTOR_SIZE];
    if (!xa_block_read(device, 1u, 1u, header)) return SIZE_MAX;
    if (header[0] != 'E' || header[1] != 'F' || header[2] != 'I' || header[3] != ' ' ||
        header[4] != 'P' || header[5] != 'A' || header[6] != 'R' || header[7] != 'T') return SIZE_MAX;

    uint32_t header_size = get_le32(&header[12]);
    uint32_t expected_header_crc = get_le32(&header[16]);
    if (header_size < GPT_HEADER_MIN_SIZE || header_size > XA_BLOCK_SECTOR_SIZE ||
        (header_size & 3u) != 0u || get_le32(&header[20]) != 0u) return SIZE_MAX;
    header[16] = header[17] = header[18] = header[19] = 0u;
    if (xa_crc32(header, header_size) != expected_header_crc) return SIZE_MAX;
    uint64_t current_lba = get_le64(&header[24]);
    uint64_t backup_lba = get_le64(&header[32]);
    uint64_t first_usable = get_le64(&header[40]);
    uint64_t last_usable = get_le64(&header[48]);
    uint64_t entries_lba = get_le64(&header[72]);
    uint32_t entry_count = get_le32(&header[80]);
    uint32_t entry_size = get_le32(&header[84]);
    uint32_t expected_entries_crc = get_le32(&header[88]);
    if (current_lba != 1u || backup_lba != device->sector_count - 1u || backup_lba == current_lba ||
        first_usable < 2u || first_usable > last_usable || last_usable >= backup_lba ||
        entries_lba < 2u || entries_lba >= device->sector_count ||
        entries_lba > first_usable ||
        entry_count == 0u || entry_count > GPT_MAX_ENTRIES ||
        entry_size < GPT_ENTRY_MIN_SIZE || entry_size > GPT_ENTRY_MAX_SIZE ||
        (XA_BLOCK_SECTOR_SIZE % entry_size) != 0u) return SIZE_MAX;

    uint64_t array_bytes = (uint64_t)entry_count * entry_size;
    uint64_t array_sectors = (array_bytes + XA_BLOCK_SECTOR_SIZE - 1u) / XA_BLOCK_SECTOR_SIZE;
    if (array_sectors == 0u || array_sectors > device->sector_count - entries_lba ||
        array_sectors > first_usable - entries_lba) return SIZE_MAX;

    uint8_t sector[XA_BLOCK_SECTOR_SIZE];
    uint32_t crc = 0xffffffffu;
    size_t found = 0u;
    uint32_t entries_per_sector = XA_BLOCK_SECTOR_SIZE / entry_size;
    uint64_t partition_starts[GPT_MAX_ENTRIES];
    uint64_t partition_ends[GPT_MAX_ENTRIES];
    xa_partition_t temporary[XA_PARTITION_MAX_RESULTS];
    for (uint64_t s = 0; s < array_sectors; ++s) {
        if (!xa_block_read(device, entries_lba + s, 1u, sector)) return SIZE_MAX;
        uint64_t remain = array_bytes - s * XA_BLOCK_SECTOR_SIZE;
        size_t bytes_this_sector = remain < XA_BLOCK_SECTOR_SIZE ? (size_t)remain : XA_BLOCK_SECTOR_SIZE;
        crc = crc32_update(crc, sector, bytes_this_sector);
        for (uint32_t e = 0; e < entries_per_sector; ++e) {
            uint64_t index = s * entries_per_sector + e;
            if (index >= entry_count) break;
            const uint8_t *entry = &sector[e * entry_size];
            if (all_zero(entry, 16u)) continue;
            if (all_zero(&entry[16], 16u)) return SIZE_MAX;
            uint64_t first = get_le64(&entry[32]);
            uint64_t last = get_le64(&entry[40]);
            if (first < first_usable || last > last_usable || first > last) return SIZE_MAX;
            for (size_t prior = 0; prior < found; ++prior) {
                if (!(last < partition_starts[prior] || first > partition_ends[prior])) return SIZE_MAX;
            }
            partition_starts[found] = first;
            partition_ends[found] = last;
            if (found < XA_PARTITION_MAX_RESULTS) {
                xa_partition_t *out = &temporary[found];
                for (size_t j = 0; j < sizeof(*out); ++j) ((uint8_t *)out)[j] = 0u;
                for (size_t j = 0; j < 16u; ++j) {
                    out->type_guid[j] = entry[j];
                    out->unique_guid[j] = entry[16u + j];
                }
                out->first_lba = first;
                out->sector_count = last - first + 1u;
            }
            ++found;
        }
    }
    if (~crc != expected_entries_crc) return SIZE_MAX;
    size_t copy_count = found < capacity ? found : capacity;
    if (copy_count > XA_PARTITION_MAX_RESULTS) copy_count = XA_PARTITION_MAX_RESULTS;
    for (size_t i = 0; i < copy_count; ++i) partitions[i] = temporary[i];
    return found;
}

size_t xa_partition_scan(const xa_block_device_t *device,
                         xa_partition_t *partitions, size_t capacity,
                         xa_partition_table_t *table_type) {
    if (table_type != NULL) *table_type = XA_PARTITION_NONE;
    if (device == NULL || partitions == NULL || capacity == 0u ||
        device->sector_count < 2u || device->sector_size != XA_BLOCK_SECTOR_SIZE) return SIZE_MAX;
    uint8_t sector[XA_BLOCK_SECTOR_SIZE];
    if (!xa_block_read(device, 0u, 1u, sector)) return SIZE_MAX;
    if (sector[510] != 0x55u || sector[511] != 0xaau) return 0u;

    bool protective = false;
    for (size_t i = 0; i < 4u; ++i) {
        if (sector[MBR_PARTITION_OFFSET + i * MBR_ENTRY_SIZE + 4u] == 0xeeu) protective = true;
    }
    if (protective) {
        size_t result = scan_gpt(device, partitions,
                                 capacity < XA_PARTITION_MAX_RESULTS ? capacity : XA_PARTITION_MAX_RESULTS);
        if (result != SIZE_MAX && table_type != NULL) *table_type = XA_PARTITION_GPT;
        return result;
    }
    size_t result = scan_mbr(device, sector, partitions,
                             capacity < XA_PARTITION_MAX_RESULTS ? capacity : XA_PARTITION_MAX_RESULTS);
    if (result != SIZE_MAX && table_type != NULL && result != 0u) *table_type = XA_PARTITION_MBR;
    return result;
}
