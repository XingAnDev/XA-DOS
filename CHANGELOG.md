# Changelog

## XA-DOS 1.0.0-dev15 — Complete DOS Command Manager

- Replaced the DEV14 task-only right pane with a selectable, independently focused command pane. The left pane browses seven categories; the right pane lists 80 canonical launch entries (System 13, Files 13, Storage 27, Network 14, Applications 8, Hardware 3, Power 2) with scrolling, descriptions and usage.
- Added a shared command catalog and Shell completion-name source in `kernel/shell/command_catalog.c`. F10 and `MENU` / `DESKTOP` now expose all implemented Shell command families through the same parser/handlers; aliases remain in Tab completion without cluttering the menu with duplicate rows.
- Added command argument editing with insertion, Backspace, Left/Right cursor movement and horizontal viewport scrolling for long parameters. Required arguments cannot be submitted empty.
- Added a second `Y` launcher gate for operations with destructive or state-changing effects. Added separate menu entries for FDISK MBR init/create/delete/type, ROUTE add/delete and interface configuration; the original subsystem previews, write authorization and confirmations remain in force.
- Added regression tests for command catalog coverage, category metadata, pane navigation, command selection, long argument editing, required-argument rejection, confirmation gates and guarded framebuffer rendering at compact/classic/expanded sizes.
- Validation in the development container: 29 ASan/UBSan C host test groups and four XAS assembler tests pass; all 41 freestanding C translation units compile with strict warnings; LLD links a 230,328-byte ELF64 kernel with zero undefined symbols. Clang static analysis of the TUI, catalog and Shell modules reports no diagnostics. Windows PowerShell ISO build, VMware boot and physical keyboard/framebuffer behavior remain pending.

## XA-DOS 1.0.0-dev14 — Classic DOS System Manager

- Added a full-screen keyboard-first System Manager inspired by MS-DOS Shell and Norton Commander: blue/cyan 16-colour strips, framed task list, contextual commands, reverse-video selection, status row and function-key legend. Uses printable ASCII borders and no mouse/UI dependency.
- Added compact and centered bounded layouts for small, classic 80x25 and expanded character geometries. TUI drawing temporarily suspends line-oriented Shell scrollback capture and restores it before returning or launching a report.
- Added `MENU` / `DESKTOP`; mapped Shell F1-F6 to Help, disk list, hardware report, diagnostics, app catalog and RAM directory; F10 opens the System Manager. In the manager, F1-F6 launch the same reports and ESC/F10 return to Shell. Function keys do not overwrite partially typed commands.
- Added PS/2 set-1 function-key decoding for F1-F12. Existing arrow and PgUp/PgDn decoding is retained.
- Added host tests for menu navigation/shortcut dispatch, framebuffer bounds at 40x20 / 80x25 / 160x80, scrollback restoration and F1/F10 scan-code decoding.
- Validation in the development container: 28 ASan/UBSan C host test groups and four XAS assembler tests pass; all 40 freestanding C translation units compile with strict warnings; LLD links a 221,608-byte ELF64 kernel with zero undefined symbols. Clang static analysis of the TUI, Shell and keyboard modules reports no diagnostics. Windows PowerShell ISO build, VMware boot, and physical PS/2/framebuffer behavior remain pending.

## XA-DOS 1.0.0-dev13 — Classic Console, SATA/AHCI read-only, XAPFS V2

