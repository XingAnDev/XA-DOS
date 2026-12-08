#include "xa_pfs.h"

#define PFS_VERSION_V1 1u
#define PFS_VERSION_V2 2u
#define PFS_V2_STATE_OFFSET 48u
#define PFS_V2_FEATURE_OFFSET 52u
#define PFS_V2_STATE_CLEAN 0x4E41454Cu /* "LEAN" in little endian */
#define PFS_V2_STATE_DIRTY 0x54524944u /* "DIRT" in little endian */
#define PFS_V2_SUPPORTED_FEATURES 0u
#define PFS_SUPER_A 1u
#define PFS_SUPER_B 2u
#define PFS_TABLE_A 3u
#define PFS_TABLE_B 11u
#define PFS_TABLE_SECTORS 8u
#define PFS_DATA_START 19u
#define PFS_INODE_SIZE 64u
#define PFS_INODE_COUNT XA_PFS_MAX_FILES
#define PFS_SB_CRC_OFFSET 508u
#define PFS_INODE_ACTIVE 1u

static uint32_t get32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t get64(const uint8_t *p) { return (uint64_t)get32(p) | ((uint64_t)get32(p + 4) << 32); }
static void put32(uint8_t *p, uint32_t v) { for (unsigned i = 0; i < 4u; ++i) p[i] = (uint8_t)(v >> (i * 8u)); }
static void put64(uint8_t *p, uint64_t v) { put32(p, (uint32_t)v); put32(p + 4, (uint32_t)(v >> 32)); }
static void bytes_copy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
}
static void bytes_zero(void *dst, size_t n) { uint8_t *d = (uint8_t *)dst; for (size_t i = 0; i < n; ++i) d[i] = 0u; }
static bool name_valid(const char *name, size_t *length) {
    if (name == NULL || length == NULL) return false;
    size_t n = 0u;
    while (n <= XA_PFS_NAME_MAX && name[n] != '\0') {
        char c = name[n];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
        ++n;
    }
    if (n == 0u || n > XA_PFS_NAME_MAX || (n == 1u && name[0] == '.') ||
        (n == 2u && name[0] == '.' && name[1] == '.')) return false;
    *length = n;
    return true;
}
static uint8_t ascii_lower(uint8_t c) {
    return c >= 'A' && c <= 'Z' ? (uint8_t)(c - 'A' + 'a') : c;
}
static bool name_equal(const uint8_t *entry, const char *name, size_t n) {
    size_t i = 0u;
    while (i < n && ascii_lower(entry[i]) == ascii_lower((uint8_t)name[i])) ++i;
    return i == n && entry[i] == 0u;
}
static uint64_t inode_start(const uint8_t *inode) { return get64(inode + 40); }
static uint64_t inode_size(const uint8_t *inode) { return get32(inode + 48); }
static uint64_t inode_sectors(const uint8_t *inode) {
    uint64_t size = inode_size(inode);
    return (size + XA_BLOCK_SECTOR_SIZE - 1u) / XA_BLOCK_SECTOR_SIZE;
}
static bool entry_active(const uint8_t *inode) { return get32(inode + 52) == PFS_INODE_ACTIVE; }
static size_t find_entry(const uint8_t *table, const char *name, size_t n) {
    for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
        const uint8_t *inode = table + i * PFS_INODE_SIZE;
        if (entry_active(inode) && name_equal(inode, name, n)) return i;
    }
    return PFS_INODE_COUNT;
}
static bool metadata_valid(const uint8_t *table, const xa_block_device_t *device) {
    for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
        const uint8_t *a = table + i * PFS_INODE_SIZE;
        if (!entry_active(a)) continue;
        size_t name_len = 0u;
        char name[40];
        bytes_copy(name, a, sizeof(name));
        if (!name_valid(name, &name_len) || name[name_len] != '\0') return false;
        uint64_t start = inode_start(a), sectors = inode_sectors(a), size = inode_size(a);
        if (size == 0u || size > XA_PFS_MAX_FILE_SIZE || sectors == 0u ||
            start < PFS_DATA_START || start >= device->sector_count ||
            sectors > device->sector_count - start) return false;
        for (size_t j = 0; j < i; ++j) {
            const uint8_t *b = table + j * PFS_INODE_SIZE;
            if (!entry_active(b)) continue;
            if (name_equal(b, name, name_len)) return false;
            uint64_t bs = inode_start(b), bn = inode_sectors(b);
            if (!(start + sectors <= bs || bs + bn <= start)) return false;
        }
    }
    return true;
}
static uint32_t superblock_crc(uint8_t *sb) {
    uint8_t saved[4]; bytes_copy(saved, sb + PFS_SB_CRC_OFFSET, 4u);
    bytes_zero(sb + PFS_SB_CRC_OFFSET, 4u);
    uint32_t crc = xa_crc32(sb, XA_BLOCK_SECTOR_SIZE);
    bytes_copy(sb + PFS_SB_CRC_OFFSET, saved, 4u);
    return crc;
}
static bool superblock_has_unsupported_version(uint8_t *sb,
                                                const xa_block_device_t *device) {
    if (sb == NULL || device == NULL ||
        sb[0] != 'X' || sb[1] != 'A' || sb[2] != 'P' ||
        sb[3] != 'F' || sb[4] != 'S') return false;
    uint32_t version = get32(sb + 8u);
    if (version == PFS_VERSION_V1 || version == PFS_VERSION_V2) return false;
    /* Validate the common header fields before assigning a format diagnosis.
       This avoids calling random, corrupt or wrong-sized sectors "new XAPFS". */
    if (get32(sb + 12u) != XA_BLOCK_SECTOR_SIZE ||
        get64(sb + 16u) != device->sector_count ||
        get64(sb + 24u) == 0u || get32(sb + 32u) > 1u ||
        get64(sb + 40u) != PFS_DATA_START) return false;
    return get32(sb + PFS_SB_CRC_OFFSET) == superblock_crc(sb);
}
static bool build_superblock(uint8_t sb[512], uint64_t sectors,
                             uint64_t generation, uint8_t table_id,
                             uint32_t table_crc, uint32_t version,
                             bool clean) {
    bytes_zero(sb, XA_BLOCK_SECTOR_SIZE);
    const uint8_t magic_v1[8] = {'X','A','P','F','S','1',0,0};
    const uint8_t magic_v2[8] = {'X','A','P','F','S','2',0,0};
    if (version != PFS_VERSION_V1 && version != PFS_VERSION_V2) return false;
    bytes_copy(sb, version == PFS_VERSION_V1 ? magic_v1 : magic_v2, 8u);
    put32(sb + 8, version);
    put32(sb + 12, XA_BLOCK_SECTOR_SIZE);
    put64(sb + 16, sectors);
    put64(sb + 24, generation);
    put32(sb + 32, table_id);
    put32(sb + 36, table_crc);
    put64(sb + 40, PFS_DATA_START);
    if (version == PFS_VERSION_V2) {
        put32(sb + PFS_V2_STATE_OFFSET, clean ? PFS_V2_STATE_CLEAN : PFS_V2_STATE_DIRTY);
        put32(sb + PFS_V2_FEATURE_OFFSET, PFS_V2_SUPPORTED_FEATURES);
    }
    put32(sb + PFS_SB_CRC_OFFSET, superblock_crc(sb));
    return true;
}
static bool validate_superblock(uint8_t sb[512], const xa_block_device_t *device,
                                uint64_t *generation, uint8_t *table_id,
                                uint32_t *table_crc, uint32_t *version,
                                bool *clean) {
    static const uint8_t magic_v1[8] = {'X','A','P','F','S','1',0,0};
    static const uint8_t magic_v2[8] = {'X','A','P','F','S','2',0,0};
    uint32_t found_version = get32(sb + 8);
    const uint8_t *expected_magic = found_version == PFS_VERSION_V1 ? magic_v1 :
                                    (found_version == PFS_VERSION_V2 ? magic_v2 : NULL);
    if (expected_magic == NULL) return false;
    for (size_t i = 0; i < 8u; ++i) if (sb[i] != expected_magic[i]) return false;
    if (get32(sb + 12) != XA_BLOCK_SECTOR_SIZE ||
        get64(sb + 16) != device->sector_count || get64(sb + 40) != PFS_DATA_START) return false;
    bool found_clean = true;
    if (found_version == PFS_VERSION_V2) {
        uint32_t state = get32(sb + PFS_V2_STATE_OFFSET);
        if (state != PFS_V2_STATE_CLEAN && state != PFS_V2_STATE_DIRTY) return false;
        if (get32(sb + PFS_V2_FEATURE_OFFSET) != PFS_V2_SUPPORTED_FEATURES) return false;
        found_clean = state == PFS_V2_STATE_CLEAN;
    }
    uint32_t expected = get32(sb + PFS_SB_CRC_OFFSET);
    if (superblock_crc(sb) != expected) return false;
    uint32_t t = get32(sb + 32);
    if (t > 1u) return false;
    *generation = get64(sb + 24); *table_id = (uint8_t)t; *table_crc = get32(sb + 36);
    if (version != NULL) *version = found_version;
    if (clean != NULL) *clean = found_clean;
    return *generation != 0u;
}
static uint64_t table_lba(uint8_t table_id) { return table_id == 0u ? PFS_TABLE_A : PFS_TABLE_B; }

