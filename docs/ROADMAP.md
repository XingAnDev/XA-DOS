# XA-DOS Development Roadmap

## 1.0.0-dev15 — Complete DOS Command Manager (implementation checkpoint)

- [x] Add a single command catalog for the F10 launcher and Shell command-position completion names/aliases.
- [x] Expose all implemented Shell command families in seven F10 categories: System, Files, Storage, Network, Applications, Hardware and Power.
- [x] Implement true two-pane focus and selection, independently scrollable command rows, contextual descriptions and usage hints.
- [x] Add argument editing with insertion, Backspace, Left/Right cursor movement and long-input horizontal scrolling; reject empty required arguments.
- [x] Add a launcher-level Y confirmation for destructive/state-changing entries while retaining the original command-handler previews, write-arm gates and validations.
- [x] Add explicit FDISK init/create/delete/type and ROUTE add/delete / interface-configuration menu entries.
- [x] Add command-catalog, pane-navigation, argument-editing, confirmation and framebuffer-bound tests.
- [ ] Run the exact Windows PowerShell DEV15 ISO build and boot that exact ISO in VMware UEFI.
- [ ] Verify F1-F10 and arrow/Tab/PgUp/PgDn behavior on VMware and physical PS/2 input.
- [ ] Exercise each safe/read-only menu entry in the target environment; test destructive operations only on disposable virtual disks with all preview and write-authorization safeguards.

## 1.0.0-dev14 — Classic DOS System Manager (implementation checkpoint)

- [x] Add a full-screen keyboard-first manager with category tabs, framed task navigation, contextual command hints, reverse-video selection, status and function-key rows.
- [x] Add `MENU` / `DESKTOP`, Shell F1-F6 shortcuts, manager F1-F6 report launches, and F10/ESC return behavior.
- [x] Add PS/2 set-1 F1-F12 decoding and preserve arrow/PgUp/PgDn input behavior.
- [x] Keep positioned TUI drawing out of the linear Shell scrollback and restore scrollback capture on every exit/action.
- [x] Add host tests for navigation, dispatch, framebuffer bounds at compact/classic/expanded sizes, scan codes and scrollback restoration.
- [ ] Run the exact Windows PowerShell ISO build and boot that exact ISO in VMware UEFI.
- [ ] Verify function keys and screen layouts with VMware and physical PS/2 keyboards/framebuffers.
- [ ] Consider a real dual-pane file manager and modal drop-down menus only after the current keyboard/layout path is verified.

# XA-DOS Roadmap

## 0.0.1 — First boot

- [x] Limine boot and x86-64 kernel entry.
- [x] Framebuffer terminal.
- [x] PS/2 polling keyboard.
- [x] Initial shell commands.
- [x] Boot memory-map inspection.

## 0.0.2 — RAM filesystem and interactive terminal

- [x] DOS-style blinking block cursor.
- [x] Input bell on Backspace at an empty command line.
- [x] XARFS RAM filesystem with directories and bounded file data.
- [x] Directory navigation and basic file commands.
- [x] Explicitly report that RAM filesystem data is volatile.

## 0.0.3 — Memory management foundation

- [x] Limine HHDM request and usable-memory range discovery.
- [x] 4 KiB physical page bitmap allocator.
- [x] Page-backed `kmalloc` / `kfree` bootstrap heap.
- [x] PMM and heap self-tests.

## 0.0.4 — Virtual memory foundation

- [x] Current-CR3 page-table walker.
- [x] 4 KiB map, translate, and unmap APIs.
- [x] Writable and user PTE flags.
- [x] Local TLB invalidation and mapping self-test.
- [ ] Separate address spaces and process isolation.

## 0.0.5 — XA-VM execution foundation

- [x] Bounded XA-VM execution context with registers, exit status, and step budget.
- [x] Basic XA-VM operations: `PRINT`, arithmetic, branches, `HALT`, and `EXIT` bytecode.
- [x] Recent execution history (`PS`).
- [ ] User-mode ABI: hardware ring-3 transition and system-call entry.
- [ ] Preemptive scheduler and concurrent processes.

