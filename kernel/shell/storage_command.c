#include "xa.h"
#include "xa_exec.h"
#include "xa_ata.h"
#include "xa_block.h"
#include "xa_partition_edit.h"
#include "xa_pfs.h"
#include "xa_shell_cmd.h"
#include "xa_storage_service.h"

#define STORAGE_PAGE_ROWS 8u
#define MIB_SECTORS 2048u

static xa_pfs_t pfs;
static xa_block_slice_t pfs_slice;
static xa_block_device_t pfs_view;
static bool pfs_mounted;
static size_t mounted_disk = (size_t)-1;
static size_t mounted_partition = (size_t)-1;
static xa_partition_t part_cache[XA_PARTITION_MAX_RESULTS];
static size_t part_cache_count;
static xa_partition_table_t part_table;
static int cache_disk = -1;

static char *skip_space(char *p) { while (*p == ' ' || *p == '\t') ++p; return p; }
static int lower_ascii(int c) { return (c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c; }
static bool eq_ci(const char *a, const char *b) {
    if (a == NULL || b == NULL) return false;
    while (*a && *b && lower_ascii((unsigned char)*a) == lower_ascii((unsigned char)*b)) { ++a; ++b; }
    return *a == '\0' && *b == '\0';
}
static char *word(char **cursor) {
    char *p = skip_space(*cursor);
    if (*p == '\0') { *cursor = p; return NULL; }
    char *e = p; while (*e && *e != ' ' && *e != '\t') ++e;
    if (*e) *e++ = '\0';
    *cursor = skip_space(e);
    return p;
}
static bool parse_u32(const char *s, uint32_t *out) {
    if (s == NULL || out == NULL || *s == '\0') return false;
    uint32_t v = 0u;
    for (size_t i = 0; s[i] != '\0'; ++i) {
        if (s[i] < '0' || s[i] > '9') return false;
        uint32_t d = (uint32_t)(s[i] - '0');
        if (v > (UINT32_MAX - d) / 10u) return false;
        v = v * 10u + d;
    }
    *out = v; return true;
}
static bool parse_index(const char *s, size_t *out) {
    uint32_t v; if (!parse_u32(s, &v) || v >= XA_ATA_MAX_DEVICES) return false;
    *out = v; return true;
}
static bool parse_hex8(const char *s, uint8_t *out) {
    if (s == NULL || out == NULL || *s == '\0') return false;
    size_t i = 0u, digits = 0u; uint32_t value = 0u;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) i = 2u;
    for (; s[i] != '\0'; ++i) {
        int c = lower_ascii((unsigned char)s[i]); uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else return false;
        if (digits >= 2u) return false;
        value = value * 16u + d; ++digits;
    }
    if (digits == 0u) return false;
    *out = (uint8_t)value; return true;
}
static void print_hex8(uint8_t v) {
    static const char h[] = "0123456789ABCDEF";
    terminal_putc(h[v >> 4]); terminal_putc(h[v & 15u]);
}
static bool align_mib_sectors(uint64_t value, uint64_t *out) {
    uint64_t rem = value % MIB_SECTORS;
    uint64_t add = rem == 0u ? 0u : MIB_SECTORS - rem;
    if (out == NULL || value > UINT64_MAX - add) return false;
    *out = value + add;
    return true;
}
static void print_mib(uint64_t sectors) {
    uint64_t whole = sectors / MIB_SECTORS;
    uint64_t rem = sectors % MIB_SECTORS;
    terminal_write_u64(whole);
    if (rem != 0u) {
        terminal_putc('.');
        uint64_t hundredths = (rem * 100u) / MIB_SECTORS;
        if (hundredths < 10u) terminal_putc('0');
        terminal_write_u64(hundredths);
    }
    terminal_write(" MiB");
}
static bool load_partitions(size_t disk) {
    const xa_block_device_t *dev = xa_ata_get_block(disk);
    if (dev == NULL) return false;
    part_cache_count = xa_partition_scan(dev, part_cache, XA_PARTITION_MAX_RESULTS, &part_table);
    cache_disk = (int)disk;
    return part_cache_count != SIZE_MAX;
}
static void invalidate_partition_cache(void) { cache_disk = -1; part_cache_count = 0u; }
static void pager(const char *title, size_t rows, void (*render_row)(size_t, void *), void *context) {
    size_t page_count = (rows + STORAGE_PAGE_ROWS - 1u) / STORAGE_PAGE_ROWS;
    if (page_count == 0u) page_count = 1u;
    size_t page = 0u;
    for (;;) {
        size_t first = page * STORAGE_PAGE_ROWS;
        size_t end = first + STORAGE_PAGE_ROWS;
        if (end > rows) end = rows;
        terminal_clear();
        terminal_write("XA-DOS "); terminal_write(title); terminal_write("\nPAGE ");
        terminal_write_u64(page + 1u); terminal_write(" / "); terminal_write_u64(page_count);
        terminal_newline(); terminal_write("----------------------------------------\n");
        for (size_t i = first; i < end; ++i) render_row(i, context);
        if (rows == 0u) terminal_write("(NO ENTRIES)\n");
        terminal_newline(); terminal_write("PGUP: PREV  PGDN: NEXT  ESC: EXIT\n");
        int key = keyboard_getchar();
        if (key == 27) { terminal_clear(); return; }
        if (key == XA_KEY_PAGEUP) {
            if (page > 0u) --page; else speaker_beep_ms(35u);
        } else if (key == XA_KEY_PAGEDOWN) {
            if (page + 1u < page_count) ++page; else speaker_beep_ms(35u);
        }
    }
}
static bool confirm_preview(void) {
    terminal_write("\nCONFIRM THIS CHANGE? Y = APPLY, N / ESC = CANCEL: ");
    for (;;) {
        int key = keyboard_getchar();
        if (key == 'y' || key == 'Y') { terminal_write("YES\n"); return true; }
        if (key == 'n' || key == 'N' || key == 27) { terminal_write("CANCELLED\n"); return false; }
        speaker_beep_ms(25u);
    }
}
static bool disk_write_allowed(size_t disk) {
    xa_ata_info_t info;
    if (!xa_ata_get_info(disk, &info)) { terminal_write("DISK NOT PRESENT.\n"); return false; }
    if (!info.write_armed) { terminal_write("DISK IS READ-ONLY. RUN DISK ARM-WRITE N CONFIRM-WRITES FIRST.\n"); return false; }
    if (pfs_mounted && mounted_disk == disk) {
        terminal_write("REFUSED: UNMOUNT THE FILESYSTEM BEFORE PARTITION CHANGES.\n");
        return false;
    }
    return true;
}
static const char *edit_error(xa_mbr_edit_result_t r) {
    switch (r) {
        case XA_MBR_EDIT_GPT_READ_ONLY: return "GPT IS READ-ONLY IN DEV9.";
        case XA_MBR_EDIT_HAS_PARTITIONS: return "DISK ALREADY HAS PARTITIONS; INIT REFUSED.";
        case XA_MBR_EDIT_NO_SLOT: return "NO FREE PRIMARY PARTITION SLOT.";
        case XA_MBR_EDIT_NO_SPACE: return "NO SUITABLE ALIGNED FREE SPACE.";
        case XA_MBR_EDIT_INVALID: return "INVALID TABLE, ARGUMENT, OR DISK STATE.";
        case XA_MBR_EDIT_IO_ERROR: return "WRITE FAILED; DEVICE MAY HAVE AN UNCERTAIN STATE.";
        case XA_MBR_EDIT_VERIFY_ERROR: return "READ-BACK VERIFICATION FAILED; DISK DISARMED.";
        case XA_MBR_EDIT_UNALIGNED: return "PARTITION ALIGNMENT IS INVALID.";
        default: return "UNKNOWN PARTITION EDIT ERROR.";
    }
}
static bool commit_preview(size_t disk, const uint8_t sector[512]) {
    const xa_block_device_t *dev = xa_ata_get_block(disk);
    if (dev == NULL || !disk_write_allowed(disk)) return false;
    xa_mbr_edit_result_t r = xa_mbr_commit(dev, sector);
    if (r != XA_MBR_EDIT_OK) {
        (void)xa_ata_arm_write(disk, false);
        terminal_write(edit_error(r)); terminal_newline();
        return false;
    }
    invalidate_partition_cache();
    terminal_write("MBR UPDATE COMMITTED AND READ-BACK VERIFIED.\n");
    return true;
}

