# XAPFS v1 — Persistent File Format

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