## 0.0.6 — XAE v1

- [x] XAE v1 header and x86-64 host target identifier.
- [x] XA-VM bytecode payload and FNV-1a integrity check.
- [x] Bounded loader/interpreter and embedded `HELLO.XAE` test program.
- [x] Python assembler (`tools/xaecc.py`) and XAS samples.
- [x] Up/down command history and command/path Tab completion.
- [ ] Raw x86-64 native-code format and user-mode loader (future XAE format/runtime revision).

## 0.0.7-dev1 — Passive hardware report foundation

- [x] Add the keyboard-only `HW` command with `PgUp` / `PgDn` paging and `Esc` exit.
- [x] Report CPUID vendor, brand, family/model/stepping, and selected feature flags.
- [x] Report PMM-accounted Limine usable memory and active framebuffer metadata.
- [x] Show explicit NOT QUERIED / NOT ENUMERATED status for hardware classes not yet probed.
- [x] Keep the report passive: no PCI configuration access, DMA setup, driver activation, or network I/O.
- [ ] Validate PgUp/PgDn scan codes and all pages on real PS/2 hardware and VMware.
- [ ] Re-run the low-memory, one-core baseline against this exact snapshot.

## 1.0.0-dev1 — Network and persistent-storage foundations

- [x] Add bounded, allocation-free Ethernet II, ARP, IPv4, ICMPv4 Echo, UDP, and TCP packet parsing/building primitives.
- [x] Add fixed-capacity interface/IPv4 configuration, longest-prefix route lookup, and expiring ARP-cache data models.
- [x] Validate IPv4/ICMP/UDP/TCP checksums and packet lengths before exposing payload views.
- [x] Add bounded block-device read/write contract with transfer and LBA checks.
- [x] Add read-only MBR/GPT partition discovery with header/entry CRC32 verification.
- [x] Add ASan/UBSan host tests using synthetic packets and an in-memory disk.
- [ ] Add and test PCI enumeration and a DMA-safe NIC driver.
- [ ] Connect the tested interface/route/ARP data models to a NIC driver and implement ARP/IPv4/ICMP request/reply I/O.
- [ ] Implement `ping`, `ifconfig` / `ip addr`, `route`, `arp`, and `netstat` against live interfaces.
- [ ] Implement DHCP client, DNS resolver / `nslookup`, UDP transport, and TFTP.
- [ ] Implement TCP state machine, sockets, `telnet`, `nc`, and `traceroute`.
- [ ] Add a tested disk controller driver and a persistent filesystem with recovery semantics.
- [ ] Add a safe download manager with bounded sizes, temporary files, verification, and atomic commit.
- [ ] Only mark 1.0.0 stable after real hardware, VMware, network interoperability, storage durability, and security tests pass.

## 1.0.0-dev2 — Read-only PCI device discovery

- [x] Add bounded PCI Configuration Mechanism #1 enumeration through CF8/CFC.
- [x] Start from bus 0 and discover bridge-linked buses with queue/visited
  bounds, bridge-range validation, and cycle prevention.
- [x] Enumerate multifunction devices and record BDF, vendor/device IDs,
  revision, programming interface, class, subclass, and header type.
- [x] Cap retained results at 128 devices and expose explicit truncation status.
- [x] Add the keyboard-paged `PCI` command and include PCI counts in `HW`.
- [x] Add synthetic-reader host tests for bridges, cycles, multifunction
  devices, invalid ranges, and output-capacity limits.
- [ ] Verify `HW` and `PCI` on VMware UEFI and supported physical PCs.
- [ ] Add PCI capability-list parsing only after pointer-cycle and bounds tests.
- [ ] Add AHCI/NVMe and one documented virtual/physical NIC driver only after
  DMA isolation, timeout, reset, and device-specific safety reviews.



## 1.0.0-dev3 — Firmware and controller discovery

