# ATA IDENTIFY and write-safety — XA-DOS 1.0.0-dev12

## Scope

Dev12 hardens the existing legacy primary/secondary IDE ATA PIO backend. It does not add AHCI, NVMe, SCSI, USB mass storage, DMA, interrupt-driven I/O, or LBA48 transfers. The block backend still exposes only 512-byte LBA28 sectors and caps the accessible range at 2^28 sectors.

## IDENTIFY DEVICE parsing

The 256-word IDENTIFY DEVICE payload is parsed by the pure helper `xa_ata_identify_parse()` so it can be tested without executing privileged port I/O.

- Word 49 bit 9 reports LBA support.
- Word 60–61 report the LBA28 sector count.
- Word 83 is considered valid only when bits 15:14 are `01b`.
- A valid word 83 bit 12 reports FLUSH CACHE support (`0xE7`).
- A valid word 83 bit 13 together with bit 10 (48-bit Address feature set) reports FLUSH CACHE EXT support (`0xEA`).
- Word 82/85 report write-cache support/enabled state; word 86/87 are surfaced separately as command-set enabled/validity diagnostics.
- If the device advertises the optional IDENTIFY checksum signature (`0xA5` in byte 510), the sum of all 512 identify bytes must be zero. A present but invalid checksum rejects the identification response.
- The native LBA48 sector count is diagnostic only. The current driver exposes at most the LBA28 sector count and never sends LBA48 read/write commands.

The parser selects FLUSH CACHE when reported; otherwise it selects FLUSH CACHE EXT only when that command and LBA48 are both reported. If neither safe flush command is reported, the disk remains read-only.

## Command waits and recovery

ATA command polling has a fixed iteration bound. The driver distinguishes:

- Status `0x00` / `0xFF`: absent or floating bus; the device is marked faulted/read-only if it had been identified. It is not treated as a normal timeout.
- `ERR` / `DF`: the ATA error register is captured, a bounded software-reset attempt is made, and the failed command is never replayed automatically.
- Persistent `BSY` or missing `DRQ`: count a timeout, capture status/error, perform one bounded SRST attempt, and return failure. The caller must decide whether to retry; this driver never retries writes implicitly.

SRST is held asserted for an I/O-delayed interval before deassertion. After reset the selected master/slave device is reselected. A successful reset does not re-arm writes.

## Write authorization and fail-closed behavior

- Probe resets every device to read-only and clears the per-boot write authorization.
- `DISK ARM-WRITE N CONFIRM-WRITES` is allowed only after explicit `DISK PROBE`, successful IDENTIFY parsing, and a supported FLUSH CACHE or FLUSH CACHE EXT command.
- Every write checks device presence/fault state, explicit write authorization, read-only state, sector count, LBA28 boundary, and transfer bounds.
- Each PIO write waits for DRQ, transfers exactly one 512-byte sector, waits for command completion, and flushes the device before reporting success.
- A write, flush, or completion failure forces read-only and marks the device faulted. No implicit retry occurs because the commit outcome may be uncertain.
- `DISK DISARM-WRITE` returns the disk to read-only; a new probe also clears write authorization.
- MBR commit writes LBA 0 then reads it back and compares all 512 bytes. XAPFS uses its copy-on-write tables/superblocks, generation and CRC validation, flush through the ATA block callback, and remount recovery logic.

## Validation

`ata_identify_test` checks word-83/word-87 validity, FLUSH CACHE / EXT selection, LBA48 reporting while preserving the LBA28 transfer cap, write-cache state, and optional IDENTIFY checksum validation. `partition_edit_test` checks MBR plan/commit create/delete/type writes, explicit read-only rejection, failed write, and read-back mismatch. `pfs_test` checks format/write/remount persistence with a memory-backed disk and uncertain superblock commit recovery.

These host tests do not emulate ATA registers, timing, cache firmware, power-loss behavior, or a VMware virtual IDE controller. A real VM VMDK cold-power-cycle test is still required before claiming durable writes. Use a disposable IDE VMDK only; never use the host system disk or valuable media.