- Reworked the Shell presentation toward classic MS-DOS / early PC text mode: compact blue title band, cyan current-path prompt, explicit status labels, and keyboard-oriented command help. Added `SYSINFO`, `DIAG`, and `APP LIST/RUN/INFO/PS` entry points while retaining earlier commands and scrollback.
- Hardened XAPFS mount state: each mount attempt clears stale diagnostic state; mount results distinguish bad geometry, I/O, missing/unsupported superblock, metadata/table CRC, no partitions, bad partition table and missing partition index; failed candidate mounts are transactional and do not overwrite an existing mounted filesystem.
- Prevented `DISK PROBE` while a volume is mounted. Refused `PFS FORMAT` while any volume is mounted because the filesystem currently references a shared partition-slice object; this also prevents formatting another disk from retargeting a live filesystem. Format now refuses hardware read-only block devices.
- Added a distinct read-only AHCI backend: PCI BAR5/controller checks, SATA link/signature detection, bounded IDENTIFY and one-sector LBA28/LBA48 DMA reads, DMA range checks, and DMA quarantine when completion ownership is uncertain. AHCI write/flush remains disabled; unsupported READ VERIFY is reported as a capability limit.
- Introduced XAPFS V2 for new formats, with CRC-protected CLEAN/DIRTY markers and a recovery-required state after an unclean shutdown. V1 remains mountable. V2 dirty volumes require a full `PFS CHECK` and explicit `PFS RECOVER CONFIRM` before becoming writable. Filename comparisons are ASCII case-insensitive.
- Added an application catalog and separate loader/VM interface. `APP LIST` enumerates XAE apps in XARFS and mounted XAPFS; `APP INFO` validates metadata/checksum; `APP RUN` invokes the XAE loader; `APP PS` shows bounded recent execution history. This is not yet ring-3 or per-process address-space isolation.
- Added storage, controller, volume and application output to `SYSINFO` / `DIAG`.
- Validation in the development container: 26 ASan/UBSan host test groups and 4 XAS assembler tests pass; 39 kernel C units compile with strict freestanding x86-64 flags; LLD links a 212,952-byte ELF64 kernel with zero undefined symbols. Windows ISO, VMware, AHCI physical-device, and cold-power-cycle tests remain pending.

## XA-DOS 1.0.0-dev12 — ATA IDENTIFY and write reliability

- Added a pure ATA IDENTIFY DEVICE parser for LBA28/LBA48 reporting, word-83/word-87 validity markers, FLUSH CACHE and FLUSH CACHE EXT selection, write-cache status, native sector count, and optional 512-byte IDENTIFY checksum verification.
- Kept the active ATA PIO block backend LBA28-only; LBA48 is reported but does not expand the addressable range or enable 48-bit data commands.
- Added bounded ATA command polling, ATA ERR/DF capture, one bounded SRST recovery attempt after command errors/timeouts, correct master/slave re-selection after reset, and no automatic replay of failed writes.
- Writes require an explicitly armed disk with a valid supported flush command. Write/flush/completion uncertainty forces read-only/faulted state; probe and disarm always clear authorization.
- MBR commits continue to read back and compare the full sector; expanded host tests for write failure and read-back mismatch. XAPFS remount/uncertain-superblock tests remain part of the host suite.
- Added `docs/ATA_RELIABILITY.md` and updated build/test documentation.
- Development-container validation: 24 ASan/UBSan host test groups and 4 XAS assembler tests pass; 37 freestanding kernel C translation units compile with strict warnings and link with zero unresolved symbols. Exact Windows ISO build, VMware boot, real IDE write/flush behavior and cold-power-cycle persistence still require target validation with a disposable VMDK.

## 1.0.0-dev11-hotfix2
- Added a bounded 256-line terminal scrollback ring buffer. PgUp/PgDn browse normal Shell output; any other key returns to the live prompt and is passed to the command-line editor. Report-specific pagers retain their own paging behavior.
- `CLS` clears terminal history. XAE v2 game rendering is excluded from command scrollback capture.
- `PFS INSTALL PACMAN` now checks for an actually mounted writable XAPFS volume before showing a replacement preview or requesting confirmation.
- `DISK ARM-WRITE` now distinguishes an unprobed/missing device from ATA IDENTIFY not reporting FLUSH CACHE support. It remains read-only in either case; no unsafe fallback was added.
- Validation: 23 ASan/UBSan host test groups and four XAS assembler tests pass; all 36 freestanding kernel C files compile and link with zero unresolved symbols. Windows PowerShell ISO construction and VMware behavior remain to be checked on the target host.