- [x] Request SMBIOS and ACPI handoff data through Limine Base Revision 6.
- [x] Validate HHDM pointer conversion and require complete physical reads to fall within allowed Limine memory-map types.
- [x] Parse bounded SMBIOS 2.x/3.x entry points and selected Type 0/1/2/4/17 records; require the Type 127 end marker.
- [x] Validate RSDP legacy and full extended checksums, RSDT/XSDT lengths/checksums, and bounded child-table signatures.
- [x] Use the PCI inventory to identify storage/network controller class codes; add a separate explicit legacy ATA IDENTIFY path.
- [x] Keep ATA devices read-only until a separate write-arm command; do not initialize AHCI/NVMe/USB controllers.
- [x] Add synthetic SMBIOS/ACPI and memory-map reader tests.

## 1.0.0-dev4 — Controlled block storage and XAPFS

- [x] Add legacy primary/secondary IDE ATA PIO IDENTIFY and LBA28 single-sector transfer backend with bounded polling.
- [x] Expose ATA devices as initially read-only 512-byte block devices; require `DISK ARM-WRITE N CONFIRM-WRITES` for writes.
- [x] Add MBR/GPT partition slices so filesystem-relative I/O cannot leave the selected partition.
- [x] Add XAPFS v1 persistent flat filesystem with two metadata tables/superblocks, generations, CRC32, copy-on-write extents, readback validation, and remount recovery.
- [x] Add explicit `PFS FORMAT` confirmation and `PFS MOUNT/UNMOUNT/LS/CAT/WRITE/RM` commands.
- [x] Add fake-disk host tests including data corruption and uncertain metadata-commit recovery.
- [ ] Validate ATA PIO and power-off/reboot persistence against disposable IDE VM disk images and compatible physical devices.

## 1.0.0-dev5 — Explicit RTL8139 network driver and IPv4 I/O

- [x] Add a polling RTL8139 (`10EC:8139`) driver with bounded device reset/TX polling, fixed RX/TX DMA buffers below 4 GiB, and explicit start/stop.
- [x] Do not bind other PCI NICs or start any physical NIC at boot.
- [x] Connect Ethernet, ARP, IPv4, and ICMPv4 Echo paths to the physical driver and a software loopback interface.
- [x] Add RX/TX counters, bounded RX ring validation, discard of ordinary errored frames, and own-MAC/broadcast/multicast filtering without promiscuous mode.
- [x] Distinguish RTL8139 TX DMA ownership (`OWN`) from successful transmission (`TOK`); never reuse a buffer before DMA completion.
- [x] Clear and verify PCI Bus Master Enable before freeing NIC DMA pages; quarantine buffers on uncertain stop.
- [x] Host-test software `PING 127.0.0.1` without physical NIC activation.
- [ ] Validate DMA ownership, RTL8139 RX/TX, ARP, and ICMP against a real compatible NIC or emulator.

## 1.0.0-dev6 — Network configuration and UDP services

- [x] Add `IFCONFIG` / `IP ADDR` interface display and static IPv4/netmask/optional gateway configuration.
- [x] Make static interface reconfiguration transactional: restore prior address and routes if route installation fails.
- [x] Add `ROUTE SHOW/ADD/DEL` and `PING IPV4` commands.
- [x] Add bounded DHCP Discover/Offer/Request/Acknowledgement client with server identity, client MAC, option and subnet validation.
- [x] Add DNS A resolver and bounded CNAME following with transaction ID, question, source server, packet bounds and compression-pointer validation.
- [x] Add 13 ASan/UBSan host test groups and a one-command `tools/run-host-tests.sh` runner, including RTL8139 status-bit checks.
- [x] Maintainer-reported dev6-E1000 VMware test: Intel 82545EM start/link up, DHCP lease, `PING 8.8.8.8`, and DNS A lookup.
- [ ] Validate RTL8139 and supported NICs on physical hardware; repeat network tests against controlled services.
- [ ] Revalidate the 8 MiB / one-core baseline with the expanded firmware, persistent storage and network stack.

