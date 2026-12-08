# XA-DOS

**An experimental, independent x86-64 command-line operating system.**
XA-DOS 1.0.0-dev15 builds on the dev14 text manager with a complete keyboard-driven DOS command catalog. F10 now exposes all implemented Shell command families in a two-pane category/command browser, including argument entry and explicit launcher confirmations for state-changing operations.

[简体中文文档](README.zh-CN.md)

> **Current development snapshot: 1.0.0-dev15 — experimental pre-release, not a stable release.** XA-DOS is an educational OS-development project. It is suitable for source study and virtual-machine experiments, not production systems, safety-critical devices, or real spacecraft.

XA-DOS is a freestanding kernel project, not a Linux distribution. It boots through the Limine boot protocol, is written primarily in freestanding C, targets x86-64, and provides its own text console, command interpreter, volatile filesystem, bootstrap memory managers, and a small bytecode runtime.

---

## Contents

- [Project status](#project-status)
- [Features in 1.0.0-dev15](#features-in-100-dev15)
- [Architecture](#architecture)
- [Source tree](#source-tree)
- [Build on Windows](#build-on-windows-1011)
- [Boot in VMware](#boot-in-vmware-workstation)
- [Shell reference](#shell-reference)
- [XARFS filesystem](#xarfs-filesystem)
- [XAS v2 and XA-PAC](#xas-v2-and-xa-pac)
- [Kernel interfaces](#kernel-interfaces)
- [Testing and verification](#testing-and-verification)
- [Known limitations](#known-limitations)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [License](#license)

## Project status

XA-DOS 1.0.0-dev15 is an experimental development snapshot, not the stable `1.0.0` release. This iteration completes the F10 command manager: a left category pane and right command pane, independent focus, scrolling, command descriptions, argument entry and extra confirmation for state-changing commands. The F10 catalog is backed by `kernel/shell/command_catalog.c`; selected entries are dispatched through the ordinary Shell parser rather than a second set of subsystem implementations.

For this dev15 source, the development-container run passed 29 ASan/UBSan host test groups and four XAS assembler tests. All 41 freestanding kernel C translation units compiled for `x86_64-unknown-none-elf` with `-Wall -Wextra -Werror`; LLD linked a 230,328-byte ELF64 kernel, and `nm -u` reported no undefined symbols. Clang static analysis of the changed TUI, catalog and Shell modules completed without diagnostics. These results do not establish Windows ISO, VMware or physical-hardware behavior; the exact Windows PowerShell ISO build and VMware UEFI boot remain to be verified on the target machine.

The current source continues to include passive SMBIOS/ACPI and PCI discovery, IDE/PATA ATA PIO, AHCI SATA read-only DMA reads, MBR partition editing, XAPFS V1/V2, Intel 82545EM/E1000 and RTL8139 network backends, IPv4/ICMP, DHCP/DNS, a bounded synchronous TCP client, and plaintext HTTP download. Earlier user-reported VMware E1000 networking results apply to the earlier dev6-E1000 build and are not proof of dev15 hardware behavior.

**Important limitations:** XAE v1 remains loadable and XAE v2 adds bounded private memory plus whitelisted terminal/keyboard/time services. `YIELD` is cooperative timer wait, not preemptive multitasking. The application subsystem separates executable files, loader, VM, and host services, but guest code still runs synchronously in kernel address space; there is no ring-3 or per-process address-space isolation. XAPFS V2 is still a flat experimental filesystem, not a journaled filesystem or a universal power-loss guarantee. AHCI remains hardware read-only in dev15; legacy PIO is the only backend with the existing explicitly authorized write path. See [`docs/DEV15_UI.md`](docs/DEV15_UI.md), [`docs/DEV15_TESTING.md`](docs/DEV15_TESTING.md), and the inherited storage baseline in [`docs/DEV13_DESIGN.md`](docs/DEV13_DESIGN.md).

## Features in 1.0.0-dev15

### Complete DOS Command Manager

- `MENU` / `DESKTOP` or F10 opens seven categories and 80 canonical launch entries: System (13), Files (13), Storage (27), Network (14), Applications (8), Hardware (3) and Power (2).
- The right pane contains canonical launch entries for the implemented Shell command families, including DISK/PFS operations, networking, file operations, app loading and diagnostics. Command aliases remain available through Shell Tab completion without duplicating equivalent menu rows. `MENU` / `DESKTOP` are intentionally excluded to avoid recursively launching the manager already on screen.
- Initial focus is the right command pane. Up/Down selects commands; Left/Right and Tab move focus between panes; Up/Down in the left pane changes category; PgUp/PgDn scrolls the command list; Enter opens a selected command.
- Commands with parameters open an editor with insertion, Backspace and Left/Right cursor movement. State-changing commands have an extra Y confirmation before the normal Shell handler runs.
- The manager retains VGA-style 16-colour text, printable ASCII borders, reverse-video selection, 80x25 baseline layout and compact/larger framebuffer modes. No mouse or third-party UI runtime is required.
- The menu remains a launcher: it reuses the existing Shell command parser and storage/network/filesystem safety checks. It does not silently run `DISK PROBE`, mount or format media on entry.

### Storage and system features inherited from dev13

### DOS-inspired console and system tools

- Startup banner and current-path prompt use a restrained classic PC / MS-DOS-inspired text style; command history, Tab completion, and global PgUp/PgDn scrollback remain keyboard-operated.
- `SYSINFO` summarizes architecture, memory, virtual memory, controllers, disks, and mounted XAPFS state. `DIAG` adds recent application execution history.
- `APP LIST`, `APP RUN FILE.XAE`, `APP INFO FILE.XAE`, and `APP PS` expose an application catalog, loader, image validation, and bounded execution history.

### Storage and XAPFS

- The mount path reports invalid geometry, read I/O, missing superblock, table CRC, metadata, unsupported format version, no partition, missing partition index, and partition-table errors separately.
- A failed candidate mount does not replace a currently mounted filesystem. A second mount and `DISK PROBE` are refused until the volume is explicitly unmounted. Blank disks without partitions are reported as such; the system does not invent a mountable volume or format automatically.
- New formats use XAPFS V2 with CRC-protected `CLEAN` / `DIRTY` state markers. Dirty V2 volumes mount recovery-locked; a full `PFS CHECK` and explicit `PFS RECOVER CONFIRM` are required before recovery acknowledgement. V1 remains mountable.
- Filename matching is ASCII case-insensitive while preserving stored case. See [`docs/XAPFS.md`](docs/XAPFS.md).

### SATA / AHCI (read-only)

- PCI AHCI controller validation, BAR5/MMIO checks, SATA link and ATA signature detection, DMA range validation, IDENTIFY, and bounded one-sector LBA28/LBA48 DMA reads are implemented behind the common block interface.
- AHCI disks remain non-writable and cannot be formatted in dev15. `DISK VERIFY` reports READ VERIFY as unsupported rather than a media fault. One AHCI controller and 512-byte logical sectors are supported by the current implementation; no hot-plug or SATA write/flush path is enabled.

### Existing ATA PIO, XAE and XA-PAC

- The IDE/PATA PIO backend retains IDENTIFY validity and checksum parsing, FLUSH CACHE / EXT capability selection, bounded command recovery, read-back verification, and explicit write authorization. Uncertain write or flush state fails closed to read-only.
- XAS v2 / XAE v2 retains its 36-byte image header, checksum, 16 KiB image limit, bounded private VM memory, 64-entry call stack, bounded host services, and instruction-slice budget. XAE v1 remains supported.
- `PFS INSTALL PACMAN` requires a mounted writable XAPFS volume and explicit confirmation; installed games run from the persistent volume. The embedded PACMAN binary is an installation payload, not a per-boot RAM copy.


### ATA and persistent-storage reliability

- Parse ATA IDENTIFY words 49, 60–61, 82–87 and 100–103; validate word-83 / word-87 validity markers and an optional IDENTIFY checksum when the device advertises it.
- Distinguish FLUSH CACHE (`0xE7`) from FLUSH CACHE EXT (`0xEA`); the latter is accepted only when LBA48 and the command are reported. The current PIO transfer path remains LBA28-only and never exposes sectors above that limit.
- Bound ATA command polling, capture ATA error status, attempt one bounded software reset after command errors/timeouts, reselect the device after reset, and never replay a failed write automatically.
- Keep disks read-only until explicitly armed after probe and verified flush-command capability. Any uncertain write/flush/completion result forces the disk to read-only/faulted state.
- Verify MBR writes by reading back and comparing the complete sector; retain XAPFS V1 compatibility and add V2 dirty-state recovery gates with copy-on-write, dual-superblock generations and CRC validation.
- See [`docs/ATA_RELIABILITY.md`](docs/ATA_RELIABILITY.md). These are source/host-test improvements; real ATA controller timing and cold-power-cycle durability still require disposable-VM testing.

### XAS v2, XAE v2 and XA-PAC

- XAS v2 assembler emits `XAE2` images with a 36-byte header, FNV-1a checksum, an image limit of 16 KiB, and a declared private memory area limited to 8 KiB. XAE v1 images remain loadable by the legacy interpreter.
- Add integer comparison and conditional branches, bounded private-memory byte loads/stores, a fixed 64-entry call stack, non-blocking keyboard polling, monotonic time, terminal clear/position/character/color services, and `YIELD`.
- The VM enforces register, operand, code/data, private-memory, call-stack, host-service and instruction-slice bounds. Guest bytecode cannot access kernel pointers, port I/O, DMA, arbitrary files, sockets or native machine code.
- Add `programs/PACMAN.XAS`, a playable keyboard-controlled maze game with wall collision, dot collection, score, lives, one chasing ghost and one patrol ghost, win/game-over states, and Escape exit.
- `PgUp` / `PgDn` at the normal Shell prompt scroll a bounded 256-line terminal history; any other key returns to the live prompt. Existing report-specific pagers keep their own paging. `CLS` clears the history.
- Run `DISK PROBE` before using disk numbers or arming writes. Write arming is refused if the device is unprobed or does not report a valid FLUSH CACHE or FLUSH CACHE EXT command.
- `PFS INSTALL PACMAN` first requires an actually mounted writable XAPFS volume, then previews and confirms installation of `PACMAN.XAE` to the currently mounted writable XAPFS volume. `PACMAN` and `RUN PACMAN.XAE` load the persistent XAPFS copy first. After reboot, the same XAPFS volume must be probed and mounted before playing.
- Game logic is XAS bytecode. Terminal and keyboard operations use a small kernel-hosted service whitelist. `YIELD` waits through the PIT timer and resets the VM slice budget; it does not schedule another process.

### Boot, console, and shell

- Limine boot protocol, x86-64 ELF kernel, RGB framebuffer text console, polling PS/2 set-1 keyboard, PIT timing, and PC speaker.
- Up/Down command history, Tab completion, and keyboard-only `HW`, `PCI`, `FDISK`, disk and PFS paged views. `PgUp` / `PgDn` page; `Esc` returns to the shell.
- `FWINFO` displays parsed SMBIOS and ACPI summary fields. Firmware pointers, physical table ranges, lengths, and checksums are validated before parsing.

### Hardware, storage and networking

- Passive PCI enumeration and SMBIOS/ACPI parsing. IDE/PATA ATA PIO and a separate read-only SATA/AHCI backend; disks start read-only.
- MBR `FDISK` with preview-confirmed initialization, aligned primary partition create/delete/type changes; GPT and extended partitions remain read-only/refused.
- Experimental XAPFS V1/V2 persistent flat filesystem with dual metadata tables/superblocks, copy-on-write extents, CRC32 checks and a V2 dirty-state recovery gate. No directories or journal.
- Intel 82545EM/E1000 (`8086:100F`) and RTL8139 (`10EC:8139`) are the only physical NIC backends. Interfaces start down and require explicit `NET START`.
- IPv4/ARP/ICMP, DHCP initial lease, DNS A/CNAME resolution, bounded synchronous TCP client exchange, and plaintext HTTP/1.0 download to an explicitly mounted writable XAPFS volume (64 KiB body cap).

### Still not implemented or not validated

- General concurrent sockets, listen/accept, TLS/HTTPS, authenticated downloads, redirects, resumable downloads, TFTP, IPv6, Wi-Fi and broad modern NIC compatibility.
- AHCI writes/flush, NVMe, SCSI, virtio-blk, USB mass storage, FAT32/exFAT/NTFS, XAPFS directories, journaling, encryption, or automatic mounting.
- User-mode isolation, process scheduler, SMP, ACPI power-off, and real multitasking.
- Exact dev15 Windows PowerShell ISO build, VMware boot, SATA/AHCI runtime, cold-power-cycle recovery, XA-PAC interactive runtime, persistent install, and the 8 MiB / one-core / one-thread baseline still require target validation.

## Architecture

```text
                         Windows 10 / 11 host
     +-------------------------------------------------------+
     | PowerShell build.ps1                                  |
     |                                                       |
     | Clang --------------------> freestanding C objects    |
     | LLD ----------------------> build/kernel.elf           |
     | Limine assets + xorriso --> build/XA-DOS.iso           |
     | Python 3 xaecc.py --------> optional .XAE binaries     |
     +-------------------------------------------------------+
                                      |
                                      v
                         VMware UEFI virtual CD/DVD
                                      |
                                      v
                                  Limine
                                      |
                                      v
                         XA-DOS x86-64 kernel
       +----------------+----------------+-------------------+
       | Framebuffer    | PS/2 keyboard  | PIT / PC speaker  |
       +----------------+----------------+-------------------+
       | Shell          | XARFS RAM FS   | XAE / XA-VM       |
       +----------------+----------------+-------------------+
       | PMM            | Kernel heap    | Current-CR3 VMM   |
       +----------------+----------------+-------------------+
```

The current boot sequence is approximately:

1. Limine loads `boot/kernel.elf` and supplies framebuffer, memory-map, and HHDM responses.
2. The kernel disables interrupts during early initialization and starts serial logging.
3. The framebuffer console, PS/2 keyboard polling, and PIT timer are initialized.
4. PMM is initialized from Limine usable ranges; a PMM/heap self-test runs.
5. The VMM mapping self-test runs against the current address space.
6. The firmware parser builds a cached SMBIOS/ACPI summary; the network stack initializes only the software loopback interface. No physical NIC or disk write is started.
7. XARFS is initialized and creates `README.TXT` and `SYSTEM/VERSION.TXT`; XAE runtime registers the embedded `HELLO.XAE` file.
8. The startup tone plays and the command interpreter starts. Legacy ATA probing and E1000/RTL8139 activation remain user initiated.

## Source tree

```text
XA-DOS/
├── .github/                 GitHub issue and pull-request templates
├── docs/                    Architecture and subsystem documentation
│   ├── GITHUB_RELEASE.md
│   ├── HARDWARE_INSPECTOR.md
│   ├── PCI_DISCOVERY.md
│   ├── FIRMWARE.md
│   ├── NETWORKING.md
│   ├── TCP_SOCKET.md
│   ├── HTTP_DOWNLOAD.md
│   ├── INTEL_E1000.md
│   ├── BLOCK_STORAGE.md
│   ├── XAPFS.md
│   ├── KERNEL_API.md
│   ├── MEMORY.md
│   ├── TERMINAL.md        Shell scrollback controls and resource bounds
│   ├── ROADMAP.md
│   ├── TESTING.md
│   ├── XAE.md
│   ├── XA-PAC.md
│   ├── XARFS.md
│   ├── XAS.md
│   └── XA-PAC.md
├── include/
│   ├── limine_min.h         Minimal Limine request declarations
│   ├── xa.h                 Core, console, keyboard, timer, speaker APIs
│   ├── xa_hwinfo.h          Passive hardware-report API
│   ├── xa_firmware.h        SMBIOS/ACPI discovery API
│   ├── xa_pci.h             Bounded PCI discovery API
│   ├── xa_rtl8139.h         Explicit RTL8139 driver API
│   ├── xa_rtl8139_status.h  Tested RTL8139 descriptor-status helpers
│   ├── xa_e1000.h           Explicit Intel 82545EM/E1000 driver API
│   ├── xa_e1000_status.h    Tested E1000 BAR/descriptor validation helpers
│   ├── xa_net.h             Packet parsing/building API
│   ├── xa_net_state.h       Interface, route, and ARP data models
│   ├── xa_net_stack.h       Ethernet/IPv4/ICMP/UDP/TCP client stack API
│   ├── xa_http.h            HTTP response parser and download API
│   ├── xa_sha256.h          SHA-256 fingerprint API
│   ├── xa_dhcp.h / xa_dns.h DHCP and DNS client APIs
│   ├── xa_block.h / xa_ata.h Block/partition and legacy ATA APIs
│   ├── xa_pfs.h             Persistent XAPFS API
│   ├── xa_exec.h / xa_vm.h XAE v1/v2 runtime and guest host-service API
│   ├── xa_fs.h              XARFS API
│   ├── xa_tui.h             DOS text UI launcher API
│   ├── xa_command_catalog.h Canonical command/category metadata
│   └── xa_memory.h          PMM, heap, and VMM APIs
├── kernel/
│   ├── arch/x86_64/         Port I/O and PCI CF8/CFC config backend
│   ├── drivers/             PS/2, serial, PC speaker/PIT, RTL8139, Intel E1000
│   ├── hardware/            CPUID, PCI scan, SMBIOS and ACPI parsers
│   ├── net/                 Ethernet, ARP, IPv4, ICMP, UDP, TCP client, DHCP, DNS, HTTP
│   ├── crypto/              SHA-256 implementation
│   ├── storage/             ATA PIO, block layer, MBR/GPT and partition slices
│   ├── exec/                XAE v1/v2 interpreters and PACMAN install payload
│   ├── fs/                  XARFS RAM filesystem and persistent XAPFS
│   ├── memory/              Memory map, PMM, heap, VMM
│   ├── shell/               Shell, DOS TUI, shared command catalog, HW/PCI, disk/PFS and network commands
│   ├── main.c               Limine requests and kernel initialization
│   └── terminal.c           Framebuffer console and bitmap font
├── programs/
│   ├── COUNT.XAS            XA-VM loop example
│   ├── HELLO.XAS            XAE compatibility example
│   └── PACMAN.XAS           XA-PAC interactive maze game
├── tests/                   Host-side hardware, keyboard, PCI, network, and storage tests
│   └── host/
├── tools/
│   ├── xaecc.py             XAS v2-to-XAE v2 assembler (legacy source compatibility)
│   └── xae2inc.py           Validated XAE-to-C-include converter
├── build.ps1                Windows PowerShell ISO build script
├── limine.conf              Limine boot menu entry
├── linker.ld                x86-64 kernel linker script
├── LICENSE
├── README.md
└── README.zh-CN.md
```

`build/`, `tools/limine-cache/`, object files, ELF files, ISOs, Python caches, and generated `.XAE` files are build artifacts and are excluded by `.gitignore`.

## Build on Windows 10/11

The supported build path is Windows PowerShell. **WSL, Ubuntu, GCC, NASM, and a Linux VM are not required to build the kernel.** NASM is not used by XAS/XAE: XAS is assembled into XA-VM bytecode by the Python tool described below.

### Required tools

| Tool | Purpose | Notes |
|---|---|---|
| Windows PowerShell | Runs `build.ps1` | Windows PowerShell 5.1 or PowerShell 7 should work; the target project setup uses Windows 10/11. |
| LLVM for Windows | C compilation and ELF linking | Must provide `clang.exe` and `ld.lld.exe`; the script checks PATH and `C:\Program Files\LLVM\bin`. |
| xorriso | Creates the optical ISO | Commonly installed from the MSYS2 `xorriso` package. |
| cygpath | Converts Windows paths for MSYS2 xorriso | The script looks beside `xorriso.exe`, then at `C:\msys64\usr\bin\cygpath.exe`. |


**Unicode project paths:** the build script temporarily decodes `cygpath` output as UTF-8 and round-trips the converted path before invoking xorriso. A project under a path such as `D:\下载\XA-DOS` should therefore work with Windows PowerShell 5.1. If a custom MSYS2 environment uses a different locale or the round-trip check fails, move the repository to an ASCII-only path such as `D:\XA-DOS` and rebuild.
| Windows `tar.exe` | Extracts the Limine archive | Included on current Windows 10/11 installations. |
| Internet access | First Limine download | The official Limine binary release is fetched if the local cache is not populated. |
| Python 3 | Required by the dev15 build | The build assembles `programs/PACMAN.XAS` and generates the validated `pacman.inc` installer payload. |

For the setup used during development, the common paths are:

```text
C:\Program Files\LLVM\bin\clang.exe
C:\Program Files\LLVM\bin\ld.lld.exe
C:\msys64\usr\bin\xorriso.exe
C:\msys64\usr\bin\cygpath.exe
```

Make sure LLVM and xorriso are on PATH, or pass explicit executable paths to the script.

### Build command

Open PowerShell in the repository root (the directory containing `build.ps1`):

```powershell
Set-ExecutionPolicy -Scope Process Bypass -Force
.\build.ps1
```

The execution-policy change applies only to the current PowerShell process. It does not change the machine-wide policy.

The script compiles all 41 C translation units for `x86_64-unknown-none-elf` in this dev15 snapshot:

```text
kernel/main.c
kernel/arch/x86_64/io.c
kernel/arch/x86_64/pci_config.c
kernel/drivers/serial.c
kernel/drivers/keyboard.c
kernel/drivers/speaker.c
kernel/drivers/rtl8139.c
kernel/drivers/e1000.c
kernel/terminal.c
kernel/hardware/hwinfo.c
kernel/hardware/firmware.c
kernel/hardware/pci_scan.c
kernel/net/packet.c
kernel/net/state.c
kernel/net/stack.c
kernel/net/dhcp.c
kernel/net/dns.c
kernel/net/http.c
kernel/net/http_client.c
kernel/crypto/sha256.c
kernel/storage/block.c
kernel/storage/partition.c
kernel/storage/partition_edit.c
kernel/storage/ata_identify.c
kernel/storage/ata_pio.c
kernel/storage/ahci.c
kernel/storage/ahci_spec.c
kernel/memory/memmap.c
kernel/memory/pmm.c
kernel/memory/heap.c
kernel/memory/vmm.c
kernel/fs/ramfs.c
kernel/fs/pfs.c
kernel/exec/xae.c
kernel/exec/xae_vm.c
kernel/shell/shell.c
kernel/shell/tui.c
kernel/shell/command_catalog.c
kernel/shell/pci_command.c
kernel/shell/storage_command.c
kernel/shell/network_command.c
```

The build uses freestanding C11 flags, disables the red zone and floating-point/SIMD code generation, and links with `linker.ld` through `ld.lld`.

### Optional build arguments

```powershell
# Remove the build directory first, then rebuild.
.\build.ps1 -Clean

# Specify tools explicitly when they are not on PATH.
.\build.ps1 `
    -ClangPath "C:\Program Files\LLVM\bin\clang.exe" `
    -LldPath "C:\Program Files\LLVM\bin\ld.lld.exe" `
    -XorrisoPath "C:\msys64\usr\bin\xorriso.exe"
```

`-Clean` removes only the repository's `build/` directory. It does not remove `tools/limine-cache/`.

### Limine download and cache

If the cache does not already contain the required Limine boot files, `build.ps1` queries the official Limine GitHub releases API, downloads the binary archive, and checks the SHA-256 digest when GitHub supplies one. Extracted files are searched recursively and staged under `build/iso-root/`. The cache is stored at `tools/limine-cache/` and is intentionally not committed.

### Build output and boot-image scope

A successful build creates:

```text
build\kernel.elf
build\iso-root\...
build\XA-DOS.iso
```

The current xorriso recipe creates an **optical ISO** with BIOS and UEFI optical boot entries. It deliberately does not run `limine bios-install`: that post-processing step is not applicable to this optical-only image without the appended EFI/GPT partition layout. The current primary test target is VMware UEFI CD/DVD boot. Do not treat this ISO as a verified USB/GPT hybrid image.

## Boot in VMware Workstation

Suggested virtual machine settings:

| Setting | Value |
|---|---|
| Guest OS family | Linux |
| Guest version | Other Linux 6.x kernel 64-bit, or closest available Other 64-bit option |
| Firmware | UEFI |
| Secure Boot | Disabled |
| Memory | 2 GiB recommended |
| CPU | 2 virtual cores |
| CD/DVD | `build\XA-DOS.iso`, connected at power on |
| Network | Interfaces start down. `NET START` prefers Intel 82545EM/E1000 (`8086:100F`) and falls back to RTL8139 (`10EC:8139`); VMXNET3 and other NICs remain unsupported. |
| Virtual disk | Legacy IDE only for ATA PIO tests; attach a disposable IDE disk image, never a valuable or host system disk |

The ISO is designed for testing from the virtual optical drive. If boot fails, record the VMware firmware mode, Secure Boot setting, exact ISO path, and visible error screen.

## Shell reference

The prompt shows the current XARFS directory, for example:

```text
OS:\>
OS:\SYSTEM>
OS:\NOTES>
```

Commands are case-insensitive. The command line accepts up to 127 characters. Arguments are separated by spaces/tabs; filenames containing spaces are not supported by the current shell parser.

### Built-in commands

| Command | Syntax | Description |
|---|---|---|
| `HELP`, `?` | `HELP` | Show built-in commands. |
| `VER`, `VERSION` | `VER` | Show XA-DOS version and runtime identifiers. |
| `ECHO` | `ECHO text` | Print the remaining argument text. |
| `CLS`, `CLEAR` | `CLS` | Clear the framebuffer console. |
| `MEM`, `MEMMAP` | `MEM` | Show PMM page counts, free RAM estimate, HHDM offset, and 64 GiB physical-address limit. |
| `HW` | `HW` | Show a four-page, passive hardware report with CPUID, PMM, framebuffer, and PCI scan summary. |
| `PCI` | `PCI` | List PCI functions (BDF, numeric vendor/device IDs, class/subclass); eight entries per page. Enumeration is read-only. |
| `FWINFO` | `FWINFO` | Show parsed SMBIOS and ACPI summary. |
| `SYSINFO` / `DIAG` | `SYSINFO`, `DIAG` | Summarize memory, virtual memory, storage controllers/devices, mounted XAPFS and recent application execution state. |
| `APP` / `APPS` | `APP LIST`, `APP RUN FILE.XAE`, `APP INFO FILE.XAE`, `APP PS` | List applications, validate executable metadata, run XAE bytecode, or view recent execution history. This is not a scheduler task list. |
| `FDISK` | `FDISK [N]`, `FDISK INIT N`, `FDISK CREATE N TYPE SIZE_MIB`, `FDISK DELETE N PART`, `FDISK TYPE N PART TYPE` | Preview and confirm MBR primary-partition edits; GPT remains read-only. Reports use PgUp/PgDn/Esc. |
| `DISK` | `DISK PROBE`, `DISK LIST`, `DISK INFO N`, `DISK STATUS N`, `DISK PARTITIONS N`, `DISK VERIFY N`, `DISK ARM-WRITE N CONFIRM-WRITES`, `DISK DISARM-WRITE N` | Inspect IDE/PATA and read-only AHCI disks; only supported PIO devices have the explicitly armed write path. |
| `PFS` | `PFS INFO`, `SPACE`, `CHECK`, `VERIFY`, `FORMAT`, `MOUNT`, `UNMOUNT`, `LS`, `CAT`, `WRITE`, `RM`, `RENAME`, `INSTALL PACMAN` | Manage XAPFS v1/v2 and install XA-PAC; long listings/file views use PgUp/PgDn/Esc. Mutations show previews and require confirmation. |
| `NET` | `NET START` / `NET STOP` | Explicitly start/stop a supported Intel 82545EM/E1000 or RTL8139 network device. |
| `IFCONFIG`, `IP` | `IFCONFIG`, `IP ADDR` | Show interfaces; configure IPv4 with `IFCONFIG ETH0 INET ...`. |
| `ROUTE` | `ROUTE SHOW / ADD / DEL` | Show or update IPv4 route entries. |
| `PING` | `PING IPV4` | Send one ICMPv4 Echo request. |
| `DHCP` | `DHCP [INTERFACE]` | Obtain an initial DHCP lease. |
| `DNS`, `NSLOOKUP` | `DNS NAME [SERVER-IP]` | Resolve an IPv4 A record. |
| `DOWNLOAD` | `DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME` | Download up to 64 KiB over plaintext HTTP into a mounted writable XAPFS volume. HTTPS is refused. |
| `HTTP` | `HTTP GET URL FILE.NAME` | Alias for the bounded HTTP/1.0 downloader. |
| `HEAP` | `HEAP` | Show active kernel heap allocation/page counters. |
| `VMSTAT` | `VMSTAT` | Show current CR3 and 4 KiB page size; explicitly reports that the address space is shared. |
| `BEEP` | `BEEP` | Play a 250 ms PC-speaker tone. |
| `DIR`, `LS` | `DIR [path]` | List the current directory or a target path. If the target is a file, show its size. |
| `CD` | `CD [path]` | Change directory; without a path, print the current directory. |
| `PWD` | `PWD` | Print the current XARFS path. |
| `MKDIR` | `MKDIR path` | Create a directory. |
| `TOUCH` | `TOUCH path` | Create an empty file if it does not exist. |
| `WRITE` | `WRITE file text` | Create or overwrite a text file with the remaining text. |
| `APPEND` | `APPEND file text` | Append text; a newline is inserted first when the existing file is non-empty and does not already end in newline. |
| `CAT`, `TYPE` | `CAT file` | Print a file's contents. |
| `RM`, `DEL`, `ERASE` | `RM file` | Delete a file. |
| `RMDIR` | `RMDIR directory` | Delete an empty directory. |
| `TREE` | `TREE [path]` | Recursively display a directory tree. |
| `DF` | `DF` | Show XARFS node and payload use; this is RAM filesystem accounting, not disk free space. |
| `RUN` | `RUN file.XAE` | Load and synchronously execute XAE v1 or v2 bytecode (mounted XAPFS first, then XARFS). |
| `PACMAN` | `PACMAN` | Run the XA-PAC game installed as `PACMAN.XAE` on mounted XAPFS. |
| `XAEINFO` | `XAEINFO file.XAE` | Validate and show XAE v1/v2 header information. |
| `PS` | `PS` | Show the most recent eight XAE execution records. This is not a scheduler or Unix process table. |
| `HISTORY` | `HISTORY` | Show stored command history. |
| `CLEARHIST` | `CLEARHIST` | Clear command history. |
| `OS:` | `OS:` | Return to the root of the `OS:` volume. |
| `SHUTDOWN`, `POWEROFF` | `SHUTDOWN` | Halt the CPU and display a safe-to-turn-off message. It does not perform ACPI power-off. |
| `REBOOT`, `RESTART` | `REBOOT` | Request a reset through the 8042 keyboard-controller interface, then halt if control returns. |

### Keyboard controls

| Key | Behavior |
|---|---|
| Printable keys | Append a character to the end of the input line. |
| `Backspace` | Delete the last character. If the line is empty, play a short beep. |
| `Up` | Recall an older command from the 16-entry history. |
| `Down` | Move forward through history; after the newest entry, restore the draft that was being typed. |
| `Tab` | Complete a built-in command in command position; otherwise complete an XARFS path component. |
| `Left` / `Right` | Not implemented for line editing; currently produce a short beep. |
| `PgUp` / `PgDn` | At the normal Shell prompt, scroll the bounded 256-line terminal output history by one screen page. In `HW`, `PCI`, `FDISK`, disk/PFS reports, move between that view’s own cached pages. |
| Any other key while viewing terminal history | Return to the live Shell prompt; the key is then processed normally. |
| `Esc` | Exit a paged report/viewer or XA-PAC and return to the shell. |
| `Caps Lock` / `Shift` | Basic US keyboard-map handling. |

Command history and the 256-line terminal scrollback are held in RAM and are lost on reboot. `CLS` clears terminal scrollback. Consecutive duplicate commands (case-insensitive) are not stored twice.

### Example session

```text
OS:\> VER
OS:\> LS
OS:\> CAT README.TXT
OS:\> MKDIR NOTES
OS:\> CD NOTES
OS:\NOTES> TOUCH TODO.TXT
OS:\NOTES> WRITE TODO.TXT Implement a block device.
OS:\NOTES> APPEND TODO.TXT Add persistent storage later.
OS:\NOTES> CAT TODO.TXT
OS:\NOTES> CD ..
OS:\> TREE
OS:\> DF
OS:\> MEM
OS:\> HEAP
OS:\> VMSTAT
OS:\> HISTORY
```

## XARFS filesystem

XARFS 0.1 is a **volatile RAM filesystem** initialized on every boot. It is not a disk format and does not preserve changes after reboot. XA-DOS dev13 separately provides XAPFS v1/v2 on explicitly selected partitions; see [`docs/XAPFS.md`](docs/XAPFS.md). XAPFS is not mounted as a drive-letter replacement for `OS:`.

### Capacity and path rules

| Property | Current limit/behavior |
|---|---|
| Root volume | `OS:\` |
| Node slots | 64 total including root; up to 63 allocatable entries |
| Name length | 1–23 characters |
| Path length | At most 127 characters plus NUL |
| File payload | 4096 bytes maximum per file |
| Lookup | ASCII case-insensitive |
| Separators | Both `/` and `\` |
| Relative paths | Relative to current working directory |
| Absolute paths | `OS:\...` or a path beginning with `/` |
| Special components | `.` and `..` |
| Other drives | Not supported; `B:` through `Z:` are not mounted |

The node table and file payload arrays are statically reserved in kernel BSS. All 64 nodes have a file-data buffer, including directory nodes; node capacity is fixed rather than dynamically grown.

### Filesystem examples

```text
OS:\> MKDIR PROJECT
OS:\> CD PROJECT
OS:\PROJECT> TOUCH README.TXT
OS:\PROJECT> WRITE README.TXT XA-DOS test file.
OS:\PROJECT> APPEND README.TXT A second line.
OS:\PROJECT> CAT README.TXT
OS:\PROJECT> PWD
OS:\PROJECT> CD ..
OS:\> TREE
OS:\> RM PROJECT\README.TXT
OS:\> RMDIR PROJECT
```

`WRITE` takes the first whitespace-delimited token as the path and treats the remainder of the command line as content. `APPEND` follows the same parsing rule. Quoted paths and filenames containing spaces are not supported in this revision. `RMDIR` only removes empty directories.

### Kernel binary-file API

The kernel can store executable images and other binary payloads without passing through the text shell commands:

```c
xa_fs_result_t xa_fs_write_bytes(const char *path,
                                 const void *data,
                                 size_t size);

xa_fs_result_t xa_fs_read_bytes(const char *path,
                                void *buffer,
                                size_t capacity,
                                size_t *size_out);
```

The complete public XARFS declarations and result codes are in [`include/xa_fs.h`](include/xa_fs.h) and [`docs/XARFS.md`](docs/XARFS.md).

## XAS v2, XAE v2 and XA-PAC

XAS is the human-readable source language for the XA-VM. `tools/xaecc.py` is a host-side Python 3 assembler; it emits XAE v2 bytecode, not x86-64 machine code. The runtime retains backward loading support for XAE v1 images.

### Compile XAS

```powershell
New-Item -ItemType Directory -Force .\build | Out-Null
python .\tools\xaecc.py .\programs\HELLO.XAS .\build\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\build\COUNT.XAE
python .\tools\xaecc.py .\programs\PACMAN.XAS .\build\PACMAN.XAE
Format-Hex .\build\PACMAN.XAE
```

The first four bytes of a new image are `XAE2`. The assembler checks instruction operands, labels, relative branches, data length and the declared private-memory size. The complete image is limited to 16 KiB; private VM memory is limited to 8 KiB.

### XAS v2 example

```asm
; Small interactive program. See programs/PACMAN.XAS for a complete game.
MEMORY 128
START:
    CLS
    PRINTLN "XA-VM V2 READY"
    KEYPOLL R0
    CMPI R0, 27
    JE DONE
    YIELD 20
    JMP START
DONE:
    PRINTLN "EXIT"
    HALT
```

XAS v2 adds screen/terminal operations (`CLS`, `LOCATE`, `PUTCHAR`, `COLOR`), keyboard polling (`KEYPOLL`), monotonic time (`TIME`), cooperative wait (`YIELD`), integer comparison and branches (`CMP`, `CMPI`, `JE`, `JNE`, `JLT`, `JGT`), a fixed call/return stack, and bounded private-memory byte operations (`LOAD8`, `STORE8`, `LOAD8I`, `STORE8I`). Eight 64-bit registers are available. `YIELD` is not a scheduler: it waits through the timer and resets the VM instruction-slice budget.

See [`docs/XAS.md`](docs/XAS.md) for syntax and [`docs/XAE.md`](docs/XAE.md) for executable layout, opcodes and safety limits.

### Install and run XA-PAC

The complete game logic is written in [`programs/PACMAN.XAS`](programs/PACMAN.XAS). It includes a 17×9 maze, WASD/arrow movement, wall collision, dot collection, score, three lives, one chasing ghost, one patrol ghost, win/game-over states and Escape exit.

The Windows build compiles the source and embeds the resulting validated XAE image as a one-time installer payload. The game is not copied into XARFS every boot. Prepare and mount an explicitly selected writable XAPFS test volume (new formats use V2), then run:

```text
PFS INSTALL PACMAN
PACMAN
```

The installer shows a replacement preview and requires `Y`. `PACMAN` runs `PACMAN.XAE` from the mounted persistent XAPFS volume. `RUN PACMAN.XAE` is an equivalent explicit command. After reboot, probe and mount the same XAPFS volume before running the game again; a read-only mount is sufficient to run an already installed copy.

Controls: `W/A/S/D` or arrow keys move; `Esc` exits to XA-DOS. The current game is a compact first XA-PAC implementation, not a pixel-perfect reproduction of every original arcade mechanic.

See [`docs/XA-PAC.md`](docs/XA-PAC.md) for installation, controls, resource limits and validation scope.

## Kernel interfaces

Public kernel declarations are grouped in `include/`:

| Header | Interface family |
|---|---|
| [`xa.h`](include/xa.h) | Architecture I/O, serial, framebuffer terminal, keyboard, speaker, PIT timer, shell entry |
| [`xa_fs.h`](include/xa_fs.h) | XARFS paths, directories, text files, binary file read/write, completion |
| [`xa_memory.h`](include/xa_memory.h) | PMM page allocation, HHDM physical-to-virtual conversion, heap, current-CR3 VMM |
| [`xa_exec.h`](include/xa_exec.h) / [`xa_vm.h`](include/xa_vm.h) | XAE v1/v2 loading, bounded VM host services, execution and history |
| [`xa_pci.h`](include/xa_pci.h) | Bounded read-only PCI enumeration and scan statistics |

These are **kernel-internal C interfaces**, not a stable user-space API. XAE v2 exposes only a small host-service whitelist for terminal output, non-blocking keyboard polling, monotonic time, and bounded yield. It does not expose general filesystem, network, DMA, port-I/O, or arbitrary kernel calls. A future user-mode ABI must be designed before XAE applications can use operating-system services safely.

The exact prototypes, parameters, return values, and ownership notes are in [`docs/KERNEL_API.md`](docs/KERNEL_API.md).

## Testing and verification

The current dev15 verification record is in [`docs/DEV15_TESTING.md`](docs/DEV15_TESTING.md). Historical test records remain in the versioned documentation. It distinguishes host-side tests from target-machine boot tests.

Verified in the development container:

- DEV15: all 41 kernel C translation units cross-compiled for `x86_64-unknown-none-elf` with strict warnings; LLD linked a 230,328-byte ELF64 kernel with no unresolved symbols.
- DEV15: all 29 host test groups passed ASan/UBSan, plus four XAS assembler tests. Coverage includes the two-pane command manager, argument editor, confirmation gate, full command catalog, XAE v2 bounds/host services/instruction budget and simulated XA-PAC gameplay.
- XARFS directory/path/text/binary operations and completion tests.
- XAE v1 compatibility and v2 assembler output, VM execution, bounded memory, keyboard/time/yield host services, HELLO/COUNT examples, simulated XA-PAC game loop, and corrupted-checksum rejection.
- PMM allocation/free, double-free rejection, heap allocation/free, and page-accounting tests.
- PS/2 scan-code decoding, shell command-history navigation/draft restoration, built-in completion, XARFS path completion, and synthetic PCI bridge/multifunction enumeration.

Still requiring confirmation on the target Windows host:

- Run the exact dev15 `build.ps1` script and create `build\XA-DOS.iso`.
- Boot this exact 1.0.0-dev15 ISO in VMware Workstation using UEFI optical boot with Secure Boot disabled.
- Manually exercise the console, keyboard, memory, filesystem, and XAE commands in VMware.

## Known limitations

- **Hardware compatibility is narrow:** PCI enumeration uses conventional CF8/CFC configuration space only. The storage backends support legacy IDE ATA PIO and a read-only AHCI SATA path (one controller, 512-byte logical sectors); AHCI writes/flush, NVMe, virtio, SCSI and USB storage are not implemented. Live network backends support only Intel 82545EM (`8086:100F`) and RTL8139 (`10EC:8139`). Other E1000 variants, VMXNET3, RTL8125, Wi-Fi and other controllers are not supported by these drivers.
- **Experimental persistent filesystem:** XAPFS v1/v2 is a small flat filesystem on an explicitly selected partition; V2 adds a CRC-protected dirty-state recovery gate but is not a journal. It is not FAT32/exFAT/NTFS, has no directories, permissions, encryption, authentication, journaling or repair utility. `OS:\` remains the volatile XARFS RAM volume; PFS is a separate mount.
- **Hardware verification scope:** the maintainer reported VMware dev6-E1000 success for DHCP, public ICMP to `8.8.8.8`, and DNS A lookup. dev8 TCP/HTTP, dev9 ATA/XAPFS writes, and dev13 AHCI / XAE v2 / XA-PAC runtime and persistent installation still require target tests. ATA PIO/XAPFS durability and RTL8139 are not confirmed on the maintainer's physical hardware.
- **Network protocols are incomplete:** TCP currently supports only a bounded synchronous client exchange, not general sockets/listeners/concurrency. HTTP is plaintext-only, status-200, 64 KiB maximum, no redirects and no authentication. HTTPS/TLS, TFTP, IPv6, DHCP renew/release, DNS cache, DNSSEC and TCP fallback are not implemented.
- **No automatic network activation:** physical interfaces start down; DHCP/DNS are not run at boot and no listening service is started.
- **Separate volumes:** only `OS:` is part of the XARFS namespace. XAPFS uses explicit `PFS MOUNT` commands and is not assigned a drive letter.
- **No general host-to-guest file transfer:** the build embeds the XA-PAC image only as a one-time installer payload. Other applications must already be present on XAPFS or arrive through a supported file path such as the bounded HTTP downloader; there is no drag-and-drop/USB import facility.
- **No general application ABI:** XAE v2 exposes only bounded terminal, keyboard, time and yield services. It has no general filesystem/socket API, process isolation, scheduler or native-code execution.
- **No native XAE:** NASM output cannot be run by the current XA-VM. Native x86-64 program execution is a future design, not part of v1.
- **No user mode:** no ring-3 transition, per-process address space, process-specific stack, or user/kernel isolation.
- **No scheduler:** `RUN` executes synchronously; `PS` is bounded execution history, not concurrent process management.
- **Bootstrap memory managers:** PMM is capped at physical addresses below 64 GiB and is not SMP-safe; heap allocations consume one or more whole 4 KiB pages; VMM edits the current shared address space and does not split huge pages or shoot down remote TLBs.
- **Limited input:** polling PS/2 set-1 only; no USB HID. The DEV15 launcher argument editor supports Left/Right insertion-point movement, but the ordinary Shell line editor remains append/backspace oriented.
- **Power management:** `SHUTDOWN` halts the CPU but does not issue ACPI power-off.
- **Boot media:** current build is an optical ISO. USB/GPT hybrid and BIOS boot are not verified.
- **No compatibility layer:** DOS, Windows, Linux, and macOS programs cannot run on XA-DOS.
- **No real-time or spacecraft guarantees:** no certified RTOS behavior, watchdog/redundancy architecture, radiation mitigation, ECC policy, or formal verification.

## Documentation

- [`docs/DEV15_UI.md`](docs/DEV15_UI.md) — F10 category/command browser, keyboard model, argument editor and safety gates.
- [`docs/DEV15_TESTING.md`](docs/DEV15_TESTING.md) — DEV15 host tests, compile/link record and pending target checks.
- [`docs/DEV13_DESIGN.md`](docs/DEV13_DESIGN.md) — inherited storage design and safety boundaries.

- [`docs/XAS.md`](docs/XAS.md) — XAS v2 grammar, instruction syntax, operands, labels, examples.
- [`docs/XA-PAC.md`](docs/XA-PAC.md) — XA-PAC gameplay, installation into XAPFS, controls and test scope.
- [`docs/XAE.md`](docs/XAE.md) — XAE v1/v2 binary layouts, opcode encodings, validation and VM behavior.
- [`docs/XARFS.md`](docs/XARFS.md) — filesystem structure, path semantics, commands, and binary API.
- [`docs/MEMORY.md`](docs/MEMORY.md) — PMM, heap, VMM design and limitations.
- [`docs/HARDWARE_INSPECTOR.md`](docs/HARDWARE_INSPECTOR.md) — HW report scope, data sources, passive-mode boundary, and future expansion.
- [`docs/FIRMWARE.md`](docs/FIRMWARE.md) — Limine address handling, SMBIOS/ACPI validation, and activation boundaries.
- [`docs/NETWORKING.md`](docs/NETWORKING.md) — Ethernet packet path, NIC backends, commands, TCP/HTTP boundaries, and network security.
- [`docs/TCP_SOCKET.md`](docs/TCP_SOCKET.md) — bounded TCP client transport and its deliberate limitations.
- [`docs/HTTP_DOWNLOAD.md`](docs/HTTP_DOWNLOAD.md) — HTTP parser, download limits, XAPFS commit/read-back, and security constraints.
- [`docs/PCI_DISCOVERY.md`](docs/PCI_DISCOVERY.md) — read-only PCI device discovery.
- [`docs/FDISK.md`](docs/FDISK.md) — MBR edit safety, disk diagnostics, and XAPFS commands.
- [`docs/BLOCK_STORAGE.md`](docs/BLOCK_STORAGE.md) — ATA PIO, partition slices, and XAPFS storage behavior.
- [`docs/ATA_RELIABILITY.md`](docs/ATA_RELIABILITY.md) — IDENTIFY capability parsing, flush selection, bounded recovery, write safety and validation.
- [`docs/XAPFS.md`](docs/XAPFS.md) — XAPFS v1/v2 layout, metadata commit and recovery state.
- [`docs/KERNEL_API.md`](docs/KERNEL_API.md) — kernel C interfaces and return-value semantics.
- [`docs/TESTING.md`](docs/TESTING.md) — what has and has not been verified.
- [`docs/ROADMAP.md`](docs/ROADMAP.md) — development roadmap.
- [`docs/GITHUB_RELEASE.md`](docs/GITHUB_RELEASE.md) — first public release checklist.
- [`CONTRIBUTING.md`](CONTRIBUTING.md) — contribution and test expectations.
- [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md) — Limine and third-party license notices.

## Contributing

Bug reports, documentation improvements, and focused pull requests are welcome. Read [`CONTRIBUTING.md`](CONTRIBUTING.md) first. Include exact reproduction steps and distinguish VMware tests from host-side tests. Do not describe a planned feature as implemented.

## License

XA-DOS project source is licensed under the MIT License. Limine and other third-party components retain their own licenses; see [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