static bool write_superblock_state(xa_pfs_t *fs, bool clean) {
    if (fs == NULL || !fs->mounted || fs->device == NULL ||
        fs->device->read_only || fs->device->write == NULL ||
        fs->generation == UINT64_MAX) return false;
    uint8_t next_sb = (uint8_t)(fs->active_superblock ^ 1u);
    uint8_t sb[XA_BLOCK_SECTOR_SIZE];
    uint32_t crc = xa_crc32(fs->table, sizeof(fs->table));
    if (!build_superblock(sb, fs->device->sector_count, fs->generation + 1u,
                          fs->active_table, crc, fs->version, clean)) return false;
    uint64_t lba = next_sb == 0u ? PFS_SUPER_A : PFS_SUPER_B;
    if (!xa_block_write(fs->device, lba, 1u, sb)) { fs->mounted = false; return false; }
    uint8_t verify[XA_BLOCK_SECTOR_SIZE];
    uint64_t gen = 0u; uint8_t table_id = 0u; uint32_t table_crc = 0u;
    uint32_t version = 0u; bool verify_clean = false;
    if (!xa_block_read(fs->device, lba, 1u, verify) ||
        !validate_superblock(verify, fs->device, &gen, &table_id, &table_crc,
                             &version, &verify_clean) ||
        gen != fs->generation + 1u || table_id != fs->active_table ||
        table_crc != crc || version != fs->version || verify_clean != clean) {
        fs->mounted = false;
        return false;
    }
    fs->generation = gen;
    fs->active_superblock = next_sb;
    fs->dirty = !clean;
    return true;
}