## 1.0.0-dev6-E1000 — Intel 82545EM virtual NIC backend

- [x] Add an explicitly started polling backend for Intel 82545EM copper (`8086:100F`), while retaining the RTL8139 fallback.
- [x] Decode BAR0 without BAR-size writes, map the register aperture uncached, and reject unsupported BARs or MMIO ranges overlapping PMM-usable RAM.
- [x] Allocate fixed RX/TX descriptor and packet-buffer rings below 4 GiB; enable PCI Bus Master only after rings are initialized.
- [x] Validate RX descriptor completion/length/errors and TX completion/error status; quarantine DMA memory if Bus Master disable cannot be verified.
- [x] Add host tests for E1000 BAR and descriptor predicates.
- [x] Maintainer-reported dev6-E1000 VMware runtime: adapter start, link up, DHCP, public ICMP and DNS A lookup.
- [ ] Re-run those tests against the exact dev8 source and record ISO/runtime details.

## 1.0.0-dev7 — bounded TCP client transport

- [x] Add a synchronous TCP active-open transaction used by kernel clients: SYN/SYN-ACK, ACK validation, one bounded request segment, in-order receive, retransmission/time budgets, and best-effort FIN close.
- [x] Reject tuple-matching TCP segments with unexpected ACK numbers before accepting RST or payload.
- [x] Keep connection state and caller buffers bounded; do not allocate based on peer-controlled lengths.
- [x] Add deterministic host-side peer tests for handshake, request ACK, invalid-ACK rejection, segmented response, FIN and close.
- [ ] Replace the one-shot exchange helper with persistent socket objects, listen/accept, concurrent connections, a socket table, and a complete TCP reliability/congestion implementation.
- [ ] Validate TCP interoperability against real servers in VMware and on supported physical NICs.

## 1.0.0-dev8 — HTTP/1.0 and persistent download

- [x] Add bounded HTTP response parsing for `Content-Length`, `Transfer-Encoding: chunked`, and connection-close-delimited bodies.
- [x] Reject malformed status/header syntax, ambiguous framing, truncated bodies, invalid chunks/trailers, control bytes in chunk extensions, and non-200 status codes.
- [x] Add `DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME` and `HTTP GET URL FILE.NAME` over the bounded TCP client transport.
- [x] Resolve IPv4 literals or DNS A-record hostnames using the configured DNS resolver; preserve the case-sensitive URL path and destination filename.
- [x] Enforce a 4 KiB response-header limit, 64 KiB body limit, flat XAPFS destination names, an explicitly mounted writable volume, and bounded in-memory staging.
- [x] Compute a local SHA-256 content fingerprint, commit through XAPFS copy-on-write metadata, and read the committed file back for CRC32 consistency verification.
- [x] Refuse HTTPS, redirects, non-200 status, malformed/incomplete responses, unsupported encodings, oversized downloads, and storage states whose commit result is uncertain. Never execute downloaded files automatically.
- [x] Add host tests for HTTP framing, chunk parsing, URL/request handling, path-case preservation, HTTPS refusal, status handling, and XAPFS write gating.
- [ ] Run the exact dev8 ISO in VMware and test a real TCP connection and HTTP download against a controlled server; host mocks are not live network interoperability tests.

### Remaining before stable 1.0.0