struct disk_rows_ctx { size_t count; };
static void disk_list_row(size_t index, void *context) {
    (void)context; xa_ata_info_t info;
    if (!xa_ata_get_info(index, &info)) { terminal_write("DISK "); terminal_write_u64(index); terminal_write(": NOT PRESENT\n"); return; }
    terminal_write("DISK "); terminal_write_u64(index); terminal_write("  "); terminal_write(info.model);
    terminal_write("\n  SECTORS: "); terminal_write_u64(info.sector_count);
    terminal_write("  WRITE: "); terminal_write(info.write_armed ? "ARMED" : "LOCKED / READ-ONLY");
    terminal_newline();
}
static void disk_list(void) {
    struct disk_rows_ctx ctx = {XA_ATA_MAX_DEVICES};
    pager("DISK INVENTORY", ctx.count, disk_list_row, &ctx);
}
static void part_row(size_t index, void *context) {
    (void)context;
    if (index >= part_cache_count) return;
    const xa_partition_t *p = &part_cache[index];
    terminal_write("PART "); terminal_write_u64(index); terminal_write("  START ");
    terminal_write_u64(p->first_lba); terminal_write("  SECTORS ");
    terminal_write_u64(p->sector_count); terminal_write("  TYPE "); print_hex8(p->mbr_type);
    terminal_write("  "); print_mib(p->sector_count); terminal_newline();
}
static void disk_partitions(size_t disk) {
    if (!load_partitions(disk)) { terminal_write("PARTITION SCAN FAILED OR DISK UNAVAILABLE.\n"); return; }
    terminal_write(part_table == XA_PARTITION_GPT ? "GPT PARTITIONS (READ-ONLY)\n" : "MBR PARTITIONS\n");
    pager("PARTITION TABLE", part_cache_count, part_row, NULL);
}
struct info_ctx { xa_ata_info_t info; size_t disk; };
static void disk_info_row(size_t index, void *context) {
    struct info_ctx *c = (struct info_ctx *)context;
    switch (index) {
        case 0: terminal_write("DISK INDEX: "); terminal_write_u64(c->disk); break;
        case 1: terminal_write("MODEL: "); terminal_write(c->info.model); break;
        case 2: terminal_write("SERIAL: "); terminal_write(c->info.serial); break;
        case 3: terminal_write("CONTROLLER: "); terminal_write(c->info.io_base == 0x1f0u ? "PRIMARY IDE" : "SECONDARY IDE"); break;
        case 4: terminal_write("CHANNEL / DEVICE: "); terminal_write_u64(c->info.channel); terminal_write(" / "); terminal_write_u64(c->info.unit); break;
        case 5: terminal_write("IO BASE: 0x"); print_hex8((uint8_t)(c->info.io_base >> 8)); print_hex8((uint8_t)c->info.io_base); break;
        case 6: terminal_write("CAPACITY: "); print_mib(c->info.sector_count); break;
        case 7: terminal_write("SECTORS: "); terminal_write_u64(c->info.sector_count); break;
        case 8: terminal_write("ADDRESSING: "); terminal_write(c->info.lba28 ? "LBA28" : "UNSUPPORTED"); break;
        case 9: terminal_write("FLUSH CACHE: "); terminal_write(c->info.flush_cache_supported ? "SUPPORTED" : "NOT REPORTED"); break;
        case 10: terminal_write("WRITE MODE: "); terminal_write(c->info.write_armed ? "ARMED" : "LOCKED / READ-ONLY"); break;
        default: break;
    }
    terminal_newline();
}
static void disk_info(size_t disk) {
    struct info_ctx ctx; ctx.disk = disk;
    if (!xa_ata_get_info(disk, &ctx.info)) { terminal_write("DISK NOT PRESENT.\n"); return; }
    pager("DISK INFORMATION", 11u, disk_info_row, &ctx);
}
static void disk_status_row(size_t index, void *context) {
    struct info_ctx *c = (struct info_ctx *)context;
    switch (index) {
        case 0: terminal_write("LAST ATA STATUS: 0x"); print_hex8(c->info.last_status); break;
        case 1: terminal_write("LAST ATA ERROR : 0x"); print_hex8(c->info.last_error); break;
        case 2: terminal_write("LAST LBA       : "); terminal_write_u64(c->info.last_lba); break;
        case 3: terminal_write("READ ERRORS    : "); terminal_write_u64(c->info.read_errors); break;
        case 4: terminal_write("WRITE ERRORS   : "); terminal_write_u64(c->info.write_errors); break;
        case 5: terminal_write("TIMEOUT ERRORS : "); terminal_write_u64(c->info.timeout_errors); break;
        case 6: terminal_write("WRITE ARM      : "); terminal_write(c->info.write_armed ? "ENABLED" : "DISABLED"); break;
        case 7: terminal_write("DEVICE         : "); terminal_write(c->info.present ? "PRESENT" : "ABSENT"); break;
        case 8: terminal_write("RESET ATTEMPTS : "); terminal_write_u64(c->info.reset_attempts); break;
        case 9: terminal_write("RESET SUCCESS  : "); terminal_write_u64(c->info.reset_successes); break;
        default: break;
    }
    terminal_newline();
}
static void disk_status(size_t disk) {
    struct info_ctx ctx; ctx.disk = disk;
    if (!xa_ata_get_info(disk, &ctx.info)) { terminal_write("DISK NOT PRESENT.\n"); return; }
    pager("DISK STATUS", 10u, disk_status_row, &ctx);
}

