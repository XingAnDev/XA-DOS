# XA-DOS Block Storage and XAPFS — 1.0.0-dev13

## Status

The dev13 snapshot includes a bounded 512-byte block-device API, read-only MBR/GPT discovery, legacy IDE/PATA ATA PIO, a read-only SATA/AHCI DMA backend, partition slices, and XAPFS V1/V2. This is not a general-purpose disk stack. NVMe, virtio-blk, SCSI, USB mass-storage, GPT writes, and hot-plug are not implemented.

## Legacy ATA PIO backend

`DISK PROBE` must be run after boot before disk numbers are available; it explicitly probes the two legacy IDE channels and their master/slave positions (up to four devices). It uses ATA IDENTIFY and accepts ATA devices advertising LBA28 capacity. IDENTIFY words 83/87 and optional checksum are parsed; the driver selects FLUSH CACHE (`0xE7`) or, if only reported, FLUSH CACHE EXT (`0xEA`) with LBA48 capability. The exposed transfer range remains LBA28. Each device is initially read-only. `DISK ARM-WRITE N CONFIRM-WRITES` is refused unless a supported flush command was reported; there is no force-write bypass. Polling is bounded, command error/timeout recovery uses one software-reset attempt, and failed writes are never replayed automatically. Every successful PIO write ends with a flush command.

Important limits:

- LBA28 limits accessible sectors to the first 2^28 sectors (approximately 128 GiB for 512-byte sectors).
- The ATA PIO backend only accesses legacy primary/secondary IDE command/control ports. SATA/AHCI support is a separate PCI/MMIO/DMA backend described below; NVMe remains unsupported.
- PIO polling is not an interrupt-driven or high-performance storage path.
- Real disk writes have not been validated on physical media. Initial tests must use disposable VM disk images, not the host system disk.

## SATA / AHCI read-only backend

The separate `kernel/storage/ahci.c` driver binds only PCI mass-storage class `01`, subclass `06`, programming interface `01` (AHCI). It validates a 32-bit memory BAR5, maps the AHCI register window, performs the bounded BIOS/OS ownership handoff when advertised, enables memory decoding, and delays PCI Bus Master Enable until per-port DMA structures have been allocated and checked. It examines implemented ports for an active SATA link and ATA device signature, then runs IDENTIFY and exposes the device through the common block API.

Reads use one-sector DMA commands (LBA28 or LBA48) with a four-page per-device command/FIS/table/data allocation. The current block layer is 512-byte-sector only. Command waits are bounded; transfer errors fault the port. If DMA completion or ownership is uncertain, the allocation is deliberately retained rather than freed while hardware may still access it. Repeated `DISK PROBE` does not reinitialize the active HBA or orphan live DMA memory; hot-plug is not implemented.

AHCI is hardware read-only in dev13: the backend exposes no write callback or cache-flush operation, so `DISK ARM-WRITE` and `PFS FORMAT` refuse these devices. An existing XAPFS V1/V2 partition may be inspected/mounted read-only, but cannot be created or changed on AHCI. The host tests cover pure validation predicates, not a live controller. VMware and physical SATA/AHCI validation remain mandatory before enabling writes.

## Partition discovery and slices

MBR/GPT discovery is read-only. The parser checks signatures, table bounds, CRC32 values, partition bounds, and overlap. A partition slice translates volume-relative LBAs into a parent disk's LBAs with range checks; the filesystem never needs to write the partition table or sectors outside the selected slice.

## XAPFS V1/V2 persistent filesystem

XAPFS is a new, small, flat filesystem intended for the early maintenance environment. It is separate from XARFS:

- `OS:\` remains XARFS, a volatile hierarchical RAM filesystem reset on every boot.
- XAPFS is mounted separately through `PFS MOUNT DISK PARTITION`; data on a supported writable disk persists across reboot.
- Up to 64 files, names up to 39 ASCII characters, and a maximum file size of 1 MiB.
- No directories, permissions, symbolic links, defragmentation, or FAT/NTFS compatibility. Dev9 adds rename without changing the v1 on-disk layout.
- Data is allocated copy-on-write. Metadata has two table copies and two superblocks with generation numbers and CRC32. The new table is written and read back before the alternate superblock is committed and verified.
- V1 volumes remain mountable. New formats use V2, which adds a CRC-protected CLEAN/DIRTY state and explicit recovery gate. A dirty V2 volume is read-only until a full `PFS CHECK` succeeds and the user confirms `PFS RECOVER CONFIRM`. This is not a journal or a universal power-loss guarantee.
- If a superblock commit has an uncertain result, the in-memory mount is invalidated and must be remounted to select the valid generation. Mount validates metadata, duplicate names, extent ranges, and overlap before exposing the volume.

The host test suite uses a memory-backed disk and includes interrupted/uncertain commit injection. This gives deterministic parser/commit testing, but does not prove that every real disk honors flush or power-loss semantics.

## Shell workflow

```text
DISK PROBE
DISK LIST
DISK PARTITIONS 0
DISK ARM-WRITE 0 CONFIRM-WRITES
PFS FORMAT 0 0 FORMAT-XAPFS
PFS MOUNT 0 0
PFS WRITE NOTE.TXT XA-DOS persistent test
PFS LS
PFS CAT NOTE.TXT
PFS UNMOUNT
```

`PFS FORMAT` is destructive to the selected partition. Do not run it against a disk containing valuable data. The explicit phrase `FORMAT-XAPFS` is a deliberate confirmation token, not a substitute for selecting the correct disposable disk. `PFS FORMAT` is available only on a write-authorized legacy ATA PIO device; AHCI is read-only. Unknown devices remain untouched; probing is explicit; write mode is not armed at boot.

## Known limitations

- XAPFS is not a mature journaling filesystem and is not claimed to be power-fail-proof on arbitrary controllers/media.
- No filesystem-level encryption, authentication, access control, secure erase, snapshots, or repair utility.
- The bounded HTTP downloader can save a plaintext HTTP response into an already selected, write-armed, writable XAPFS volume (legacy ATA PIO only in dev13). It uses the bounded TCP client exchange; it does not implement HTTPS/TLS, TFTP, redirects, resume, or authenticated downloads. See [`HTTP_DOWNLOAD.md`](HTTP_DOWNLOAD.md).
- The maintainer has reported dev6-E1000 VMware network success, but the exact dev13 HTTP downloader has not yet been validated in VMware. ATA PIO and XAPFS write/recovery behavior still require disposable-VM-disk durability tests.

## Host-side tests

`tests/host/pfs_test.c` uses a fake block device. It tests format/mount, create/read, remount persistence, file CRC validation, read-only refusal, and a simulated uncertain superblock write followed by recovery to the prior committed generation.


## dev13 Disk Manager

See [`FDISK.md`](FDISK.md) for MBR-only partition editing, preview/confirmation flow, PgUp/PgDn paging, disk diagnostics, and XAPFS V1/V2 checks. See [`ATA_RELIABILITY.md`](ATA_RELIABILITY.md) for IDENTIFY parsing, flush-command selection, bounded ATA recovery and write-safety validation. GPT remains read-only. The legacy ATA PIO backend is LBA28; the separate AHCI backend supports bounded read-only DMA access to 512-byte SATA devices. See [`DEV13_DESIGN.md`](DEV13_DESIGN.md) for its limits. `DISK VERIFY` uses ATA READ VERIFY and does not intentionally write sectors; it is not a full host-side sector-by-sector checksum.
