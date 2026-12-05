# XA-DOS

**An experimental, independent x86-64 command-line operating system.**

[简体中文文档](README.zh-CN.md)

> **Current release: 0.0.6 — experimental preview.** XA-DOS is an educational OS-development project. It is suitable for source study and virtual-machine experiments, not production systems, safety-critical devices, or real spacecraft.

XA-DOS is a freestanding kernel project, not a Linux distribution. It boots through the Limine boot protocol, is written primarily in freestanding C, targets x86-64, and provides its own text console, command interpreter, volatile filesystem, bootstrap memory managers, and a small bytecode runtime.

---

## Contents

- [Project status](#project-status)
- [Features in 0.0.6](#features-in-006)
- [Architecture](#architecture)
- [Source tree](#source-tree)
- [Build on Windows](#build-on-windows-1011)
- [Boot in VMware](#boot-in-vmware-workstation)
- [Shell reference](#shell-reference)
- [XARFS filesystem](#xarfs-filesystem)
- [Write and assemble XAS programs](#write-and-assemble-xas-programs)
- [Embed an XAE program into the kernel image](#embed-an-xae-program-into-the-kernel-image)
- [XAE v1 executable format](#xae-v1-executable-format)
- [Kernel interfaces](#kernel-interfaces)
- [Testing and verification](#testing-and-verification)
- [Known limitations](#known-limitations)
- [Documentation](#documentation)
- [Contributing](#contributing)
- [License](#license)

## Project status

XA-DOS 0.0.6 is an early integrated-kernel milestone. The development container has successfully cross-compiled all 13 kernel C translation units and linked an x86-64 ELF64 kernel. Host-side AddressSanitizer/UndefinedBehaviorSanitizer tests cover the filesystem, bytecode runtime, memory allocators, keyboard decoding, command history, and completion logic.

## Hardware Verification

XA-DOS 0.0.6 has been successfully booted
and tested on physical x86-64 hardware.

Verified hardware configuration:

| Component | Configuration |
|---|---|
| Architecture | x86-64 |
| CPU | Dual-core x86 processor |
| Memory | 2 GB RAM |
| Environment | Physical hardware |

The maintainer reports that all implemented
features worked correctly during physical
hardware testing.

XA-DOS has also been tested in VMware Workstation.

## Features in 0.0.6

### Boot and console

- Limine boot protocol, x86-64 ELF kernel, and a high-half kernel link address.
- 32-bit RGB framebuffer console with an embedded bitmap font.
- Polling PS/2 keyboard driver using set-1 scan codes.
- Traditional DOS-style blinking block cursor (500 ms toggle interval) while waiting for input.
- A short PC-speaker beep when Backspace is pressed on an empty command line.
- PIT-based millisecond wait helper and PC-speaker tone generation.

### Shell interaction

- Case-insensitive built-in command names.
- Up/Down command history, with up to 16 non-empty entries.
- Tab completion for built-in commands and XARFS path components.
- Common-prefix completion and candidate listing for ambiguous matches.
- A 128-byte input buffer (up to 127 command-line characters plus NUL).

### XARFS filesystem

- Hierarchical volatile RAM filesystem mounted as `OS:\`.
- 64 node slots total (root included), giving up to 63 file/directory entries.
- Up to 23 characters per filename and 4096 bytes per file.
- Case-insensitive path lookup; both `/` and `\` path separators are accepted.
- Text commands and binary read/write functions for kernel code.

### Memory subsystem

- Physical page allocator initialized from Limine's usable memory map and HHDM response.
- 4 KiB pages, first-fit contiguous page allocation, zero-filled allocations, and checked frees.
- Page-backed kernel heap through `kmalloc()` and `kfree()`.
- Current-CR3 4 KiB page mapping, translation, and unmapping helpers.

### XAE runtime

- XAE v1 executable container with a 32-byte header and FNV-1a payload checksum.
- XA-VM bytecode interpreter with eight 64-bit registers and a 100,000-instruction limit.
- Python 3 assembler: `tools/xaecc.py`.
- Example source programs in `programs/`.
- The `HELLO.XAE` example is embedded into the boot-time RAM filesystem.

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
6. XARFS is initialized and creates `README.TXT` and `SYSTEM/VERSION.TXT`.
7. XAE runtime initialization registers the embedded `HELLO.XAE` file.
8. The startup tone plays and the command interpreter starts.

## Source tree

```text
XA-DOS/
├── .github/                 GitHub issue and pull-request templates
├── docs/                    Architecture and subsystem documentation
│   ├── GITHUB_RELEASE.md
│   ├── KERNEL_API.md
│   ├── MEMORY.md
│   ├── ROADMAP.md
│   ├── TESTING.md
│   ├── XAE.md
│   ├── XARFS.md
│   └── XAS.md
├── include/
│   ├── limine_min.h         Minimal Limine request declarations
│   ├── xa.h                 Core, console, keyboard, timer, speaker APIs
│   ├── xa_exec.h            XAE runtime declarations
│   ├── xa_fs.h              XARFS API
│   └── xa_memory.h          PMM, heap, and VMM APIs
├── kernel/
│   ├── drivers/             PS/2 keyboard, serial, PC speaker/PIT
│   ├── exec/                XAE interpreter and embedded HELLO image
│   ├── fs/                  XARFS RAM filesystem
│   ├── memory/              Memory map, PMM, heap, VMM
│   ├── shell/               Command interpreter, history, completion
│   ├── main.c               Limine requests and kernel initialization
│   └── terminal.c           Framebuffer console and bitmap font
├── programs/
│   ├── COUNT.XAS            XA-VM loop example
│   └── HELLO.XAS            Embedded XAE example source
├── tools/
│   ├── xaecc.py             XAS-to-XAE v1 assembler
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

The supported build path is Windows PowerShell. **WSL, Ubuntu, GCC, NASM, and a Linux VM are not required to build the kernel.** NASM is not used by XAE v1: XAE v1 is bytecode assembled by the Python tool described below.

### Required tools

| Tool | Purpose | Notes |
|---|---|---|
| Windows PowerShell | Runs `build.ps1` | Windows PowerShell 5.1 or PowerShell 7 should work; the target project setup uses Windows 10/11. |
| LLVM for Windows | C compilation and ELF linking | Must provide `clang.exe` and `ld.lld.exe`; the script checks PATH and `C:\Program Files\LLVM\bin`. |
| xorriso | Creates the optical ISO | Commonly installed from the MSYS2 `xorriso` package. |
| cygpath | Converts Windows paths for MSYS2 xorriso | The script looks beside `xorriso.exe`, then at `C:\msys64\usr\bin\cygpath.exe`. |
| Windows `tar.exe` | Extracts the Limine archive | Included on current Windows 10/11 installations. |
| Internet access | First Limine download | The official Limine binary release is fetched if the local cache is not populated. |
| Python 3 | Only needed to assemble `.XAS` applications | Not required for the kernel/ISO build itself. |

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

The script compiles these 13 C translation units for `x86_64-unknown-none-elf`:

```text
kernel/main.c
kernel/arch/x86_64/io.c
kernel/drivers/serial.c
kernel/drivers/keyboard.c
kernel/drivers/speaker.c
kernel/terminal.c
kernel/memory/memmap.c
kernel/memory/pmm.c
kernel/memory/heap.c
kernel/memory/vmm.c
kernel/fs/ramfs.c
kernel/exec/xae.c
kernel/shell/shell.c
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
| Network | Not required by XA-DOS 0.0.6 |
| Virtual disk | Not used by the current filesystem; a disk may be attached but XA-DOS has no disk driver yet |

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
| `RUN` | `RUN file.XAE` | Load and synchronously execute XAE v1 bytecode. |
| `XAEINFO` | `XAEINFO file.XAE` | Validate and show XAE v1 header information. |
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
| `Caps Lock` / `Shift` | Basic US keyboard-map handling. |

History is held in RAM and is lost on reboot. Consecutive duplicate commands (case-insensitive) are not stored twice.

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

XARFS 0.1 is a **volatile RAM filesystem** initialized on every boot. It is not a disk format and does not preserve changes after reboot.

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

## Write and assemble XAS programs

XAS is the source syntax for the current XA-VM assembler. The assembler is a host-side Python 3 program; it does **not** run inside XA-DOS.

### Compile an included example

From the repository root (create the output directory if this is your first build):

```powershell
New-Item -ItemType Directory -Force .\build | Out-Null
python .\tools\xaecc.py .\programs\HELLO.XAS .\build\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\build\COUNT.XAE
```

A successful run prints a message similar to:

```text
XAE v1: 150 bytes -> build\HELLO.XAE
```

The exact output size depends on the source program.

### Write your own program

Create `programs\SW.XAS`:

```asm
; Full-line comments begin with ';' or '#'.
; XA-VM has eight 64-bit integer registers: R0 through R7.

PRINTLN "HELLO FROM SW.XAS"
MOV R0, 40
ADD R0, 2
PRINT "ANSWER: "
PRINTI R0
NEWLINE
HALT
```

Assemble it:

```powershell
python .\tools\xaecc.py .\programs\SW.XAS .\build\SW.XAE
```

Inspect the magic bytes (the first four bytes must be ASCII `XAE1`):

```powershell
Format-Hex .\build\SW.XAE
```

### XAS language quick reference

| Statement | Syntax | Meaning |
|---|---|---|
| `HALT` | `HALT` | Stop with exit code 0. |
| `EXIT` | `EXIT 0..255` | Stop with the specified 8-bit exit code. |
| `PRINT` | `PRINT "text"` | Print an ASCII string from the data segment. |
| `PRINTLN` | `PRINTLN "text"` | Print an ASCII string and then newline. |
| `PRINTI` | `PRINTI R0` | Print an unsigned register value in decimal. |
| `NEWLINE` | `NEWLINE` | Print a newline. |
| `MOV` | `MOV R0, 42` | Set a register to an unsigned 64-bit immediate. |
| `ADD` | `ADD R0, 2` | Add an immediate to a register (modulo 2^64). |
| `SUB` | `SUB R0, 1` | Subtract an immediate from a register (modulo 2^64). |
| `JMP` | `JMP LOOP` | Unconditional relative jump to a label. |
| `JNZ` | `JNZ R0, LOOP` | Jump when the register is non-zero. |

More detailed grammar, examples, branch-range rules, and unsupported features are documented in [`docs/XAS.md`](docs/XAS.md) and [`docs/XAE.md`](docs/XAE.md).

## Embed an XAE program into the kernel image

At present, the running kernel cannot import a file directly from the Windows host. XARFS is RAM-only and there is no disk, USB, network, or runtime host-file transfer driver. A custom XAE program must therefore be embedded into the kernel build (or supplied through a future import mechanism).

The repository includes `tools/xae2inc.py`, which validates a compiled XAE v1 image and writes a C initializer include file.

### 1. Assemble the program

```powershell
python .\tools\xaecc.py .\programs\SW.XAS .\build\SW.XAE
```

### 2. Convert the XAE binary to a C include

```powershell
python .\tools\xae2inc.py .\build\SW.XAE .\kernel\exec\sw.inc

# If sw.inc already exists and you intentionally want to regenerate it:
python .\tools\xae2inc.py .\build\SW.XAE .\kernel\exec\sw.inc --force
```

The converter checks the `XAE1` header, version, target, header size, flags, code/data lengths, entry offset, 4096-byte image limit, and FNV-1a checksum before writing the include. It does not modify `xae.c` for you.

### 3. Register the image in `kernel/exec/xae.c`

Near the existing `demo_image` declaration, add:

```c
static const uint8_t sw_image[] = {
#include "sw.inc"
};
```

In `xa_exec_init()`, preserve the existing HELLO registration and add:

```c
(void)xa_fs_write_bytes("SW.XAE", sw_image, sizeof(sw_image));
```

The initialization sequence calls `xa_fs_init()` before `xa_exec_init()`, so the embedded executable is written into the freshly initialized `OS:\` RAM filesystem at every boot. The `(void)` cast matches the current demo registration style; for production-quality code, check the returned `xa_fs_result_t` and report failures.

### 4. Rebuild and boot

```powershell
.\build.ps1
```

Attach the new `build\XA-DOS.iso` to VMware, boot it, then run:

```text
OS:\> DIR
OS:\> XAEINFO SW.XAE
OS:\> RUN SW.XAE
```

The generated `sw.inc` is a source include and may be committed if you intend to distribute the embedded application. The `.XAE` build output under `build/` is ignored by default. Keep the `.XAS` source in `programs/` so the application can be rebuilt.

**Important:** A successful `xaecc.py` run only creates a host-side `.XAE` file. It does not automatically copy that file into XARFS. Embedding and registering it in the kernel is a separate step.

## XAE v1 executable format

XAE v1 is a small executable container for **XA-VM bytecode hosted by an x86-64 kernel**. It is not ELF, not raw x86-64 machine code, and not a NASM object file.

The 32-byte little-endian header contains:

| Offset | Field | Type | Meaning |
|---:|---|---|---|
| 0 | `magic` | 4 bytes | ASCII `XAE1` |
| 4 | `version` | u16 | `1` |
| 6 | `target` | u16 | `0x8664` (x86-64 host) |
| 8 | `header_size` | u32 | `32` |
| 12 | `flags` | u32 | `1` (XA-VM bytecode) |
| 16 | `code_size` | u32 | Bytecode length |
| 20 | `data_size` | u32 | Data-segment length |
| 24 | `entry_offset` | u32 | Entry byte offset in code |
| 28 | `checksum` | u32 | FNV-1a of `code || data` |

The header is followed by the code segment and then the data segment. The complete image must fit in the current 4096-byte XARFS file limit. The loader rejects invalid identifiers, versions, target, flags, lengths, entry offsets, and checksum.

The interpreter supports eight 64-bit registers, arithmetic, output, conditional/unconditional relative branches, and exit. It is synchronous, limits execution to 100,000 instructions, and faults on unknown opcodes or invalid operands. It has no stack, memory load/store instructions, system-call ABI, file API, keyboard API, dynamic loader, or native x86-64 instruction execution.

See [`docs/XAE.md`](docs/XAE.md) for the byte-level opcode encoding and [`docs/XAS.md`](docs/XAS.md) for the source language.

## Kernel interfaces

Public kernel declarations are grouped in `include/`:

| Header | Interface family |
|---|---|
| [`xa.h`](include/xa.h) | Architecture I/O, serial, framebuffer terminal, keyboard, speaker, PIT timer, shell entry |
| [`xa_fs.h`](include/xa_fs.h) | XARFS paths, directories, text files, binary file read/write, completion |
| [`xa_memory.h`](include/xa_memory.h) | PMM page allocation, HHDM physical-to-virtual conversion, heap, current-CR3 VMM |
| [`xa_exec.h`](include/xa_exec.h) | XAE image header, VM process states, run/info/history functions |

These are **kernel-internal C interfaces**, not a stable user-space API. The current XAE VM does not expose system calls to guest programs. In particular, XAE code cannot currently call `xa_fs_read_bytes()`, `kmalloc()`, keyboard input, or arbitrary kernel functions. A future user-mode ABI must be designed before XAE applications can use operating-system services safely.

The exact prototypes, parameters, return values, and ownership notes are in [`docs/KERNEL_API.md`](docs/KERNEL_API.md).

## Testing and verification

The current verification record is in [`docs/TESTING.md`](docs/TESTING.md). It distinguishes host-side tests from target-machine boot tests.

Verified in the development container:

- All 13 kernel C translation units cross-compiled for `x86_64-unknown-none-elf` with strict warnings, and LLD linked an ELF64 kernel.
- XARFS directory/path/text/binary operations and completion tests.
- XAE assembler output, HELLO execution, COUNT loop, process history, and corrupted-checksum rejection.
- PMM allocation/free, double-free rejection, heap allocation/free, and page-accounting tests.
- PS/2 scan-code decoding, shell command-history navigation/draft restoration, built-in completion, and XARFS path completion.

Still requiring confirmation on the target Windows host:

- Run the exact release `build.ps1` script and create `build\XA-DOS.iso`.
- Boot this exact 0.0.6 ISO in VMware Workstation using UEFI optical boot with Secure Boot disabled.
- Manually exercise the console, keyboard, memory, filesystem, and XAE commands in VMware.

## Known limitations

- **No persistent storage:** XARFS contents disappear on reboot. There is no AHCI/NVMe/virtio/SCSI disk driver or partition/filesystem implementation.
- **One volume:** only `OS:` exists. `B:`–`Z:` are not mounted.
- **No runtime host import:** a new host-generated `.XAE` must be embedded in the kernel image before boot.
- **No XAE system-call ABI:** XAE v1 can perform only its defined bytecode operations and console output.
- **No native XAE:** NASM output cannot be run by the current XA-VM. Native x86-64 program execution is a future design, not part of v1.
- **No user mode:** no ring-3 transition, per-process address space, process-specific stack, or user/kernel isolation.
- **No scheduler:** `RUN` executes synchronously; `PS` is bounded execution history, not concurrent process management.
- **Bootstrap memory managers:** PMM is capped at physical addresses below 64 GiB and is not SMP-safe; heap allocations consume one or more whole 4 KiB pages; VMM edits the current shared address space and does not split huge pages or shoot down remote TLBs.
- **Limited input:** polling PS/2 set-1 only; no USB HID. Left/Right cursor editing is not implemented.
- **Power management:** `SHUTDOWN` halts the CPU but does not issue ACPI power-off.
- **Boot media:** current build is an optical ISO. USB/GPT hybrid and BIOS boot are not verified.
- **No compatibility layer:** DOS, Windows, Linux, and macOS programs cannot run on XA-DOS.
- **No real-time or spacecraft guarantees:** no certified RTOS behavior, watchdog/redundancy architecture, radiation mitigation, ECC policy, or formal verification.

## Documentation

- [`docs/XAS.md`](docs/XAS.md) — XAS grammar, instruction syntax, operands, labels, examples.
- [`docs/XAE.md`](docs/XAE.md) — XAE v1 binary layout, opcode encodings, validation and VM behavior.
- [`docs/XARFS.md`](docs/XARFS.md) — filesystem structure, path semantics, commands, and binary API.
- [`docs/MEMORY.md`](docs/MEMORY.md) — PMM, heap, VMM design and limitations.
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