struct fdisk_ctx { size_t disk; xa_ata_info_t info; size_t count; xa_partition_t parts[XA_PARTITION_MAX_RESULTS]; };
static void fdisk_render_free_ranges(const struct fdisk_ctx *ctx) {
    uint64_t cursor = MIB_SECTORS;
    bool printed = false;
    for (size_t pass = 0u; pass <= ctx->count; ++pass) {
        uint64_t nearest_start = UINT64_MAX;
        uint64_t nearest_end = 0u;
        bool occupied = false;
        uint64_t occupied_end = 0u;
        for (size_t i = 0u; i < ctx->count; ++i) {
            uint64_t start = ctx->parts[i].first_lba;
            uint64_t end = start + ctx->parts[i].sector_count;
            if (start <= cursor && cursor < end) {
                occupied = true;
                occupied_end = end;
                break;
            }
            if (start > cursor && start < nearest_start) {
                nearest_start = start;
                nearest_end = end;
            }
        }
        if (occupied) {
            uint64_t next_cursor;
            if (!align_mib_sectors(occupied_end, &next_cursor) || next_cursor <= cursor) break;
            cursor = next_cursor;
            continue;
        }
        if (nearest_start == UINT64_MAX) {
            if (cursor < ctx->info.sector_count) {
                terminal_write("FREE: LBA "); terminal_write_u64(cursor);
                terminal_write(" .. "); terminal_write_u64(ctx->info.sector_count - 1u);
                terminal_newline(); printed = true;
            }
            break;
        }
        if (nearest_start > cursor) {
            terminal_write("FREE: LBA "); terminal_write_u64(cursor);
            terminal_write(" .. "); terminal_write_u64(nearest_start - 1u);
            terminal_newline(); printed = true;
        }
        uint64_t next_cursor;
        if (!align_mib_sectors(nearest_end, &next_cursor) || next_cursor <= cursor) break;
        cursor = next_cursor;
    }
    if (!printed) terminal_write("NO UNALLOCATED ALIGNED SPACE REPORTED.\n");
}
static void fdisk_render_page(struct fdisk_ctx *ctx, size_t page) {
    terminal_clear(); terminal_write("XA-DOS FDISK / MBR PARTITION MANAGER\nPAGE ");
    terminal_write_u64(page + 1u); terminal_write(" / 3\n----------------------------------------\n");
    if (page == 0u) {
        terminal_write("DISK: "); terminal_write_u64(ctx->disk); terminal_newline();
        terminal_write("MODEL: "); terminal_write(ctx->info.model); terminal_newline();
        terminal_write("SERIAL: "); terminal_write(ctx->info.serial); terminal_newline();
        terminal_write("CAPACITY: "); print_mib(ctx->info.sector_count); terminal_newline();
        terminal_write("SECTORS: "); terminal_write_u64(ctx->info.sector_count); terminal_newline();
        terminal_write("PARTITION TABLE: ");
        terminal_write(part_table == XA_PARTITION_GPT ? "GPT (READ-ONLY)" : (part_table == XA_PARTITION_MBR ? "MBR" : "EMPTY / UNINITIALIZED")); terminal_newline();
        terminal_write("WRITE: "); terminal_write(ctx->info.write_armed ? "ARMED" : "LOCKED / READ-ONLY"); terminal_newline();
        terminal_write("ALIGNMENT: 2048 SECTORS (1 MIB)\n");
        terminal_write("GPT EDITING: DISABLED\n");
    } else if (page == 1u) {
        terminal_write("PARTITION ENTRIES\n");
        if (ctx->count == 0u) terminal_write("(NO PARTITIONS)\n");
        for (size_t i = 0; i < ctx->count; ++i) {
            terminal_write("#"); terminal_write_u64(i); terminal_write(" START "); terminal_write_u64(ctx->parts[i].first_lba);
            terminal_write(" COUNT "); terminal_write_u64(ctx->parts[i].sector_count);
            terminal_write(" TYPE "); print_hex8(ctx->parts[i].mbr_type); terminal_newline();
        }
        if (part_table == XA_PARTITION_GPT) terminal_write("GPT PARTITION EDITING IS DISABLED.\n");
    } else {
        terminal_write("UNALLOCATED SPACE (1 MIB ALIGNMENT)\n");
        if (part_table == XA_PARTITION_GPT) terminal_write("GPT LAYOUT IS READ-ONLY; GAP ESTIMATE NOT USED FOR EDITING.\n");
        else fdisk_render_free_ranges(ctx);
    }
    terminal_newline(); terminal_write("PGUP: PREV  PGDN: NEXT  ESC: EXIT\n");
}
static void fdisk_show(size_t disk) {
    struct fdisk_ctx ctx; ctx.disk = disk;
    if (!xa_ata_get_info(disk, &ctx.info) || !load_partitions(disk)) { terminal_write("DISK OR PARTITION TABLE UNAVAILABLE.\n"); return; }
    ctx.count = part_cache_count;
    for (size_t i = 0; i < ctx.count && i < XA_PARTITION_MAX_RESULTS; ++i) ctx.parts[i] = part_cache[i];
    size_t page = 0u;
    for (;;) {
        fdisk_render_page(&ctx, page);
        int key = keyboard_getchar();
        if (key == 27) { terminal_clear(); return; }
        if (key == XA_KEY_PAGEUP) { if (page) --page; else speaker_beep_ms(35u); }
        else if (key == XA_KEY_PAGEDOWN) { if (page < 2u) ++page; else speaker_beep_ms(35u); }
    }
}
static bool parse_fdisk_edit_error(xa_mbr_edit_result_t r) {
    terminal_write(edit_error(r)); terminal_newline(); return false;
}
static void fdisk_init(size_t disk) {
    const xa_block_device_t *dev = xa_ata_get_block(disk); uint8_t proposed[512];
    if (dev == NULL || !disk_write_allowed(disk)) return;
    xa_mbr_edit_result_t r = xa_mbr_plan_init(dev, proposed);
    if (r != XA_MBR_EDIT_OK) { (void)parse_fdisk_edit_error(r); return; }
    terminal_write("FDISK PREVIEW: INITIALIZE MBR\nDISK: "); terminal_write_u64(disk);
    terminal_write("\nWRITE: LBA 0 ONLY\nPRESERVE: BOOT CODE / DISK SIGNATURE AREA\nCLEAR: FOUR PARTITION ENTRY SLOTS\n");
    if (confirm_preview()) (void)commit_preview(disk, proposed);
}
static void fdisk_create(size_t disk, uint8_t type, uint32_t size_mib) {
    const xa_block_device_t *dev = xa_ata_get_block(disk); uint8_t proposed[512]; xa_partition_t part;
    if (dev == NULL || !disk_write_allowed(disk)) return;
    xa_mbr_edit_result_t r = xa_mbr_plan_create(dev, type, size_mib, proposed, &part);
    if (r != XA_MBR_EDIT_OK) { (void)parse_fdisk_edit_error(r); return; }
    terminal_write("FDISK PREVIEW: CREATE PRIMARY PARTITION\nDISK: "); terminal_write_u64(disk);
    terminal_write("\nTYPE: 0x"); print_hex8(type); terminal_write("\nSTART LBA: "); terminal_write_u64(part.first_lba);
    terminal_write("\nSECTORS: "); terminal_write_u64(part.sector_count); terminal_write("\nSIZE: "); print_mib(part.sector_count);
    terminal_write("\nALIGNMENT: 1 MIB\nDATA: EXISTING PARTITION CONTENTS ARE NOT MOVED\n");
    if (confirm_preview()) (void)commit_preview(disk, proposed);
}
static void fdisk_delete(size_t disk, size_t index) {
    const xa_block_device_t *dev = xa_ata_get_block(disk); uint8_t proposed[512]; xa_partition_t part;
    if (dev == NULL || !disk_write_allowed(disk)) return;
    xa_mbr_edit_result_t r = xa_mbr_plan_delete(dev, index, proposed, &part);
    if (r != XA_MBR_EDIT_OK) { (void)parse_fdisk_edit_error(r); return; }
    terminal_write("FDISK PREVIEW: DELETE PARTITION ENTRY\nPARTITION: "); terminal_write_u64(index);
    terminal_write("\nSTART LBA: "); terminal_write_u64(part.first_lba); terminal_write("\nSECTORS: "); terminal_write_u64(part.sector_count);
    terminal_write("\nWARNING: PARTITION DATA IS NOT ERASED, BUT THE PARTITION ENTRY WILL BE REMOVED.\n");
    if (confirm_preview()) (void)commit_preview(disk, proposed);
}
static void fdisk_type(size_t disk, size_t index, uint8_t type) {
    const xa_block_device_t *dev = xa_ata_get_block(disk); uint8_t proposed[512], old_type = 0u;
    if (dev == NULL || !disk_write_allowed(disk)) return;
    xa_mbr_edit_result_t r = xa_mbr_plan_set_type(dev, index, type, proposed, &old_type);
    if (r != XA_MBR_EDIT_OK) { (void)parse_fdisk_edit_error(r); return; }
    terminal_write("FDISK PREVIEW: CHANGE PARTITION TYPE\nPARTITION: "); terminal_write_u64(index);
    terminal_write("\nOLD TYPE: 0x"); print_hex8(old_type); terminal_write("\nNEW TYPE: 0x"); print_hex8(type); terminal_write("\n");
    if (confirm_preview()) (void)commit_preview(disk, proposed);
}
static void fdisk_command(char *args) {
    char *sub = word(&args);
    if (sub == NULL) { size_t disk = 0u; fdisk_show(disk); return; }
    if (eq_ci(sub, "init")) {
        size_t disk; if (!parse_index(word(&args), &disk) || word(&args) != NULL) { terminal_write("USAGE: FDISK INIT DISK\n"); return; }
        fdisk_init(disk); return;
    }
    if (eq_ci(sub, "create")) {
        size_t disk; uint8_t type; uint32_t size;
        if (!parse_index(word(&args), &disk) || !parse_hex8(word(&args), &type) ||
            !parse_u32(word(&args), &size) || word(&args) != NULL) { terminal_write("USAGE: FDISK CREATE DISK TYPE_HEX SIZE_MIB\nEXAMPLE: FDISK CREATE 0 0C 256\n"); return; }
        fdisk_create(disk, type, size); return;
    }
    if (eq_ci(sub, "delete")) {
        size_t disk, part; if (!parse_index(word(&args), &disk) || !parse_index(word(&args), &part) || word(&args) != NULL) { terminal_write("USAGE: FDISK DELETE DISK PARTITION_INDEX\n"); return; }
        fdisk_delete(disk, part); return;
    }
    if (eq_ci(sub, "type")) {
        size_t disk, part; uint8_t type;
        if (!parse_index(word(&args), &disk) || !parse_index(word(&args), &part) || !parse_hex8(word(&args), &type) || word(&args) != NULL) { terminal_write("USAGE: FDISK TYPE DISK PARTITION_INDEX TYPE_HEX\n"); return; }
        fdisk_type(disk, part, type); return;
    }
    size_t disk;
    if (!parse_index(sub, &disk) || word(&args) != NULL) { terminal_write("USAGE: FDISK [DISK] | INIT DISK | CREATE DISK TYPE SIZE_MIB | DELETE DISK PART | TYPE DISK PART TYPE\n"); return; }
    fdisk_show(disk);
}

