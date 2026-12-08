# XAPFS V1/V2 — Persistent File Format

XAPFS is an experimental, little-endian, flat persistent filesystem for explicitly selected block-device partitions. It is not FAT, NTFS, or a general-purpose replacement for XARFS.

## Layout

| Relative LBA | Purpose |
|---:|---|
| 0 | Reserved; partition contents outside XAPFS metadata are not touched by the formatter |
| 1 | Superblock A |
| 2 | Superblock B |
| 3–10 | Inode table A (8 sectors) |
| 11–18 | Inode table B (8 sectors) |
| 19 onward | File data extents |

The partition slice supplied to XAPFS makes all LBAs volume-relative. The block layer enforces slice bounds before translating to parent disk LBAs.

## Metadata

Each 512-byte superblock contains magic/version, sector size, volume size, generation, active table ID, table CRC32, data-start LBA, and a CRC32 covering the complete superblock with the CRC field zeroed. Each table contains 64 fixed 64-byte entries. Active entries contain a 40-byte NUL-terminated name, extent LBA, data length, active marker, and file data CRC32.

Mount requires a valid superblock and its referenced table. If both generations are valid, the highest generation wins. Duplicate names, malformed names, zero/oversized files, out-of-range extents, and overlapping extents invalidate a table.

## Update protocol

A file write allocates a new non-overlapping extent, writes file data, writes the inactive metadata table, reads that table back and validates its CRC/structure, writes the alternate superblock with generation+1, then reads back and validates the superblock before changing the in-memory active generation. Old file extents remain available until a committed table no longer references them; no compactor is currently provided.

If a superblock write/readback has an uncertain outcome, the current mount is invalidated. The caller must remount, which re-evaluates both metadata generations. This is intended to preserve the previous committed generation under tested failure injection; it is not a universal guarantee against controller caches, dishonest flush behavior, or physical media failure.

## Limits

- 64 files maximum; 39 ASCII characters per file name.
- 1 MiB maximum file size.
- Flat namespace; no directories or permissions. Dev9 adds rename using the existing metadata format.
- CRC32 detects accidental corruption, not malicious tampering.
- No journal, encryption, authentication, snapshots, or repair tool.


## dev9 operations (v1 layout unchanged)

Dev9 adds `PFS INFO`, `PFS SPACE`, `PFS CHECK`, `PFS VERIFY NAME`, and `PFS RENAME OLD NEW`. These operations use the existing v1 table and do not alter its disk layout. `PFS CHECK` validates metadata extents/names/overlaps and verifies all active file CRC32 values. `PFS RENAME` is a copy-on-write metadata update; `PFS RM` drops metadata and does not erase old data sectors. `PFS LS` and `PFS CAT` use PgUp/PgDn/Esc paged views. PFS mutations show a preview and require confirmation.

Directories are intentionally not part of v1. A future directory-capable format must use a new version and provide an explicit migration/rollback tool; dev9 does not silently reinterpret existing volumes.

## XAPFS V2 — dirty-state and recovery gate

Newly formatted volumes use the `XAPFS2` magic and version 2. Existing V1 volumes remain mountable; this implementation does not silently rewrite V1 metadata during mount. The dual-superblock and dual-table layout above remains in use.

V2 reserves superblock offset 48 for a 32-bit state marker (`CLEAN` or `DIRTY`) and offset 52 for feature flags (currently zero). The state and flags are covered by the existing full-sector superblock CRC32. Before the first mutation of a clean mounted V2 volume, the filesystem commits and reads back a new dirty superblock generation. Subsequent metadata commits preserve dirty state. A dirty volume is mounted with `recovery_required` set and is treated read-only until `PFS CHECK` has validated the metadata and every active file CRC, followed by explicit `PFS RECOVER CONFIRM`.

A clean unmount is recorded only after the storage command has successfully flushed a write-armed PIO ATA device. If flush or metadata commit fails, the shell takes the volume offline and disarms writes; a dirty state is preserved for inspection on the next mount. AHCI devices are read-only in dev13, so the system does not claim to have executed an AHCI cache flush.

V2 improves interruption detection and provides an operator-controlled recovery gate. It is **not** a write-ahead journal, does not automatically repair data, and cannot guarantee correctness against every controller-cache, firmware, or physical-media failure. V1 volumes retain their original format and do not have V2 dirty-state recovery semantics.

In dev13, filename lookup and duplicate-name checks are ASCII case-insensitive, while stored spelling is preserved.