- Fixed the strict Windows Clang `-Werror,-Wunused-but-set-global` failure by making the mounted partition state observable in `PFS INFO`. The command now reports the source disk and partition index, which is useful when multiple disks or partitions are present.
- Kept the mounted-partition tracking state; no warning suppression or compiler-flag relaxation was added.
- Validation after the fix: all 22 ASan/UBSan host test groups and four XAS assembler tests pass; all 36 freestanding kernel C translation units compile with `-Wall -Wextra -Werror`; LLD links successfully and `nm -u` reports no undefined symbols; Clang static analysis of `storage_command.c` passes.
- Windows PowerShell ISO construction and VMware boot still require validation on the target Windows host.

## XA-DOS 1.0.0-dev11 — XAS v2, XAE v2 and integrated XA-PAC

- Added XAS v2 / XAE v2 while retaining the XAE v1 loader. XAE2 has a 36-byte header, FNV-1a code/data checksum, 16 KiB image cap, and at most 8 KiB private VM memory.
- Added bytecode comparison/conditional branches, fixed 64-entry CALL/RET stack, bounded private-memory byte access, non-blocking keyboard polling, monotonic time, terminal clear/position/character/color services, and bounded `YIELD`.
- Added a host-service whitelist. Guest bytecode receives no kernel pointers, arbitrary filesystem/network calls, raw port I/O, DMA, native instruction execution, or dynamic allocation.
- Added `programs/PACMAN.XAS`, a 17x9 interactive maze game with WASD/arrow movement, wall collision, dot collection, score, three lives, one chasing ghost, one patrol ghost, win/game-over screens and Escape exit. The game logic is XAS bytecode.
- Updated `build.ps1` to assemble PACMAN.XAS and generate the validated XAE2 installer payload at build time. Python 3 is now required by the Windows build.
- Added `PFS INSTALL PACMAN` with replacement preview and Y/N confirmation. The payload is installed once to a mounted writable XAPFS v1 volume; `PACMAN` and `RUN PACMAN.XAE` load the persistent XAPFS copy first. No per-boot copy into volatile XARFS is performed.
- Added host VM tests using a mocked keyboard/terminal to exercise actual assembled XA-PAC bytecode through movement, ghost updates, scoring loop, yielding and Escape exit; added XAE2 bounds, instruction-budget and host-service tests.
- Validation in the development container: 22 ASan/UBSan host test groups plus four XAS assembler tests pass; all 36 freestanding kernel C translation units compile with strict warnings; LLD links a 189,808-byte ELF with no undefined symbols; Clang static analysis reports no diagnostics across all 36 C translation units.
- Windows PowerShell ISO construction, VMware boot, real PS/2/framebuffer gameplay, PFS installation and cold-boot game loading, dev11 TCP/HTTP interoperability, and the 8 MiB/one-core baseline remain unverified and must be tested on the target environment.

## XA-DOS 1.0.0-dev9 — MBR Disk Manager and XAPFS v1 diagnostics

- Added a preview-only MBR partition planner and explicitly confirmed commit path: blank/empty MBR initialization, 1 MiB-aligned primary partition creation, entry deletion, and type-byte modification. Existing partitions are checked for overlap/bounds; GPT, extended partitions, and malformed tables remain read-only/refused.
- Added `FDISK [N]` with three-page disk overview, partition table, and unallocated-space reporting and PgUp/PgDn/Esc navigation. `DISK LIST`, `DISK INFO`, `DISK STATUS`, `DISK PARTITIONS`, `PFS LS`, and `PFS CAT` use cached paged views; paging does not rescan the disk.
- Added `DISK INFO`, `DISK STATUS`, full-range read-only ATA `DISK VERIFY`, `DISK DISARM-WRITE`, valid IDENTIFY FLUSH CACHE capability checking, bounded ATA software-reset attempt after hard polling timeout, last-LBA/error counters, and automatic return to read-only after write/flush/read-back uncertainty.
- Added XAPFS v1 `PFS INFO`, `PFS SPACE`, `PFS CHECK`, `PFS VERIFY`, and `PFS RENAME`. Existing v1 on-disk layout is unchanged. `PFS WRITE`, `RM`, `RENAME`, and `FORMAT` now show a preview and require Y/N confirmation.
- Added host tests for MBR edit planning/commit, 1 MiB alignment, GPT/extended refusal, read-only commit refusal, XAPFS rename/info/check, CRC failure detection, and fallback to the previous valid superblock generation.
- Validation in the development container: 20 ASan/UBSan host test groups pass; 35 freestanding kernel C translation units compile with strict warnings; LLD links an x86-64 ELF with no unresolved symbols. Windows ISO build, VMware boot, real ATA write/flush/verify, and cold-power-cycle persistence still require target-hardware validation.