- Add TLS/HTTPS with certificate-chain, hostname, validity-time and trust-anchor validation. Until then, HTTPS is rejected and plaintext HTTP must be treated as unauthenticated.
- Add persistent general-purpose socket objects, passive open (`listen`/`accept`), concurrent connections, socket reporting, congestion control, retransmission/recovery beyond the current bounded client path, and a secure initial-sequence-number source.
- Add redirect policy, resumable downloads, trusted remote digest/signature verification, and larger streaming downloads without exceeding the low-memory target. Keep the current 64 KiB bound until streaming and recovery are tested.
- Add TFTP only with explicit user activation, bounded block/retry handling, and safe destination commit.
- Expand NIC support only with documented controller-specific drivers and verified DMA ownership; current live backends are exact Intel 82545EM (`8086:100F`) and RTL8139 (`10EC:8139`). VMXNET3, other E1000 IDs, modern laptop NICs, USB NICs and Wi-Fi remain unsupported.
- Extend the current read-only AHCI backend with carefully validated write/flush support only after controller and DMA ownership testing; add NVMe/virtio/SCSI/USB backends and/or interoperable FAT support before claiming broad PC/VM compatibility. Current writable persistent storage remains experimental XAPFS on legacy ATA PIO only.
- Perform Windows PowerShell ISO build, VMware UEFI boot, real TCP/HTTP server interoperability, physical-device tests, XAPFS power-loss/durability tests, malformed packet and HTTP fuzzing, DMA fault injection, the 8 MiB / one-core / one-thread baseline, and independent privileged-I/O review.

### PCI discovery security boundary

The current scanner selects a configuration dword through I/O port `0xCF8`
and reads it from `0xCFC`. It does not write a device configuration register,
probe BAR sizes, enable bus mastering, map MMIO, allocate DMA buffers, or bind
drivers. It uses conventional 256-byte PCI configuration space only; PCIe ECAM
and extended capabilities are not implemented. See [`PCI_DISCOVERY.md`](PCI_DISCOVERY.md).

### 1.0.0 security defaults

- Network interfaces start **DOWN**. No DHCP, DNS, discovery, remote update, or
  other external traffic occurs automatically at boot. The user explicitly brings
  up an interface and starts a command.
- No listening TCP/UDP service is started by default. Incoming traffic is denied
  unless a future explicit service policy allows it.
- Unknown disks are never mounted or written automatically. New persistent media
  is discovered read-only; write access requires explicit device/volume selection.
- Downloaded data is untrusted. Validate URL and response lengths, enforce a
  configured maximum size, stage the complete bounded response, and commit only
  after valid HTTP framing. Read the committed file back before reporting local
  storage verification. Do not execute downloaded files automatically.
- No silent downgrade from HTTPS to HTTP. HTTPS remains unsupported until
  certificate-chain, hostname, validity-time and trust-anchor validation exist.
- A local SHA-256 fingerprint and XAPFS CRC32 read-back check do not authenticate
  the remote server or downloaded content against an active network attacker.
- If a driver, protocol, filesystem, or security check is incomplete, the command
  must report `UNSUPPORTED` or a specific error instead of claiming success.

## Later hardware and OS work

- [ ] USB HID keyboard support.
- [ ] ACPI power-off and firmware-independent reset.
- [ ] Separate address spaces, user-mode isolation, process scheduler, SMP-safe allocators, interrupt infrastructure, and TLB shootdowns.

## Security and reliability policy

- Safety and reliable behavior take priority over feature count and benchmark claims.
- New hardware discovery must validate every firmware-provided pointer, length,
  and table boundary before parsing it.
- Hardware identification and hardware activation are separate capabilities.
  A device may be listed as detected without its driver being initialized.
- Live network I/O is available only after an explicit supported NIC activation;
  no automatic external connections, DHCP/DNS startup, or background network
  services are enabled by default. Every driver/protocol path remains subject to
  bounded packet handling, timeouts, DMA ownership checks, and target validation.
- Preserve a low-resource test baseline, including the maintainer-reported
  8 MiB / one-core / one-thread configuration, while measuring actual memory
  use and behavior for each source revision.


## 1.0.0-dev9 — MBR Disk Manager and XAPFS v1 reliability

