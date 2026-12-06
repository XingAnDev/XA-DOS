# XA-DOS 1.0.0-dev9 — FDISK and Persistent Storage Safety

## Scope

Dev9 adds a keyboard-driven MBR partition editor and inspection tools around the existing 512-byte block API and legacy IDE ATA PIO backend. It does not add GPT writing, extended/logical partitions, AHCI, NVMe, SCSI, virtio-blk, USB mass storage, or filesystem directories.

XAPFS remains **version 1**. The v1 on-disk layout is unchanged; the new `PFS RENAME`, `PFS INFO`, `PFS SPACE`, `PFS VERIFY`, and `PFS CHECK` operations use the existing fixed inode table and metadata commit protocol. There is no automatic v1-to-v2 migration because no v2 format is introduced in this release.

## Read-only by default

- `DISK PROBE` is explicit. Probing resets every detected ATA disk to read-only and clears its write-arm state.
- No disk is initialized, partitioned, formatted, or mounted automatically.
- GPT protective MBRs are detected but never modified. GPT remains read-only.
- FDISK refuses to edit extended partition types and malformed/overlapping MBR entries.
- Partition mutations are built in a 512-byte preview buffer, shown to the user, and committed only after a `Y` key confirmation. `N` or `Esc` cancels.
- The mounted XAPFS partition cannot be edited until it is unmounted.
- A successful MBR edit writes only LBA 0 and then reads it back for byte-for-byte verification. A failed/uncertain write disarms the disk. A single-sector MBR update is not claimed to be power-fail atomic; back up valuable media before editing.

## Commands

### FDISK

```text
FDISK [DISK]
FDISK INIT DISK
FDISK CREATE DISK TYPE_HEX SIZE_MIB
FDISK DELETE DISK PARTITION_INDEX
FDISK TYPE DISK PARTITION_INDEX TYPE_HEX
```

Examples:

```text
FDISK 0
FDISK INIT 0
FDISK CREATE 0 0C 256
FDISK TYPE 0 0 07
FDISK DELETE 0 0
```

`FDISK` without an argument displays disk 0. The report has three pages: disk overview, partition entries, and unallocated gaps. `PgUp`/`PgDn` changes pages and `Esc` returns to the Shell. Reports are generated from a cached scan; changing pages does not rescan the disk. This keeps the same keyboard-only paging interaction as `HW`; no mouse wheel or mouse driver is required. `DISK LIST/INFO/STATUS/PARTITIONS` and `PFS LS/CAT` use the same PgUp/PgDn/Esc convention.

`FDISK INIT` accepts only a blank sector or an existing valid empty MBR. It preserves bytes 0–445 (boot-code/disk-signature area), clears the four partition-entry slots, and writes the MBR signature. It refuses disks that already contain partitions or a protective GPT entry.

`FDISK CREATE` accepts a two-digit hexadecimal MBR type (optionally prefixed by `0x`) and a size in MiB. The new primary partition starts at a 2048-sector (1 MiB) boundary. Sizes are allocated in whole MiB. The editor supports at most four primary entries and does not create extended/logical partitions. Common type examples include `07` (NTFS/exFAT data type), `0C` (FAT32 LBA), `83` (Linux filesystem), and `EF` (EFI System Partition). These are partition type identifiers only; XA-DOS does not thereby gain support for those filesystems.

`FDISK DELETE` removes only the selected partition table entry; it does not erase the partition's data sectors. `FDISK TYPE` changes only the selected MBR type byte. Both operations show the exact affected entry before confirmation.

### Disk diagnostics and write protection

```text
DISK INFO N
DISK STATUS N
DISK VERIFY N
DISK ARM-WRITE N CONFIRM-WRITES
DISK DISARM-WRITE N
```

- `DISK INFO` pages through model, serial, IDE channel/unit, I/O base, capacity, LBA28, flush-cache capability and write-arm state.
- `DISK STATUS` pages through the last ATA status/error, last LBA, read/write errors, timeout count and bounded soft-reset attempts/successes.
- `DISK VERIFY` uses ATA `READ VERIFY SECTORS` over the full LBA28 range. It does not transfer data to a user buffer and does not intentionally modify sectors. A device that does not implement this command may report an ATA error; that is not proof that every sector is readable through a normal data transfer.
- `DISK ARM-WRITE` requires the exact `CONFIRM-WRITES` token and is refused if IDENTIFY does not report a valid FLUSH CACHE capability bit. All writes are followed by `FLUSH CACHE` and read-back verification where the higher layer requires it.
- `DISK DISARM-WRITE` returns the device to read-only and unmounts a volume on that disk.

The ATA backend uses bounded polling. A hard polling timeout attempts one bounded channel software reset but does not silently retry the failed I/O. Write-command, flush, and read-back failures disarm the device; ambiguous storage state must be reprobed and remounted before further writes.

### XAPFS v1

```text
PFS INFO
PFS SPACE
PFS CHECK
PFS VERIFY NAME
PFS RENAME OLD_NAME NEW_NAME
PFS RM NAME
PFS LS
PFS CAT NAME
```

- `PFS INFO` reports v1 generation, volume size, file count and read/write state.
- `PFS SPACE` reports allocated data sectors and aggregate free data sectors. Aggregate free space may be fragmented.
- `PFS VERIFY` checks one file's stored CRC32.
- `PFS CHECK` validates the in-memory metadata table, file extents, names, overlaps and every active file's CRC32. It is read-only.
- `PFS RENAME` changes only the name in the next copy-on-write metadata table; file data extents are not moved.
- `PFS RM` removes a file's metadata entry; it does not overwrite the old data sectors.
- `PFS LS` and `PFS CAT` use a paged viewer. `PgUp`/`PgDn` moves between pages; `Esc` exits. `PFS CAT` verifies the complete file before displaying it and shows bounded 64-byte rows.
- `PFS WRITE`, `PFS RM`, `PFS RENAME`, and `PFS FORMAT` show a preview and require `Y`; `N`/`Esc` cancels. HTTP download uses the internal bounded staging API and does not invoke an interactive prompt.

## XAPFS consistency model and limitations

XAPFS v1 retains its two superblocks, two 4 KiB metadata tables, monotonically increasing generation numbers, CRC32, copy-on-write metadata commit, read-back checks and remount selection of the newest valid generation. If a metadata commit or read-back becomes uncertain, the mounted filesystem is forced offline. The ATA write path disables further writes after command/flush failure. The user must reprobe, inspect status and remount; no automatic repair or rollback of arbitrary media faults is promised.

`DISK VERIFY` is a device-level command. `PFS CHECK` is a filesystem-level command. Both are read-only, but neither is a substitute for an offline backup. CRC32 detects accidental corruption and is not an authenticity or tamper-proof mechanism.

XAPFS v1 remains flat: maximum 64 files, 39-character ASCII names, maximum 1 MiB per file, no directories, permissions, journaling, snapshots, encryption, or general repair. Directories would require a separately versioned XAPFS v2 design and a tested migration/rollback tool; dev9 does not silently change the v1 disk layout.

## Required live validation

Use only a disposable VMware IDE VMDK. Create a blank MBR disk or attach an empty one, then test: MBR init, create two aligned partitions, type change, delete, format XAPFS, write/rename/remove, full `DISK VERIFY`, `PFS CHECK`, clean unmount, full VM power-off, cold boot, remount and compare file bytes. Repeat with injected read/write failures and with one superblock/table copy corrupted. Do not use a host system disk or any valuable physical drive.