# Changelog

## XA-DOS 1.0.0-dev12 — ATA IDENTIFY and write reliability

- Added a pure ATA IDENTIFY DEVICE parser for LBA28/LBA48 reporting, word-83/word-87 validity markers, FLUSH CACHE and FLUSH CACHE EXT selection, write-cache status, native sector count, and optional 512-byte IDENTIFY checksum verification.
- Kept the active ATA PIO block backend LBA28-only; LBA48 is reported but does not expand the addressable range or enable 48-bit data commands.
- Added bounded ATA command polling, ATA ERR/DF capture, one bounded SRST recovery attempt after command errors/timeouts, correct master/slave re-selection after reset, and no automatic replay of failed writes.
- Writes require an explicitly armed disk with a valid supported flush command. Write/flush/completion uncertainty forces read-only/faulted state; probe and disarm always clear authorization.
- MBR commits continue to read back and compare the full sector; expanded host tests for write failure and read-back mismatch. XAPFS remount/uncertain-superblock tests remain part of the host suite.
- Added `docs/ATA_RELIABILITY.md` and updated build/test documentation.
- Development-container validation: 24 ASan/UBSan host test groups and 4 XAS assembler tests pass; 37 freestanding kernel C translation units compile with strict warnings and link with zero unresolved symbols. Exact Windows ISO build, VMware boot, real IDE write/flush behavior and cold-power-cycle persistence still require target validation with a disposable VMDK.

## XA-DOS 1.0.0-dev8 — bounded TCP client and HTTP download

- Added a bounded synchronous TCP active-open exchange used by the HTTP client: SYN/SYN-ACK validation, exact ACK checks, one request segment (maximum 1,200 bytes), in-order bounded receive, retries/timeouts, and best-effort FIN close. This is not a general-purpose persistent socket subsystem.
- Added an HTTP/1.0 GET client and bounded response parser supporting `Content-Length`, chunked transfer encoding, and connection-close framing. Ambiguous or malformed framing, non-200 status, redirects, HTTPS URLs, and oversized bodies are rejected.
- Added `DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME` and `HTTP GET URL FILE.NAME`. The target must already be explicitly selected, write-armed, and mounted as XAPFS; the downloader never formats or mounts storage automatically.
- Added SHA-256 calculation for a local content fingerprint and post-commit XAPFS read-back CRC32 verification. Neither checksum authenticates a plaintext HTTP server; no downloaded content is executed automatically.
- Added 19 ASan/UBSan host test groups, including TCP active-open/invalid-ACK/segmented receive/close, HTTP framing, URL handling, HTTPS refusal, non-200 refusal, and writable-XAPFS gating.
- Added `TCP_SOCKET.md` and `HTTP_DOWNLOAD.md`; updated English/Chinese README, networking guide, and API/roadmap notes to document exact limits.
- Validation in the development container: all 34 freestanding kernel translation units compile with strict warnings; LLD links without unresolved symbols; Clang static analysis reports no diagnostics in the reviewed core modules. Windows PowerShell ISO build and dev8 VMware/live-server TCP/HTTP behavior remain unverified.

## XA-DOS 1.0.0-dev6-E1000 — Intel 82545EM / E1000 driver integration

