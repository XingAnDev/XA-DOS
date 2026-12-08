# XA-DOS 1.0.0-dev13 — implementation and validation notes

## Release identity

`1.0.0-dev13` is an experimental development snapshot. The planned stable release remains `1.0.0`; this work does not change the release target.

## Classic PC command console

The Shell now uses a restrained MS-DOS / early-PC text-console presentation: blue title band, cyan current path, white text, compact `[ OK ]`, `[INFO]`, and warning/error messages, and a fixed-width startup banner. The command prompt follows the current XARFS path (for example `OS:\>`). Existing Up/Down history, Tab completion, and global PgUp/PgDn scrollback remain keyboard-driven. No mouse or graphical desktop is required.

New system-oriented entry points are `SYSINFO` and `DIAG`. The DOS-style application commands are `APP LIST`, `APP RUN FILE.XAE`, `APP INFO FILE.XAE`, and `APP PS`; `APPS` is an alias for the list view. These are command-line views, not a new graphical desktop.

## Mount failure and storage lifecycle

The mount path now resets its diagnostic code on every attempt, validates the selected disk and partition before constructing a partition slice, reports no-partition / bad-partition-table / partition-not-found separately, and preserves the previous filesystem object when a candidate mount fails. A second mount is refused until `PFS UNMOUNT`. `DISK PROBE` is refused while XAPFS remains mounted; `PFS FORMAT` is refused while any volume is mounted because the current PFS view references one shared partition-slice object; this avoids clearing the Shell's disk bookkeeping while the filesystem still holds an active block-device reference. If only stale Shell bookkeeping remains after an uncertain offline state, the Shell clears that stale state and re-protects the disk before re-probing.

For a blank disk, `PFS MOUNT` is not expected to succeed: a mount target is a valid partition containing an XAPFS volume, not an entire unpartitioned raw disk. The resulting diagnostic now says that the disk has no partitions and directs the operator to the partition-preparation workflow. This is intentional fail-closed behavior, not an automatic format.

Mount result diagnostics distinguish invalid arguments/geometry, I/O error, no valid superblock, metadata-table CRC mismatch, invalid inode/extent metadata, valid-but-unsupported XAPFS version, no partitions, missing partition index, and partition-table read/validation failure. A valid unsupported version is reported only when the common header and superblock CRC validate; a corrupt random sector is not mislabeled as a newer filesystem.

`PFS UNMOUNT` flushes a write-armed PIO ATA device before requesting a clean XAPFS V2 state and then disarms writes. A failed flush leaves the volume offline and write-protected, with the dirty recovery marker preserved. Read-only AHCI mounts do not pretend that an AHCI cache flush was performed.

## SATA / AHCI backend

The kernel now contains a separate read-only AHCI backend, rather than treating PCI class-code discovery as SATA support. The implementation validates the AHCI PCI BAR5 memory mapping, controller ownership/readiness, implemented-port and SATA link/signature state, DMA address ranges, and 512-byte logical sector support. It performs IDENTIFY and bounded one-sector DMA reads for LBA28/LBA48 addresses, exposes discovered SATA disks through the common block-device interface, and records per-device errors/timeouts.

Safety boundary in this snapshot:

- AHCI devices are hardware read-only. No AHCI write or cache-flush command is exposed, and `DISK ARM-WRITE` / `PFS FORMAT` explicitly refuse them.
- `DISK VERIFY` reports READ VERIFY as unsupported for AHCI instead of presenting an unsupported command as a media read failure.
- The implementation currently targets one AHCI controller, has no hot-plug support, accepts only 512-byte logical sectors, and issues one sector per DMA command.
- If command completion or DMA ownership is uncertain, the device is faulted and its DMA memory is retained rather than returned to the allocator while hardware might still own it.
- AHCI has passed pure host-side validation and strict cross-compilation only. VMware AHCI and physical SATA hardware have not yet been tested in this work session.

Legacy IDE/PATA continues to use the existing ATA PIO backend and explicit write-arming / flush checks. GPT, extended partitions, and partition-table structures outside the implemented MBR path remain read-only or refused.

## XAPFS V2