static bool ensure_dirty(xa_pfs_t *fs) {
    if (fs == NULL || !fs->mounted || fs->recovery_required) return false;
    if (fs->version != PFS_VERSION_V2 || fs->dirty) return true;
    return write_superblock_state(fs, false);
}

static bool commit_table(xa_pfs_t *fs, const uint8_t *new_table) {
    if (!ensure_dirty(fs)) return false;
    if (fs->generation == UINT64_MAX) return false;
    uint8_t next_table = (uint8_t)(fs->active_table ^ 1u);
    uint8_t next_sb = (uint8_t)(fs->active_superblock ^ 1u);
    uint32_t crc = xa_crc32(new_table, XA_PFS_TABLE_BYTES);
    if (!xa_block_write(fs->device, table_lba(next_table), PFS_TABLE_SECTORS, new_table)) { fs->mounted = false; return false; }

    /* Read back the inactive metadata copy before committing its superblock. */
    uint8_t verify_table[XA_PFS_TABLE_BYTES];
    if (!xa_block_read(fs->device, table_lba(next_table), PFS_TABLE_SECTORS, verify_table) ||
        xa_crc32(verify_table, sizeof(verify_table)) != crc ||
        !metadata_valid(verify_table, fs->device)) { fs->mounted = false; return false; }

    uint8_t sb[XA_BLOCK_SECTOR_SIZE];
    (void)build_superblock(sb, fs->device->sector_count, fs->generation + 1u,
                           next_table, crc, fs->version, false);
    uint64_t sb_lba = next_sb == 0u ? PFS_SUPER_A : PFS_SUPER_B;
    if (!xa_block_write(fs->device, sb_lba, 1u, sb)) {
        /* The device may have completed the write despite reporting an error.
         * Force a remount to discover which generation is durable. */
        fs->mounted = false;
        return false;
    }
    uint8_t verify_sb[XA_BLOCK_SECTOR_SIZE];
    uint64_t verify_generation = 0u; uint8_t verify_table_id = 0u; uint32_t verify_crc = 0u;
    uint32_t verify_version = 0u; bool verify_clean = true;
    if (!xa_block_read(fs->device, sb_lba, 1u, verify_sb) ||
        !validate_superblock(verify_sb, fs->device, &verify_generation,
                             &verify_table_id, &verify_crc, &verify_version, &verify_clean) ||
        verify_generation != fs->generation + 1u || verify_table_id != next_table ||
        verify_crc != crc || verify_version != fs->version ||
        (verify_version == PFS_VERSION_V2 && verify_clean)) {
        fs->mounted = false;
        return false;
    }
    bytes_copy(fs->table, new_table, XA_PFS_TABLE_BYTES);
    fs->active_table = next_table; fs->active_superblock = next_sb; ++fs->generation;
    return true;
}