static bool mount_partition(size_t disk, size_t partition) {
    pfs_mounted = false; mounted_disk = (size_t)-1; mounted_partition = (size_t)-1;
    const xa_block_device_t *parent = xa_ata_get_block(disk);
    if (parent == NULL || (cache_disk != (int)disk && !load_partitions(disk))) return false;
    if (partition >= part_cache_count || partition >= XA_PARTITION_MAX_RESULTS) return false;
    if (!xa_block_slice_init(&pfs_slice, &pfs_view, parent, &part_cache[partition])) return false;
    if (!xa_pfs_mount(&pfs, &pfs_view)) return false;
    pfs_mounted = true; mounted_disk = disk; mounted_partition = partition; return true;
}
static xa_pfs_dirent_t pfs_entries_cache[XA_PFS_MAX_FILES];
static size_t pfs_entries_count;
typedef struct {
    const char *name;
    uint64_t size;
} pfs_cat_context_t;
static void pfs_render_cat_row(size_t line, void *context);
static void pfs_render_list_row(size_t index, void *context) {
    (void)context;
    if (index >= pfs_entries_count) return;
    terminal_write(pfs_entries_cache[index].name); terminal_write("  ");
    terminal_write_u64(pfs_entries_cache[index].size_bytes); terminal_write(" BYTES\n");
}
static void pfs_list_cached(void) {
    if (!pfs_mounted) { terminal_write("NO PERSISTENT VOLUME MOUNTED.\n"); return; }
    pfs_entries_count = xa_pfs_list(&pfs, pfs_entries_cache, XA_PFS_MAX_FILES);
    pager("XAPFS FILE LIST", pfs_entries_count, pfs_render_list_row, NULL);
}
static void pfs_cat(const char *name) {
    if (!pfs_mounted || name == NULL) { terminal_write("USAGE: PFS CAT NAME (MOUNT A VOLUME FIRST)\n"); return; }
    if (!xa_pfs_verify_file(&pfs, name)) { terminal_write("READ ERROR: FILE CHECKSUM / METADATA INVALID.\n"); return; }
    xa_pfs_dirent_t entries[XA_PFS_MAX_FILES]; size_t count = xa_pfs_list(&pfs, entries, XA_PFS_MAX_FILES); uint64_t size = 0u;
    for (size_t i = 0; i < count && i < XA_PFS_MAX_FILES; ++i) if (eq_ci(entries[i].name, name)) { size = entries[i].size_bytes; break; }
    if (size == 0u) { terminal_write("FILE NOT FOUND OR EMPTY.\n"); return; }
    /* 8 fixed-width lines per screen; each line shows a 64-byte block. */
    static pfs_cat_context_t ctx;
    ctx.name = name;
    ctx.size = size;
    pager("XAPFS FILE VIEW", (size_t)((size + 63u) / 64u), pfs_render_cat_row, &ctx);
}
static void pfs_render_cat_row(size_t line, void *context) {
    pfs_cat_context_t *ctx = (pfs_cat_context_t *)context;
    uint8_t data[64]; size_t got = 0u; uint64_t offset = (uint64_t)line * sizeof(data);
    if (!xa_pfs_read_range(&pfs, ctx->name, offset, data, sizeof(data), &got)) { terminal_write("READ ERROR\n"); return; }
    terminal_write_u64(offset); terminal_write("  ");
    for (size_t i = 0; i < got; ++i) { uint8_t c = data[i]; terminal_putc((c >= 32u && c <= 126u) || c == '\n' || c == '\r' || c == '\t' ? (char)c : '.'); }
    terminal_newline();
}