New formats use XAPFS V2 (`XAPFS2`) while V1 (`XAPFS1`) remains mountable. The sector layout and dual-superblock / dual-table arrangement are retained. V2 uses superblock offset 48 for a CRC-covered `CLEAN` / `DIRTY` marker and offset 52 for feature flags (currently zero). The complete 512-byte superblock is CRC32 protected. File lookup and duplicate-name checks are ASCII case-insensitive, consistent with DOS-style names.

Before the first V2 mutation, the filesystem writes and verifies a new dirty superblock generation. A dirty V2 volume mounts recovery-locked / read-only. `PFS CHECK` validates metadata and all active file CRCs. Only after a successful full check and explicit `PFS RECOVER CONFIRM` can the operator acknowledge the volume and permit subsequent authorized writes. Clean unmount writes a clean generation only after the device flush succeeds.

This is a clean/dirty recovery gate, not a journal and not a promise of universal power-loss atomicity. V1 remains supported but does not gain V2 dirty-state semantics. Both versions remain flat filesystems with 64 entries, 39-character ASCII names, and a 1 MiB per-file limit. There are no directories, permissions, journal, automatic repair, encryption, authentication, or compactor.

## Application subsystem

Applications are stored as `.XAE` files and are not compiled into separate native kernel modules. The loader resolves applications from the mounted XAPFS volume first and then XARFS for bootstrap programs. `APP LIST` enumerates those files; `APP INFO` validates and reports the executable format/checksum; `APP RUN` executes through the XAE loader; `APP PS` reports the bounded recent execution history.

XAE v1 compatibility remains. XAE v2 uses bounded private VM memory, a fixed call stack, instruction-slice limits, and a narrow host-service table for terminal, keyboard, time, and cooperative yield. The VM implementation is a separate module from the Shell command parser and the loader exposes a small application-facing interface.

Important distinction: this is an independent *file/executable and VM subsystem*, not a fully isolated user-mode process model. Guest execution remains synchronous in kernel address space. There is no ring-3 transition, per-process page table, preemptive scheduler, concurrent process execution, native x86-64 executable format, or general filesystem/network syscall ABI. `APP PS` is a recent-execution history, not a scheduler task list. The embedded PACMAN image remains an installer payload; after `PFS INSTALL PACMAN`, the application is loaded from persistent XAPFS.

## Diagnostics

`SYSINFO` summarizes version, architecture, memory/virtual-memory state, storage controller/device status, and mounted volume. `DIAG` adds recent application execution state. PCI inventory remains available through `PCI`; disk-level details remain available through `DISK INFO`, `DISK STATUS`, and `DISK PARTITIONS`. Diagnostics distinguish absence, unsupported capability, unprobed state, I/O error, timeout/fault, corrupt filesystem metadata, recovery lock, and unverified hardware support where the relevant subsystem can determine that state.

## Safety requirements

- New or unknown block devices remain read-only; no implicit partition initialization, formatting, or mount occurs.
- PIO writes require explicit arming, preview, confirmation, and reported flush support. Uncertain write/flush results force a read-only/faulted state.
- AHCI remains read-only in dev13.
- A mounted filesystem must be explicitly unmounted before a new probe or another mount.
- A dirty V2 volume is not automatically made writable; it requires a complete check and explicit recovery acknowledgement.
- Applications are not auto-run after download or boot.
- Host tests and cross-build results are not a substitute for VMware or physical-hardware validation.

## Current validation status

The current development-container run passed 26 ASan/UBSan host test groups and four XAS assembler tests. All 39 kernel C translation units compiled with strict freestanding x86-64 flags (`-Wall -Wextra -Werror`), and LLD linked an ELF64 kernel (212,952 bytes) with zero undefined symbols. The AHCI host tests cover BAR shape, SATA link/signature predicates, DMA address range checks, and supported logical sector size; they do not emulate a live AHCI controller.

Not completed in this run: the exact Windows PowerShell ISO build, VMware boot, VMware IDE/SATA runtime, real SATA controller/disk access, physical hardware, cold power-cycle recovery, and the low-memory resource baseline. These remain release gates, not implied successes.