bool xa_pfs_format(const xa_block_device_t *device) {
    if (device == NULL || device->read_only || device->write == NULL ||
        device->sector_size != XA_BLOCK_SECTOR_SIZE || device->sector_count < 64u) return false;
    uint8_t empty[XA_PFS_TABLE_BYTES]; bytes_zero(empty, sizeof(empty));
    if (!xa_block_write(device, PFS_TABLE_A, PFS_TABLE_SECTORS, empty) ||
        !xa_block_write(device, PFS_TABLE_B, PFS_TABLE_SECTORS, empty)) return false;
    uint8_t verify[XA_PFS_TABLE_BYTES];
    if (!xa_block_read(device, PFS_TABLE_A, PFS_TABLE_SECTORS, verify) ||
        xa_crc32(verify, sizeof(verify)) != xa_crc32(empty, sizeof(empty))) return false;
    if (!xa_block_read(device, PFS_TABLE_B, PFS_TABLE_SECTORS, verify) ||
        xa_crc32(verify, sizeof(verify)) != xa_crc32(empty, sizeof(empty))) return false;
    uint8_t sb[XA_BLOCK_SECTOR_SIZE];
    (void)build_superblock(sb, device->sector_count, 1u, 0u,
                           xa_crc32(empty, sizeof(empty)), PFS_VERSION_V2, true);
    if (!xa_block_write(device, PFS_SUPER_A, 1u, sb)) return false;
    uint8_t verify_sb[XA_BLOCK_SECTOR_SIZE];
    if (!xa_block_read(device, PFS_SUPER_A, 1u, verify_sb)) return false;
    uint64_t generation = 0u; uint8_t table_id = 0u; uint32_t table_crc = 0u;
    uint32_t version = 0u; bool clean = false;
    return validate_superblock(verify_sb, device, &generation, &table_id, &table_crc,
                               &version, &clean) && generation == 1u && table_id == 0u &&
           version == PFS_VERSION_V2 && clean && table_crc == xa_crc32(empty, sizeof(empty));
}