- Added an explicitly started polling driver for Intel 82545EM copper (`8086:100F`), matching the PCI adapter model reported by the VMware guest. `NET START` now prefers E1000 and falls back to the existing RTL8139 backend.
- Added uncached MMIO alias mapping with PCD/PWT page attributes, read-only 32/64-bit BAR decoding, PMM-usable-RAM overlap rejection, and a reserved kernel virtual window.
- Added fixed 16-entry legacy RX/TX descriptor rings and 2 KiB packet buffers using one contiguous 18-page DMA allocation below 4 GiB. No dynamic allocation is used in the send/receive hot path.
- Initialization keeps PCI Bus Master Enable clear while mapping MMIO, allocating DMA memory, resetting the device, waiting for EEPROM AUTO_RD, validating RAL0/RAH0, and programming descriptor rings. Bus mastering is enabled and read back only before enabling TX/RX engines.
- Added bounded TX completion polling (DD/error checks), RX descriptor DD/EOP/length/error validation, no-promiscuous receive configuration, and DMA quarantine on uncertain stop.
- Added `IFCONFIG` link-state reporting and detailed E1000 initialization failure reasons.
- Extended host tests with BAR decode and descriptor-status validation; added bounded RAMFS path/text scanning and a basic file round-trip regression test. These tests do not emulate the controller; VMware/real-hardware validation is still required.

## XA-DOS 1.0.0-dev6 hotfix 1 — Case-insensitive network command arguments

- Fixed network Shell subcommand parsing so uppercase/lowercase tokens such as `NET START`, `NET STOP`, and `ROUTE SHOW` are accepted consistently. Previously the top-level command was normalized but its arguments were compared case-sensitively, causing documented uppercase syntax to print usage.
- Kept the documented syntax `NET START` / `NET STOP`; no numeric adapter argument is required.
- Extended the ASan/UBSan network command test to cover uppercase `START` and `STOP`, including the DMA-quarantine refusal path.

## XA-DOS 1.0.0-dev6 — IPv4 configuration, DHCP and DNS

- Added `IFCONFIG` / `IP ADDR` interface inspection and static IPv4 configuration with a contiguous netmask and optional same-subnet gateway.
- Static IPv4 reconfiguration snapshots the prior interface configuration and routes, validates the new settings, installs the connected/default routes, and restores the previous state if route installation fails.
- Added `ROUTE SHOW`, `ROUTE ADD`, and `ROUTE DEL` command paths backed by the validated longest-prefix route table.
- Added `PING IPV4` against the live IPv4/ICMP path and software loopback (`PING 127.0.0.1`).
- Added DHCP initial DORA acquisition with bounded packet sizes, transaction/client/server identity validation, strict option handling, subnet/router/DNS validation, and route setup. Automatic renewal/release is not implemented.
- Added DNS A lookup and bounded CNAME traversal. Responses must match transaction ID, DNS source IP, question name/type/class, and valid bounded compression pointers.
- At that historical dev6 checkpoint, added a one-command 13-group ASan/UBSan host test runner, including loopback, network Shell configuration, and RTL8139 descriptor-status tests.

## XA-DOS 1.0.0-dev5 — RTL8139 and IPv4/ICMP frame I/O

- Added an explicitly started polling RTL8139 (`10EC:8139`) driver with bounded reset/TX waits, fixed DMA buffers under 4 GiB, RX/TX ring handling, and explicit stop. Receive filtering accepts the NIC MAC, broadcast and multicast without promiscuous mode.
- Added software loopback `lo` (`127.0.0.1/8`) and connected Ethernet/ARP/IPv4/ICMPv4 Echo request/reply processing to the packet stack.
- Added per-interface RX/TX counters. Physical adapters remain down at boot; only `NET START` binds the supported RTL8139.
- Hardened impossible RX ring lengths, discards ordinary errored frames, distinguishes TX DMA ownership (`OWN`) from transmission success (`TOK`), and verifies PCI Bus Master Enable is cleared before freeing DMA pages. An uncertain stop quarantines DMA pages.
- The current driver does not support E1000/e1000e, VMXNET3, RTL8125, Wi-Fi, or other NICs; real RTL8139 hardware testing is still required.

## XA-DOS 1.0.0-dev4 — ATA PIO and XAPFS persistent storage

