# XA-DOS

**A small, independent x86-64 command-line operating system.**

XA-DOS is developed as a native kernel project, not as a Linux distribution.
This source tree integrates the first memory-management and executable-runtime
foundations after the successful 0.0.1 VMware boot milestone.

## Current release: 0.0.6

Implemented:

- Limine boot protocol and x86-64 ELF kernel.
- 32-bit RGB framebuffer console with a built-in bitmap font.
- Polling PS/2 keyboard (set-1), DOS-style blinking block cursor, and
  speaker feedback when Backspace is pressed on an empty command line.
- Up/Down command history (16 entries) and Tab completion for command names
  and XARFS paths.
- XARFS volatile RAM filesystem with directories, 4096-byte files, and binary
  read/write APIs.
- Physical page allocator using Limine's usable-memory map and HHDM.
- Page-backed kernel heap (`kmalloc` / `kfree`).
- Current-CR3 4 KiB page mapping, translation, and unmapping API.
- XAE v1 bounded bytecode format, loader/interpreter, embedded `HELLO.XAE`,
  and a Python assembler.

Current limitations (important):

- The PMM manages usable physical pages below 64 GiB. It is a single-core
  bootstrap allocator and is not SMP-safe.
- The kernel heap is page-backed, not a slab allocator; even a tiny allocation
  occupies at least one 4 KiB page.
- The VMM edits the current shared kernel address space. It does not yet create
  isolated process address spaces or enable ring-3 execution.
- XAE v1 is **XA-VM bytecode**, not raw x86-64 machine code. The interpreter
  bounds image size and instruction count and records completed/faulted runs.
  `PS` is execution history, not a concurrent process scheduler.
- XARFS is volatile: files are lost on reboot. There is no block-device driver,
  persistent filesystem, or `B:`–`Z:` volume mounting.
- USB HID keyboard, ACPI power-off, preemptive multitasking, dynamic linking,
  and DOS/Windows/Linux/macOS application compatibility are not implemented.

See `docs/MEMORY.md`, `docs/XARFS.md`, and `docs/XAE.md` for subsystem details.

## Build on Windows 10/11

The build script is PowerShell-native. Required tools:

1. LLVM for Windows (`clang.exe` and `ld.lld.exe`).
2. `xorriso.exe` and neighboring `cygpath.exe` (for example, from MSYS2).
3. Internet access for the first build so the script can fetch the official
   Limine binary release. Git and WSL/Ubuntu are not required.

```powershell
Set-ExecutionPolicy -Scope Process Bypass -Force
.\build.ps1
```

Output:

```text
build\XA-DOS.iso
```

The build script searches the Limine cache recursively for the needed boot
assets. If the release archive is already present in `tools\limine-cache`, it
is reused. The ISO contains BIOS and UEFI optical boot entries; the current
verified target remains VMware Workstation UEFI CD/DVD boot. It is not a GPT
hybrid USB image and does not run `limine bios-install`.

## VMware test configuration

- Guest: Other Linux 6.x kernel 64-bit (or closest Other 64-bit option).
- Firmware: UEFI; Secure Boot disabled.
- Memory: 2 GiB recommended for testing.
- CPU: 2 virtual cores.
- CD/DVD: `build\XA-DOS.iso`, connected at power on.

## Shell commands

```text
help
ver
history
mem
heap
vmstat
ls
cd SYSTEM
cat VERSION.TXT
cd ..
mkdir NOTES
touch NOTES\TODO.TXT
write NOTES\TODO.TXT Build a block driver next.
append NOTES\TODO.TXT Add persistent storage after that.
cat NOTES\TODO.TXT
tree
df
xaeinfo HELLO.XAE
run HELLO.XAE
ps
shutdown
reboot
```

Use Up/Down to recall previously entered commands. Tab completes built-in
commands and path components. `clearhist` clears the command history.

## Assembling XAE programs

XAE v1 source files use `.XAS` syntax. With Python 3:

```powershell
python .\tools\xaecc.py .\programs\HELLO.XAS .\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\COUNT.XAE
```

`HELLO.XAE` is embedded in the boot-time RAM filesystem for demonstration.
Host-generated `.XAE` files cannot yet be copied into XARFS; that requires a
persistent filesystem or boot-module import path. XAE v1 runs XA-VM bytecode,
not native CPU instructions. The format and instruction set are documented in
`docs/XAE.md`.

## License

XA-DOS project source is licensed under the MIT License. Third-party components
retain their own licenses; see `THIRD_PARTY_NOTICES.md`.