xa_pfs_mount_result_t xa_pfs_mount_ex(xa_pfs_t *fs, const xa_block_device_t *device) {
    if (fs == NULL || device == NULL) return XA_PFS_MOUNT_BAD_ARGUMENT;
    if (device->sector_size != XA_BLOCK_SECTOR_SIZE || device->read == NULL ||
        device->sector_count < 64u) return XA_PFS_MOUNT_BAD_GEOMETRY;

    /* Build the candidate state locally. A failed mount must not destroy an
       already-mounted filesystem object supplied by the caller. */
    uint8_t sb[2][512], tables[2][XA_PFS_TABLE_BYTES];
    bool valid[2] = {false, false};
    bool read_error = false, table_crc_error = false, metadata_error = false;
    bool unsupported_version = false;
    uint64_t gen[2] = {0u, 0u};
    uint8_t tid[2] = {0u, 0u};
    uint32_t crc[2] = {0u, 0u};
    uint32_t version[2] = {0u, 0u};
    bool clean[2] = {true, true};
    const uint64_t sb_lbas[2] = {PFS_SUPER_A, PFS_SUPER_B};
    for (size_t i = 0; i < 2u; ++i) {
        if (!xa_block_read(device, sb_lbas[i], 1u, sb[i])) {
            read_error = true;
            continue;
        }
        if (!validate_superblock(sb[i], device, &gen[i], &tid[i], &crc[i],
                                 &version[i], &clean[i])) {
            /* Do not label random/corrupt sectors as an unsupported format.
               A version diagnostic is trustworthy only when the signature
               and the superblock's own CRC are both valid. */
            if (superblock_has_unsupported_version(sb[i], device))
                unsupported_version = true;
            continue;
        }
        if (!xa_block_read(device, table_lba(tid[i]), PFS_TABLE_SECTORS, tables[i])) {
            read_error = true;
            continue;
        }
        if (xa_crc32(tables[i], XA_PFS_TABLE_BYTES) != crc[i]) {
            table_crc_error = true;
            continue;
        }
        if (!metadata_valid(tables[i], device)) {
            metadata_error = true;
            continue;
        }
        valid[i] = true;
    }
    if (!valid[0] && !valid[1]) {
        if (metadata_error) return XA_PFS_MOUNT_METADATA_ERROR;
        if (table_crc_error) return XA_PFS_MOUNT_TABLE_CRC_ERROR;
        if (read_error) return XA_PFS_MOUNT_IO_ERROR;
        if (unsupported_version) return XA_PFS_MOUNT_UNSUPPORTED_VERSION;
        return XA_PFS_MOUNT_NO_VALID_SUPERBLOCK;
    }
    size_t selected = !valid[0] ? 1u : (!valid[1] ? 0u : (gen[1] > gen[0] ? 1u : 0u));
    xa_pfs_t candidate;
    bytes_zero(&candidate, sizeof(candidate));
    candidate.device = device;
    candidate.generation = gen[selected];
    candidate.version = version[selected];
    candidate.active_table = tid[selected];
    candidate.active_superblock = (uint8_t)selected;
    candidate.mounted = true;
    candidate.dirty = version[selected] == PFS_VERSION_V2 && !clean[selected];
    candidate.recovery_required = candidate.dirty;
    bytes_copy(candidate.table, tables[selected], XA_PFS_TABLE_BYTES);
    bytes_copy(fs, &candidate, sizeof(candidate));
    return XA_PFS_MOUNT_OK;
}

bool xa_pfs_mount(xa_pfs_t *fs, const xa_block_device_t *device) {
    return xa_pfs_mount_ex(fs, device) == XA_PFS_MOUNT_OK;
}

static bool extent_free(const uint8_t *table, uint64_t start, uint64_t sectors) {
    for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
        const uint8_t *inode = table + i * PFS_INODE_SIZE;
        if (!entry_active(inode)) continue;
        uint64_t other = inode_start(inode), count = inode_sectors(inode);
        if (!(start + sectors <= other || other + count <= start)) return false;
    }
    return true;
}
static bool find_extent(const xa_pfs_t *fs, const uint8_t *table,
                        uint64_t sectors, uint64_t *start_out) {
    uint64_t candidate = PFS_DATA_START;
    while (candidate < fs->device->sector_count && sectors <= fs->device->sector_count - candidate) {
        if (extent_free(table, candidate, sectors)) { *start_out = candidate; return true; }
        uint64_t next = candidate + 1u;
        for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
            const uint8_t *inode = table + i * PFS_INODE_SIZE;
            if (!entry_active(inode)) continue;
            uint64_t other = inode_start(inode), count = inode_sectors(inode);
            if (candidate >= other && candidate - other < count && other + count > next) next = other + count;
        }
        candidate = next;
    }
    return false;
}