static void pfs_info(void) {
    xa_pfs_info_t info;
    if (!pfs_mounted || !xa_pfs_get_info(&pfs, &info)) { terminal_write("NO VOLUME MOUNTED.\n"); return; }
    terminal_write("XAPFS VERSION 1 (FLAT FILE TABLE)\nMOUNT SOURCE: DISK ");
    terminal_write_u64(mounted_disk); terminal_write(" / PARTITION ");
    terminal_write_u64(mounted_partition);
    terminal_write("\nGENERATION: "); terminal_write_u64(info.generation);
    terminal_write("\nFILES: "); terminal_write_u64(info.file_count);
    terminal_write("\nVOLUME SIZE: "); print_mib(info.volume_sectors);
    terminal_write("\nDATA SECTORS USED: "); terminal_write_u64(info.used_sectors);
    terminal_write("\nDATA SECTORS FREE: "); terminal_write_u64(info.free_sectors);
    terminal_write("\nWRITE MODE: "); terminal_write(info.read_only ? "READ-ONLY" : "ENABLED"); terminal_newline();
}
static void pfs_space(void) {
    xa_pfs_info_t info;
    if (!pfs_mounted || !xa_pfs_get_info(&pfs, &info)) { terminal_write("NO VOLUME MOUNTED.\n"); return; }
    terminal_write("XAPFS SPACE\nUSED: "); print_mib(info.used_sectors);
    terminal_write("\nFREE: "); print_mib(info.free_sectors);
    terminal_write("\nTOTAL DATA AREA: "); print_mib(info.data_sectors); terminal_newline();
}
static void pfs_check(void) {
    if (!pfs_mounted) { terminal_write("NO VOLUME MOUNTED.\n"); return; }
    xa_pfs_check_report_t report;
    bool ok = xa_pfs_check(&pfs, &report);
    terminal_write("XAPFS CHECK (READ-ONLY)\nMETADATA: "); terminal_write(report.metadata_valid ? "VALID" : "INVALID");
    terminal_write("\nFILES CHECKED: "); terminal_write_u64(report.files_checked);
    terminal_write("\nFILES FAILED: "); terminal_write_u64(report.files_failed);
    terminal_write("\nRESULT: "); terminal_write(ok ? "CLEAN" : "ERRORS FOUND"); terminal_newline();
}
static void pfs_verify(const char *name) {
    if (!pfs_mounted || name == NULL) { terminal_write("USAGE: PFS VERIFY NAME\n"); return; }
    terminal_write("FILE "); terminal_write(name); terminal_write(": ");
    terminal_write(xa_pfs_verify_file(&pfs, name) ? "CRC32 OK\n" : "VERIFY FAILED\n");
}