- [x] Add a separate MBR edit planner for blank/empty MBR initialization, 1 MiB-aligned primary partition creation, partition-entry deletion, and type-byte modification.
- [x] Keep GPT and extended/logical partitions read-only; reject malformed, overlapping, out-of-range and unsupported entries.
- [x] Show exact previews and require keyboard Y confirmation before any partition-table or PFS mutation.
- [x] Add `FDISK [DISK]` three-page report with disk overview, MBR partition entries, and unallocated gaps; retain PgUp/PgDn/Esc paging style.
- [x] Add `DISK INFO`, `DISK STATUS`, read-only full-range ATA READ VERIFY, `DISK DISARM-WRITE`, ATA flush-cache support gating, error/LBA counters and bounded software-reset attempt after timeout.
- [x] Add XAPFS v1 `PFS INFO`, `SPACE`, `CHECK`, `VERIFY`, `RENAME`; preserve the v1 on-disk format.
- [x] Add paged disk/PFS list and PFS CAT views; paging operates on cached scan/list results.
- [x] Add host tests for MBR edit plans, partition alignment, GPT/extended refusal, XAPFS rename/check, CRC failure and previous-superblock fallback.
- [ ] Run the exact dev9 Windows PowerShell ISO build and VMware UEFI boot.
- [ ] Test MBR modifications and XAPFS writes only on a disposable IDE VMDK; verify cold-power-cycle persistence and interrupted-write recovery.
- [ ] Test ATA READ VERIFY, flush-cache support and timeout-reset behavior on physical and virtual ATA devices.



## 1.0.0-dev11 — XAS v2, XAE v2 and XA-PAC

- [x] Add XAE2 36-byte header, code/data checksum, image/memory caps, and retain XAE v1 compatibility.
- [x] Add XAS v2 assembler support for comparison/conditional branches, CALL/RET, bounded private memory, keyboard polling, monotonic time, screen services, color and YIELD.
- [x] Add a whitelist-only VM host interface; guest bytecode cannot access kernel pointers, arbitrary ports, DMA, arbitrary files, network sockets or native code.
- [x] Add VM bounds, invalid-opcode/service, call-stack, branch, instruction-slice and private-memory host tests.
- [x] Write the XA-PAC game logic in `programs/PACMAN.XAS`: maze, player movement, wall collision, pellets, score, lives, chasing/patrol ghosts, collision and win/game-over states.
- [x] Integrate `PFS INSTALL PACMAN` with replacement preview and explicit confirmation; load the installed game from mounted XAPFS before XARFS fallback.
- [x] Update Windows build to assemble PACMAN.XAS and validate/embed a one-time installer payload; no automatic per-boot XARFS copy.
- [x] Add simulated keyboard/terminal integration test that executes the assembled game bytecode.
- [ ] Run the exact dev11 Windows PowerShell ISO build and boot the generated ISO in VMware UEFI.
- [ ] Test XAE v1 compatibility and v2 samples on XA-DOS; verify input, timing, colors and terminal restoration.
- [ ] Install XA-PAC to a disposable XAPFS IDE VMDK, play with real VMware keyboard/framebuffer, cold power off, remount and run the persistent copy.
- [ ] Test malformed XAE2 images, missing host services, out-of-bounds memory, infinite loops, invalid branches and failed PFS installer writes on target.
- [ ] Re-run network regression and the 8 MiB / one-core / one-thread resource baseline.

### XAE v2 security and application boundary

- XAE2 remains bytecode, not native machine code. Its private memory is capped at 8 KiB; CALL/RET stack is fixed at 64 entries; each non-yielding instruction slice is capped at 100,000 instructions.
- Keyboard is non-blocking; YIELD uses a bounded timer wait and starts a new VM instruction slice. It is not a preemptive scheduler and does not enable concurrent processes.
- Terminal, keyboard, time, and yield are the only guest host-service families. No generic filesystem, socket, raw port, MMIO, DMA, or kernel-pointer service is exposed.
- XA-PAC is a compact first implementation, not a pixel-perfect implementation of every classic arcade feature. Real VMware gameplay and persistent install are pending target validation.


## dev11-hotfix2
- [x] Add global 256-line terminal scrollback with PgUp/PgDn at the normal Shell prompt; retain existing per-report paging.
- [x] Fix PACMAN installer preflight so it refuses before confirmation when no writable XAPFS volume is mounted.
- [x] Improve disk write-arm diagnostics for unprobed devices versus missing FLUSH CACHE capability.
- [ ] Verify terminal scrollback on VMware framebuffer/PS2 keyboard and confirm command editing resumes correctly after returning from history.
- [ ] Verify PFS installer refusal and persistent XA-PAC install on a disposable IDE VMDK with reported FLUSH CACHE support.