bool xa_pfs_write(xa_pfs_t *fs, const char *name, const void *data, size_t size) {
    if (fs == NULL || !fs->mounted || fs->device == NULL || data == NULL || size == 0u ||
        size > XA_PFS_MAX_FILE_SIZE || fs->device->read_only || fs->device->write == NULL ||
        fs->recovery_required) return false;
    size_t n = 0u; if (!name_valid(name, &n)) return false;
    uint8_t new_table[XA_PFS_TABLE_BYTES]; bytes_copy(new_table, fs->table, sizeof(new_table));
    size_t index = find_entry(new_table, name, n);
    if (index == PFS_INODE_COUNT) {
        for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
            if (!entry_active(new_table + i * PFS_INODE_SIZE)) { index = i; break; }
        }
    }
    if (index == PFS_INODE_COUNT) return false;
    uint64_t sectors = (size + XA_BLOCK_SECTOR_SIZE - 1u) / XA_BLOCK_SECTOR_SIZE;
    uint64_t start = 0u;
    if (!find_extent(fs, new_table, sectors, &start)) return false;

    /* Persist a dirty marker before touching file data. This makes an
       interrupted write discoverable even when the metadata commit never runs. */
    if (!ensure_dirty(fs)) return false;

    uint8_t sector[XA_BLOCK_SECTOR_SIZE];
    const uint8_t *src = (const uint8_t *)data;
    size_t remaining = size;
    for (uint64_t i = 0; i < sectors; ++i) {
        bytes_zero(sector, sizeof(sector));
        size_t chunk = remaining > sizeof(sector) ? sizeof(sector) : remaining;
        bytes_copy(sector, src, chunk);
        if (!xa_block_write(fs->device, start + i, 1u, sector)) { fs->mounted = false; return false; }
        uint8_t verify[XA_BLOCK_SECTOR_SIZE];
        if (!xa_block_read(fs->device, start + i, 1u, verify)) { fs->mounted = false; return false; }
        for (size_t j = 0; j < sizeof(sector); ++j) if (sector[j] != verify[j]) { fs->mounted = false; return false; }
        src += chunk; remaining -= chunk;
    }
    uint8_t *inode = new_table + index * PFS_INODE_SIZE;
    bytes_zero(inode, PFS_INODE_SIZE);
    bytes_copy(inode, name, n); put64(inode + 40, start); put32(inode + 48, (uint32_t)size);
    put32(inode + 52, PFS_INODE_ACTIVE); put32(inode + 56, xa_crc32(data, size));
    return commit_table(fs, new_table);
}

bool xa_pfs_read(xa_pfs_t *fs, const char *name, void *buffer,
                 size_t capacity, size_t *size_out) {
    if (fs == NULL || !fs->mounted || name == NULL || buffer == NULL) return false;
    size_t n = 0u; if (!name_valid(name, &n)) return false;
    size_t index = find_entry(fs->table, name, n); if (index == PFS_INODE_COUNT) return false;
    const uint8_t *inode = fs->table + index * PFS_INODE_SIZE;
    size_t size = (size_t)inode_size(inode); if (size > capacity) return false;
    uint64_t start = inode_start(inode), sectors = inode_sectors(inode);
    uint8_t sector[XA_BLOCK_SECTOR_SIZE]; size_t copied = 0u;
    for (uint64_t i = 0; i < sectors; ++i) {
        if (!xa_block_read(fs->device, start + i, 1u, sector)) return false;
        size_t chunk = size - copied; if (chunk > sizeof(sector)) chunk = sizeof(sector);
        bytes_copy((uint8_t *)buffer + copied, sector, chunk); copied += chunk;
    }
    if (xa_crc32(buffer, size) != get32(inode + 56)) return false;
    if (size_out != NULL) *size_out = size;
    return true;
}