static void pfs_force_readonly_if_unmounted(void) {
    if (pfs_mounted && !pfs.mounted && mounted_disk < XA_ATA_MAX_DEVICES) {
        (void)xa_ata_arm_write(mounted_disk, false);
        pfs_mounted = false;
        mounted_disk = (size_t)-1;
        mounted_partition = (size_t)-1;
        terminal_write("UNCERTAIN STORAGE COMMIT: VOLUME OFFLINE AND DISK WRITE-PROTECTED.\n");
    }
}

bool xa_shell_storage_command(const char *command, char *arguments) {
    if (command == NULL || arguments == NULL) return false;
    if (eq_ci(command, "fdisk")) { fdisk_command(arguments); return true; }
    if (eq_ci(command, "disk")) {
        char *sub = word(&arguments);
        if (sub == NULL) { terminal_write("USAGE: DISK PROBE|LIST|INFO N|STATUS N|PARTITIONS N|VERIFY N|ARM-WRITE N CONFIRM-WRITES|DISARM-WRITE N\n"); return true; }
        if (eq_ci(sub, "probe")) { pfs_mounted = false; mounted_disk = (size_t)-1; size_t n = xa_ata_probe(); invalidate_partition_cache(); terminal_write("ATA PROBE COMPLETE. DEVICES: "); terminal_write_u64(n); terminal_newline(); disk_list(); return true; }
        if (eq_ci(sub, "list")) { disk_list(); return true; }
        if (eq_ci(sub, "partitions") || eq_ci(sub, "info") || eq_ci(sub, "status") || eq_ci(sub, "verify") || eq_ci(sub, "disarm-write")) {
            size_t id; if (!parse_index(word(&arguments), &id) || word(&arguments) != NULL) {
                if (eq_ci(sub, "arm-write")) terminal_write("USAGE: DISK ARM-WRITE N CONFIRM-WRITES\n");
                else terminal_write("USAGE: DISK SUBCOMMAND N\n"); return true;
            }
            if (eq_ci(sub, "partitions")) disk_partitions(id);
            else if (eq_ci(sub, "info")) disk_info(id);
            else if (eq_ci(sub, "status")) disk_status(id);
            else if (eq_ci(sub, "verify")) {
                uint64_t failed = UINT64_MAX; xa_ata_info_t verify_info;
                terminal_write("READ-ONLY ATA READ VERIFY: DISK "); terminal_write_u64(id);
                if (xa_ata_get_info(id, &verify_info)) { terminal_write("  SECTORS: "); terminal_write_u64(verify_info.sector_count); }
                terminal_write("\nTHIS COMMAND DOES NOT WRITE USER DATA.\n");
                if (xa_ata_verify(id, &failed)) terminal_write("VERIFY COMPLETE: NO ATA ERROR REPORTED.\n");
                else { terminal_write("VERIFY FAILED NEAR LBA "); terminal_write_u64(failed); terminal_newline(); }
            } else { if (xa_ata_arm_write(id, false)) terminal_write("DISK WRITE-PROTECT RE-ENABLED.\n"); else terminal_write("DISK NOT FOUND.\n"); if (pfs_mounted && mounted_disk == id) { pfs_mounted = false; mounted_disk = (size_t)-1; terminal_write("VOLUME UNMOUNTED DUE TO DISK DISARM.\n"); } }
            return true;
        }
        if (eq_ci(sub, "arm-write")) {
            size_t id;
            if (!parse_index(word(&arguments), &id) || !eq_ci(word(&arguments), "confirm-writes") || word(&arguments) != NULL) { terminal_write("USAGE: DISK ARM-WRITE N CONFIRM-WRITES\n"); return true; }
            xa_ata_info_t arm_info;
            if (!xa_ata_get_info(id, &arm_info)) {
                terminal_write("WRITE ARM REFUSED: DISK NOT PROBED OR NOT PRESENT. RUN DISK PROBE FIRST.\n");
            } else if (!arm_info.flush_cache_supported) {
                terminal_write("WRITE ARM REFUSED: ATA IDENTIFY DOES NOT REPORT FLUSH CACHE SUPPORT.\n");
                terminal_write("DEVICE REMAINS READ-ONLY; NO WRITE COMMAND WAS ISSUED.\n");
            } else if (xa_ata_arm_write(id, true)) {
                terminal_write("WARNING: DISK WRITES ARMED. EACH PARTITION CHANGE STILL REQUIRES PREVIEW AND Y/N.\n");
            } else {
                terminal_write("WRITE ARM REFUSED: DEVICE STATE CHANGED OR DEVICE IS UNAVAILABLE.\n");
            }
            return true;
        }
        terminal_write("UNKNOWN DISK SUBCOMMAND.\n"); return true;
    }
    if (eq_ci(command, "pfs")) {
        char *sub = word(&arguments); if (sub == NULL) { terminal_write("USAGE: PFS INFO|SPACE|CHECK|VERIFY|FORMAT|MOUNT|UNMOUNT|LS|CAT|WRITE|RM|RENAME ...\n"); return true; }
        if (eq_ci(sub, "info")) { pfs_info(); return true; }
        if (eq_ci(sub, "install")) {
            char *app = word(&arguments);
            if (app == NULL || word(&arguments) != NULL || !eq_ci(app, "pacman")) {
                terminal_write("USAGE: PFS INSTALL PACMAN\n"); return true;
            }
            /* Never ask for confirmation or imply a target exists unless a writable XAPFS is mounted. */
            if (!pfs_mounted || !pfs.mounted || pfs_view.read_only || pfs_view.write == NULL ||
                mounted_disk >= XA_ATA_MAX_DEVICES || mounted_partition >= XA_PARTITION_MAX_RESULTS) {
                terminal_write("INSTALL REFUSED: NO WRITABLE XAPFS VOLUME IS MOUNTED.\n");
                terminal_write("PROBE DISK, PREPARE/FORMAT XAPFS, ARM WRITES, THEN PFS MOUNT.\n");
                return true;
            }
            terminal_write("INSTALL PREVIEW: PACMAN.XAE -> CURRENT XAPFS VOLUME\nEXISTING PACMAN.XAE WILL BE REPLACED.\n");
            if (!confirm_preview()) return true;
            if (xa_exec_install_pacman()) terminal_write("PACMAN.XAE INSTALLED TO PERSISTENT XAPFS. RUN PACMAN.XAE TO START.\n");
            else terminal_write("INSTALL FAILED: STORAGE WRITE/VERIFY FAILED; CHECK DISK STATUS AND PFS CHECK.\n");
            return true;
        }
        if (eq_ci(sub, "space")) { pfs_space(); return true; }
        if (eq_ci(sub, "check")) { pfs_check(); return true; }
        if (eq_ci(sub, "verify")) { char *name = word(&arguments); if (name == NULL || word(&arguments) != NULL) terminal_write("USAGE: PFS VERIFY NAME\n"); else pfs_verify(name); return true; }
        if (eq_ci(sub, "format")) {
            size_t disk, part; if (!parse_index(word(&arguments), &disk) || !parse_index(word(&arguments), &part) || !eq_ci(word(&arguments), "format-xapfs") || word(&arguments) != NULL) { terminal_write("USAGE: PFS FORMAT DISK PARTITION FORMAT-XAPFS\n"); return true; }
            if (pfs_mounted && mounted_disk == disk) { terminal_write("UNMOUNT THE CURRENT VOLUME FIRST.\n"); return true; }
            if (cache_disk != (int)disk && !load_partitions(disk)) { terminal_write("PARTITION SCAN FAILED.\n"); return true; }
            const xa_block_device_t *parent = xa_ata_get_block(disk);
            if (parent == NULL || part >= part_cache_count || !xa_block_slice_init(&pfs_slice, &pfs_view, parent, &part_cache[part])) { terminal_write("INVALID DISK / PARTITION.\n"); return true; }
            terminal_write("FORMAT PREVIEW: XAPFS V1 ON DISK "); terminal_write_u64(disk); terminal_write(" PARTITION "); terminal_write_u64(part);
            terminal_write("\nALL EXISTING DATA IN THIS PARTITION WILL BE LOST.\nTYPE FORMAT-XAPFS WAS PROVIDED; FINAL Y/N CONFIRMATION REQUIRED.\n");
            if (!confirm_preview()) return true;
            pfs_mounted = false;
            if (!xa_pfs_format(&pfs_view)) { (void)xa_ata_arm_write(disk, false); terminal_write("FORMAT FAILED. DISK RETURNED TO READ-ONLY MODE; CHECK STATUS BEFORE RETRYING.\n"); }
            else terminal_write("XAPFS V1 FORMAT COMPLETE. MOUNT THE VOLUME TO USE IT.\n");
            return true;
        }
        if (eq_ci(sub, "mount")) { size_t d, p; if (!parse_index(word(&arguments), &d) || !parse_index(word(&arguments), &p) || word(&arguments) != NULL) { terminal_write("USAGE: PFS MOUNT DISK PARTITION\n"); return true; } terminal_write(mount_partition(d,p) ? "XAPFS VOLUME MOUNTED.\n" : "MOUNT FAILED: INVALID OR UNFORMATTED VOLUME.\n"); return true; }
        if (eq_ci(sub, "unmount")) { pfs_mounted = false; mounted_disk = (size_t)-1; mounted_partition = (size_t)-1; terminal_write("PERSISTENT VOLUME UNMOUNTED.\n"); return true; }
        if (eq_ci(sub, "ls")) { pfs_list_cached(); return true; }
        if (eq_ci(sub, "cat")) { pfs_cat(word(&arguments)); return true; }
        if (eq_ci(sub, "write")) { char *name = word(&arguments); if (name == NULL || arguments[0] == '\0') { terminal_write("USAGE: PFS WRITE NAME TEXT\n"); return true; } size_t len = 0u; while (arguments[len]) ++len; terminal_write("WRITE PREVIEW: "); terminal_write(name); terminal_write(" (BYTES: "); terminal_write_u64(len); terminal_write(")\n"); if (!confirm_preview()) return true; if (xa_pfs_write(&pfs, name, arguments, len)) terminal_write("WRITE OK.\n"); else { terminal_write("WRITE FAILED: CHECK MOUNT, WRITE PROTECTION, NAME, OR SPACE.\n"); if (pfs_mounted && mounted_disk < XA_ATA_MAX_DEVICES) { const xa_block_device_t *dev = xa_ata_get_block(mounted_disk); if (dev == NULL || dev->read_only || !pfs.mounted) { (void)xa_ata_arm_write(mounted_disk, false); pfs_mounted = false; mounted_disk = (size_t)-1; terminal_write("VOLUME FORCED OFFLINE; DISK WRITE-PROTECTED. RUN DISK PROBE AND REMOUNT.\n"); } } } return true; }
        if (eq_ci(sub, "rm")) {
            char *name = word(&arguments);
            if (name == NULL || word(&arguments) != NULL) { terminal_write("USAGE: PFS RM NAME\n"); return true; }
            terminal_write("REMOVE PREVIEW: "); terminal_write(name); terminal_write("\nFILE DATA WILL BECOME UNREFERENCED; NO OTHER FILE IS SELECTED.\n");
            if (!confirm_preview()) return true;
            if (xa_pfs_remove(&pfs, name)) terminal_write("FILE REMOVED.\n");
            else { terminal_write("REMOVE FAILED.\n"); pfs_force_readonly_if_unmounted(); }
            return true;
        }
        if (eq_ci(sub, "rename")) {
            char *old = word(&arguments), *newn = word(&arguments);
            if (old == NULL || newn == NULL || word(&arguments) != NULL) { terminal_write("USAGE: PFS RENAME OLD_NAME NEW_NAME\n"); return true; }
            terminal_write("RENAME PREVIEW: "); terminal_write(old); terminal_write(" -> "); terminal_write(newn); terminal_newline();
            if (!confirm_preview()) return true;
            if (xa_pfs_rename(&pfs, old, newn)) terminal_write("FILE RENAMED.\n");
            else { terminal_write("RENAME FAILED.\n"); pfs_force_readonly_if_unmounted(); }
            return true;
        }
        terminal_write("UNKNOWN PFS SUBCOMMAND.\n"); return true;
    }
    return false;
}