- Added legacy primary/secondary IDE ATA PIO IDENTIFY and LBA28 block I/O with bounded polling.
- ATA block devices are read-only by default; writes require the explicit `DISK ARM-WRITE N CONFIRM-WRITES` command and issue ATA FLUSH CACHE.
- Added partition-relative block slices so filesystem I/O is bounded to a selected MBR/GPT partition.
- Added experimental XAPFS v1, a flat persistent filesystem with fixed-capacity files, copy-on-write data extents, dual metadata tables/superblocks, generation counters, CRC32, readback validation and remount recovery.
- Added `DISK` and `PFS` Shell workflows. Formatting requires explicit `FORMAT-XAPFS` confirmation and is destructive within the selected partition.
- Added host-side fake-disk tests for persistence across remount, CRC corruption, read-only rejection and uncertain metadata-commit recovery.
- XAPFS is not FAT/NTFS; ATA support is legacy IDE PIO LBA28 only. No AHCI/NVMe/USB/SCSI backend is included.

## XA-DOS 1.0.0-dev3 — SMBIOS/ACPI and firmware discovery

- Added Limine SMBIOS and ACPI RSDP requests and a read-only `FWINFO` Shell report.
- Added bounded SMBIOS 2.x/3.x structure parsing for selected system, board, BIOS, processor and memory-device fields.
- Added ACPI RSDP/RSDT/XSDT bounds and checksum verification and bounded counts for APIC/FADT/HPET/MCFG/DSDT/SSDT tables.
- Added HHDM-to-physical translation and memory-map type allowlisting before dereferencing firmware table addresses.
- Added synthetic firmware host tests for checksums, ranges, HHDM translation and rejected memory-map types.
- Firmware parsing is passive: it does not execute AML, configure interrupt controllers, initialize PCIe ECAM or perform ACPI power management.

## XA-DOS 1.0.0-dev2 hotfix 1

- Fixed PS/2 set-1 Escape (`0x01`) decoding so `Esc` reliably exits the `HW` and `PCI` paged views; the Escape break code (`0x81`) remains ignored.
- Extended the keyboard host test to cover Escape make/break handling.

## XA-DOS 1.0.0-dev2 — Read-only PCI device discovery

- Added a bounded PCI Configuration Mechanism #1 scanner using CF8/CFC. The scanner reads configuration dwords only; it does not write device configuration registers, probe BAR sizes, enable bus mastering, map MMIO, or initialize drivers.
- Added bridge-aware bus discovery from bus 0 with a 256-bus visited/queue bound, cycle prevention, primary/secondary/subordinate range validation, and a 128-device report cap.
- Added a testable configuration-reader interface so host tests can exercise enumeration without executing privileged I/O instructions.
- Added the `PCI` Shell command with eight entries per page and include PCI discovery counts in the passive `HW` report.
- Added class-code labels for mass storage, network, display, PCI bridge, USB, and other device categories. Vendor/device identifiers are shown numerically; no vendor-name database is claimed.
- Added an ASan/UBSan PCI enumeration test covering multifunction devices, nested bridges, cycles, malformed bridge ranges, and bounded output.

## XA-DOS 1.0.0-dev1 — Network and persistent-storage foundations

- Added a bounded, allocation-free packet layer for Ethernet II, ARP, IPv4,
  ICMPv4 Echo, UDP, and TCP parsing/building. IPv4, ICMP, UDP, and TCP lengths
  and checksums are validated before packet payload views are returned.
- Added fixed-capacity interface registration and IPv4 configuration validation,
  longest-prefix route lookup with metrics, and an expiring ARP cache model.
  These are in-memory data structures and are not connected to a NIC driver.
- Added a bounded 512-byte block-device contract with LBA/transfer-limit checks
  and read-only enforcement.
- Added read-only primary MBR and GPT partition discovery. GPT header and
  partition-array CRC32 values and partition LBA ranges are validated.
- Added ASan/UBSan host tests using synthetic packets and a memory-backed disk.
- Added networking and block-storage architecture documents.
- These are foundational modules only: there is no NIC driver, live network
  interface, TCP state machine, DHCP/DNS/TFTP client, network shell command,
  disk controller driver, persistent filesystem, or download facility yet.
  XARFS remains volatile. This is a development pre-release, not a stable 1.0.0.