bool xa_pfs_read_range(xa_pfs_t *fs, const char *name, uint64_t offset,
                       void *buffer, size_t capacity, size_t *read_out) {
    if (fs == NULL || !fs->mounted || name == NULL || buffer == NULL) return false;
    size_t n = 0u; if (!name_valid(name, &n)) return false;
    size_t index = find_entry(fs->table, name, n); if (index == PFS_INODE_COUNT) return false;
    const uint8_t *inode = fs->table + index * PFS_INODE_SIZE;
    uint64_t size = inode_size(inode); if (offset > size) return false;
    size_t wanted = (size_t)(size - offset); if (wanted > capacity) wanted = capacity;
    uint64_t start = inode_start(inode);
    uint8_t sector[XA_BLOCK_SECTOR_SIZE]; size_t copied = 0u;
    while (copied < wanted) {
        uint64_t absolute = offset + copied;
        uint64_t sector_index = absolute / XA_BLOCK_SECTOR_SIZE;
        size_t within = (size_t)(absolute % XA_BLOCK_SECTOR_SIZE);
        if (!xa_block_read(fs->device, start + sector_index, 1u, sector)) return false;
        size_t chunk = XA_BLOCK_SECTOR_SIZE - within;
        if (chunk > wanted - copied) chunk = wanted - copied;
        bytes_copy((uint8_t *)buffer + copied, sector + within, chunk);
        copied += chunk;
    }
    if (read_out != NULL) *read_out = copied;
    return true;
}

bool xa_pfs_verify_file(xa_pfs_t *fs, const char *name) {
    if (fs == NULL || !fs->mounted || name == NULL) return false;
    size_t n = 0u; if (!name_valid(name, &n)) return false;
    size_t index = find_entry(fs->table, name, n); if (index == PFS_INODE_COUNT) return false;
    const uint8_t *inode = fs->table + index * PFS_INODE_SIZE;
    uint64_t size = inode_size(inode), start = inode_start(inode), sectors = inode_sectors(inode);
    uint32_t crc = 0xFFFFFFFFu;
    uint8_t sector[XA_BLOCK_SECTOR_SIZE];
    uint64_t remaining = size;
    for (uint64_t i = 0; i < sectors; ++i) {
        if (!xa_block_read(fs->device, start + i, 1u, sector)) return false;
        size_t chunk = remaining > XA_BLOCK_SECTOR_SIZE ? XA_BLOCK_SECTOR_SIZE : (size_t)remaining;
        for (size_t j = 0; j < chunk; ++j) {
            crc ^= sector[j];
            for (unsigned bit = 0; bit < 8u; ++bit) {
                uint32_t mask = (uint32_t)-(int32_t)(crc & 1u);
                crc = (crc >> 1) ^ (0xEDB88320u & mask);
            }
        }
        remaining -= chunk;
    }
    return (~crc) == get32(inode + 56);
}

bool xa_pfs_remove(xa_pfs_t *fs, const char *name) {
    if (fs == NULL || !fs->mounted || fs->device->read_only || fs->device->write == NULL) return false;
    size_t n = 0u; if (!name_valid(name, &n)) return false;
    size_t index = find_entry(fs->table, name, n); if (index == PFS_INODE_COUNT) return false;
    uint8_t new_table[XA_PFS_TABLE_BYTES]; bytes_copy(new_table, fs->table, sizeof(new_table));
    bytes_zero(new_table + index * PFS_INODE_SIZE, PFS_INODE_SIZE);
    return commit_table(fs, new_table);
}


bool xa_pfs_rename(xa_pfs_t *fs, const char *old_name, const char *new_name) {
    if (fs == NULL || !fs->mounted || fs->device == NULL ||
        fs->device->read_only || fs->device->write == NULL) return false;
    size_t old_len = 0u, new_len = 0u;
    if (!name_valid(old_name, &old_len) || !name_valid(new_name, &new_len)) return false;
    size_t index = find_entry(fs->table, old_name, old_len);
    if (index == PFS_INODE_COUNT || find_entry(fs->table, new_name, new_len) != PFS_INODE_COUNT)
        return false;
    uint8_t next[XA_PFS_TABLE_BYTES];
    bytes_copy(next, fs->table, sizeof(next));
    uint8_t *inode = next + index * PFS_INODE_SIZE;
    bytes_zero(inode, 40u);
    bytes_copy(inode, new_name, new_len);
    return commit_table(fs, next);
}