bool xa_storage_download_ready(void) {
    return pfs_mounted && !pfs_view.read_only && pfs_view.write != NULL && pfs_view.read != NULL;
}
bool xa_storage_write_download(const char *name, const void *data, size_t size) {
    if (!xa_storage_download_ready() || name == NULL || data == NULL || size == 0u || size > XA_PFS_MAX_FILE_SIZE) return false;
    if (!xa_pfs_write(&pfs, name, data, size)) {
        if (!pfs.mounted && mounted_disk < XA_ATA_MAX_DEVICES) (void)xa_ata_arm_write(mounted_disk, false);
        if (!pfs.mounted) { pfs_mounted = false; mounted_disk = (size_t)-1; }
        return false;
    }
    if (!xa_pfs_verify_file(&pfs, name)) {
        if (mounted_disk < XA_ATA_MAX_DEVICES) (void)xa_ata_arm_write(mounted_disk, false);
        pfs_mounted = false; mounted_disk = (size_t)-1; return false;
    }
    return true;
}


bool xa_storage_read_program(const char *name, void *buffer, size_t capacity, size_t *size_out) {
    if (!pfs_mounted || !pfs.mounted || name == NULL || buffer == NULL) return false;
    size_t size = 0u;
    if (!xa_pfs_read(&pfs, name, buffer, capacity, &size)) return false;
    if (size_out != NULL) *size_out = size;
    return true;
}