## 1.0.0-dev12 — ATA IDENTIFY and write reliability

- [x] Add a pure IDENTIFY DEVICE parser for words 49, 60–61, 82–87 and 100–103, with word validity markers and optional IDENTIFY checksum verification.
- [x] Distinguish FLUSH CACHE (`0xE7`) and FLUSH CACHE EXT (`0xEA`); require the 48-bit feature report for the EXT command while keeping data transfers capped to LBA28.
- [x] Report native vs exposed capacity, write-cache support/enabled state, word-83/word-87 validity, raw capability words and selected flush opcode in `DISK INFO`.
- [x] Bound ATA waits, capture ERR/DF status, attempt one bounded SRST after command errors/timeouts, reselect master/slave after reset, and never automatically replay failed writes.
- [x] Require a valid flush command for explicit write arming; failed writes/flush/completion force read-only/faulted state and probe clears authorization.
- [x] Expand MBR commit tests for actual memory-backed create/delete/type writes, injected write failure and read-back mismatch. Preserve XAPFS format/write/remount and uncertain superblock recovery tests.
- [x] Document the hardware-vs-host-test boundary in `docs/ATA_RELIABILITY.md`.
- [ ] Run the exact dev12 Windows PowerShell ISO build and boot the generated ISO in VMware UEFI.
- [ ] On a disposable IDE VMDK, inspect raw IDENTIFY capabilities, verify whether FLUSH CACHE/EXT is truly reported, test MBR create/delete and XAPFS format/write/read/verify.
- [ ] Fully power off (not suspend), cold boot, re-probe/remount, and verify all committed data survives. Inject/observe write failure and confirm automatic read-only fallback.
- [ ] Repeat on a supported physical IDE/PATA device if available; do not infer broad ATA compatibility from a VMware test.


## 1.0.0-dev13 — DOS UI, SATA and storage lifecycle (implementation checkpoint)

- [x] Add a classic MS-DOS / early-PC text console banner, current-path prompt, status labels and keyboard-first command help; retain history, Tab completion and PgUp/PgDn scrollback.
- [x] Add classified XAPFS mount diagnostics and preserve an existing mounted filesystem when a candidate mount fails.
- [x] Refuse implicit replacement of an already-mounted volume; require explicit unmount before a new probe or mount.
- [x] Prevent `PFS FORMAT` from reinitializing the shared partition-slice object while any volume is mounted; reject hardware read-only targets.
- [x] Add read-only AHCI SATA discovery, IDENTIFY and bounded DMA reads behind the generic block interface. AHCI write/flush stays disabled.
- [x] Add XAPFS V2 CLEAN/DIRTY state, full-check recovery acknowledgement and V1 mount compatibility.
- [x] Add the application catalog / loader entry points and explicit XAE host-service boundary; document that ring-3 isolation and scheduling are not implemented.
- [x] Add `SYSINFO` / `DIAG` views for memory, storage, volume and application execution history.
- [x] Pass 26 ASan/UBSan host test groups, four XAS assembler tests, 39 strict freestanding C compilations and LLD link with zero undefined symbols.
- [ ] Complete the full disk lifecycle on target hardware: MBR editing, AHCI write/flush, clean unmount and cold-boot recovery. AHCI writes are intentionally not enabled in dev13.
- [ ] Run the exact Windows PowerShell ISO build and boot in VMware; test IDE and AHCI/SATA virtual disks.
- [ ] Test SATA/AHCI with physical devices and controller variants; test DMA timeout/ownership failure on target hardware.
- [ ] Run disposable-disk XAPFS V2 unclean-shutdown / cold-power-cycle tests and verify recovery behavior.
- [ ] Repeat the low-memory resource baseline and test application and diagnostics responsiveness.