bool xa_pfs_get_info(const xa_pfs_t *fs, xa_pfs_info_t *info) {
    if (fs == NULL || info == NULL || !fs->mounted || fs->device == NULL) return false;
    bytes_zero(info, sizeof(*info));
    info->generation = fs->generation;
    info->volume_sectors = fs->device->sector_count;
    info->data_sectors = fs->device->sector_count > PFS_DATA_START ?
                         fs->device->sector_count - PFS_DATA_START : 0u;
    info->version = fs->version;
    info->dirty = fs->dirty;
    info->recovery_required = fs->recovery_required;
    info->read_only = fs->device->read_only || fs->device->write == NULL ||
                      fs->recovery_required;
    for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
        const uint8_t *inode = fs->table + i * PFS_INODE_SIZE;
        if (!entry_active(inode)) continue;
        ++info->file_count;
        info->used_sectors += inode_sectors(inode);
    }
    if (info->used_sectors > info->data_sectors) return false;
    info->free_sectors = info->data_sectors - info->used_sectors;
    return true;
}

bool xa_pfs_check(xa_pfs_t *fs, xa_pfs_check_report_t *report) {
    if (fs == NULL || report == NULL || !fs->mounted || fs->device == NULL) return false;
    fs->check_passed = false;
    bytes_zero(report, sizeof(*report));
    report->metadata_valid = metadata_valid(fs->table, fs->device);
    if (!report->metadata_valid) return false;
    bool all_ok = true;
    for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
        const uint8_t *inode = fs->table + i * PFS_INODE_SIZE;
        if (!entry_active(inode)) continue;
        ++report->files_checked;
        char name[40];
        bytes_copy(name, inode, sizeof(name));
        name[sizeof(name) - 1u] = '\0';
        if (!xa_pfs_verify_file(fs, name)) {
            ++report->files_failed;
            all_ok = false;
        }
    }
    fs->check_passed = all_ok;
    return all_ok;
}

bool xa_pfs_acknowledge_check(xa_pfs_t *fs) {
    if (fs == NULL || !fs->mounted || fs->device == NULL ||
        fs->version != PFS_VERSION_V2 || !fs->recovery_required ||
        !fs->check_passed || fs->device->read_only || fs->device->write == NULL)
        return false;
    if (!write_superblock_state(fs, true)) return false;
    fs->recovery_required = false;
    fs->check_passed = false;
    fs->dirty = false;
    return true;
}

bool xa_pfs_finish_unmount(xa_pfs_t *fs) {
    if (fs == NULL || !fs->mounted || fs->device == NULL) return false;
    bool clean = true;
    if (fs->version == PFS_VERSION_V2 && fs->dirty) {
        /* A recovery-required volume is deliberately left dirty. The caller
           must flush the block device before asking us to write CLEAN. */
        if (fs->recovery_required || fs->device->read_only || fs->device->write == NULL ||
            !write_superblock_state(fs, true)) clean = false;
    }
    fs->mounted = false;
    return clean;
}

size_t xa_pfs_list(const xa_pfs_t *fs, xa_pfs_dirent_t *entries, size_t capacity) {
    if (fs == NULL || !fs->mounted || (capacity != 0u && entries == NULL)) return 0u;
    size_t total = 0u;
    for (size_t i = 0; i < PFS_INODE_COUNT; ++i) {
        const uint8_t *inode = fs->table + i * PFS_INODE_SIZE;
        if (!entry_active(inode)) continue;
        if (total < capacity) {
            bytes_zero(&entries[total], sizeof(entries[total]));
            bytes_copy(entries[total].name, inode, sizeof(entries[total].name));
            entries[total].size_bytes = inode_size(inode);
        }
        ++total;
    }
    return total;
}