- Cross-compilation, kernel link, host tests, ISO generation, and boot/runtime
  validation must be recorded separately; a host-side test does not prove
  hardware behavior.

## XA-DOS 0.0.7-dev1 — Passive hardware report foundation

- Added the keyboard-only `HW` report command. The report is split into four
  pages and uses `PgUp` / `PgDn`; `Esc` returns to the shell.
- Added CPUID vendor, brand, family, model, stepping, and selected feature-flag
  reporting. AVX is reported as a CPU flag only; OS extended-state enablement
  is explicitly not verified.
- Added honest reporting of Limine-provided usable-memory accounting and the
  active framebuffer metadata. Values are labelled by their actual source and
  are not presented as installed DIMM or GPU model information.
- Added an explicit device-discovery status page. SMBIOS, ACPI, PCI, storage,
  USB, and audio enumeration are not implemented in this development snapshot.
- The report performs no PCI configuration access, DMA setup, device-driver
  initialization, or network I/O. Network functionality remains deferred to
  the 1.0.0 security-reviewed milestone.
- The collector uses fixed-size stack/static data only and does not allocate
  memory or write to XARFS.
- Cross-compiled all 14 kernel C translation units with Clang 17 using
  `-Wall -Wextra -Werror` and linked the x86-64 ELF kernel in the development
  container. Windows PowerShell ISO build and target boot/runtime tests remain
  required for this exact development snapshot.

## XA-DOS 0.0.6 — Integrated kernel/runtime milestone

- Added a Limine HHDM request and a 4 KiB physical page allocator backed by a
  64 GiB physical-address bitmap. Only Limine usable ranges are allocated.
- Added a page-backed `kmalloc` / `kfree` bootstrap heap with basic integrity
  checking and allocation counters.
- Added current-address-space virtual memory operations for 4 KiB pages:
  map, translate, unmap, user/writable flags, and local TLB invalidation.
- Added boot-time PMM, heap, and page-table self-tests.
- Increased XARFS maximum file payload to 4096 bytes and added binary read/write
  APIs plus path completion support.
- Changed the input cursor to a traditional DOS-style blinking block.
- Added PS/2 Up/Down arrow handling and a 16-entry command history.
- Added Tab completion for command names and XARFS paths, including ambiguous
  match display; Backspace on an empty line still emits a short PC-speaker bell.
- Added XAE v1, a bounded x86-64-hosted XA-VM bytecode format with checksum
  validation, eight 64-bit registers, arithmetic, branches, output, and exit.
- Added `RUN`, `XAEINFO`, and `PS`, plus the `tools/xaecc.py` assembler and sample
  `.XAS` programs. Added `tools/xae2inc.py` to validate an XAE v1 image and convert it into a C include for kernel embedding.
- Corrected Limine asset staging to locate each required file recursively in
  the binary release cache rather than assuming all files share one directory.
- The optical ISO recipe omits `limine bios-install`; it is not an MBR/GPT disk
  image. BIOS/UEFI optical entries are included, but VMware UEFI is the current
  primary test path.

## Limitations carried forward

- The VMM still edits one shared kernel address space; there is no ring-3
  privilege transition, per-process address space, or preemptive scheduler.
- XAE v1 runs bounded VM bytecode; it does not execute raw x86-64 machine code.
- XARFS remains volatile RAM storage. No disk driver, persistent filesystem,
  USB HID driver, or ACPI power-off is included.

## XA-DOS 0.0.2 — RAM filesystem and interactive terminal

- Added XARFS 0.1, a volatile RAM filesystem with directories and file contents.
- Added file and directory commands, blinking underline cursor, and empty-line
  Backspace speaker feedback.
- Corrected the optical ISO build path to omit the inapplicable `bios-install`
  post-processing step.


### Build script hotfix — Unicode Windows paths

- Decode MSYS2 `cygpath` output as UTF-8 under Windows PowerShell to avoid mojibake in Chinese/non-ASCII repository paths.
- Round-trip converted paths back to Windows form and fail early with a clear message if encoding is corrupted.
- Restore the original console output encoding after conversion.
