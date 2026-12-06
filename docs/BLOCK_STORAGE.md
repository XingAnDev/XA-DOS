# XA-DOS Block Storage and XAPFS — 1.0.0-dev9

## Status

The dev9 snapshot includes a bounded 512-byte block-device API, read-only MBR/GPT discovery, a legacy ATA PIO backend, partition slices, and the experimental persistent XAPFS v1 filesystem. This is not a general-purpose disk stack. No AHCI, NVMe, virtio-blk, SCSI, USB mass-storage, SATA AHCI, or hot-plug driver is included.

## Legacy ATA PIO backend

`DISK PROBE` must be run after boot before disk numbers are available; it explicitly probes the two legacy IDE channels and their master/slave positions (up to four devices). It uses ATA IDENTIFY and accepts ATA devices advertising LBA28 capacity. Each device is initially read-only. `DISK ARM-WRITE N CONFIRM-WRITES` is refused if the device was not probed or ATA IDENTIFY does not report FLUSH CACHE support; there is no unsafe force-write bypass. Reads/writes use bounded polling and the device's sector count; writes require the separate `disk arm-write N CONFIRM-WRITES` action and finish with ATA FLUSH CACHE.

Important limits:

- LBA28 limits accessible sectors to the first 2^28 sectors (approximately 128 GiB for 512-byte sectors).
- Only legacy primary/secondary IDE command/control ports are supported. A modern AHCI or NVMe controller will not become usable merely because PCI lists it as a storage controller.
- PIO polling is not an interrupt-driven or high-performance storage path.
- Real disk writes have not been validated on physical media. Initial tests must use disposable VM disk images, not the host system disk.

## Partition discovery and slices

MBR/GPT discovery is read-only. The parser checks signatures, table bounds, CRC32 values, partition bounds, and overlap. A partition slice translates volume-relative LBAs into a parent disk's LBAs with range checks; the filesystem never needs to write the partition table or sectors outside the selected slice.

## XAPFS v1 persistent filesystem

XAPFS is a new, small, flat filesystem intended for the early maintenance environment. It is separate from XARFS:

- `OS:\` remains XARFS, a volatile hierarchical RAM filesystem reset on every boot.
- XAPFS is mounted separately through `PFS MOUNT DISK PARTITION`; data on a supported writable disk persists across reboot.
- Up to 64 files, names up to 39 ASCII characters, and a maximum file size of 1 MiB.
- No directories, permissions, symbolic links, defragmentation, or FAT/NTFS compatibility. Dev9 adds rename without changing the v1 on-disk layout.
- Data is allocated copy-on-write. Metadata has two table copies and two superblocks with generation numbers and CRC32. The new table is written and read back before the alternate superblock is committed and verified.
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

`PFS FORMAT` is destructive to the selected partition. Do not run it against a disk containing valuable data. The explicit phrase `FORMAT-XAPFS` is a deliberate confirmation token, not a substitute for selecting the correct disposable disk. Unknown devices remain untouched; probing is explicit; write mode is not armed at boot.

## Known limitations

- XAPFS is not a mature journaling filesystem and is not claimed to be power-fail-proof on arbitrary controllers/media.
- No filesystem-level encryption, authentication, access control, secure erase, snapshots, or repair utility.
- The dev8 HTTP downloader can save a bounded plaintext HTTP response into an already selected, write-armed, writable XAPFS volume. It uses the bounded TCP client exchange; it does not implement HTTPS/TLS, TFTP, redirects, resume, or authenticated downloads. See [`HTTP_DOWNLOAD.md`](HTTP_DOWNLOAD.md).
- The maintainer has reported dev6-E1000 VMware network success, but the exact dev8 HTTP downloader has not yet been validated in VMware. ATA PIO and XAPFS write/recovery behavior still require disposable-VM-disk durability tests.

## Host-side tests

`tests/host/pfs_test.c` uses a fake block device. It tests format/mount, create/read, remount persistence, file CRC validation, read-only refusal, and a simulated uncertain superblock write followed by recovery to the prior committed generation.


## dev9 Disk Manager

See [`FDISK.md`](FDISK.md) for MBR-only partition editing, preview/confirmation flow, PgUp/PgDn paging, disk diagnostics, and XAPFS v1 checks. GPT remains read-only. The current ATA backend is legacy IDE PIO LBA28 only. `DISK VERIFY` uses ATA READ VERIFY and does not intentionally write sectors; it is not a full host-side sector-by-sector checksum.
