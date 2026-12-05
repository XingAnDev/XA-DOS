# XA-DOS 0.0.6 verification notes

This document separates development-container checks from target Windows/VMware validation. A successful host test does not prove firmware boot or device behavior in VMware.

## Cross compilation and link

All 13 kernel C translation units were compiled for `x86_64-unknown-none-elf` with Clang using freestanding flags, `-Wall -Wextra -Werror` in the development verification run, no red zone, and the kernel code model. `ld.lld` linked the objects into an ELF64 x86-64 executable using `linker.ld`.

The checked-in Windows `build.ps1` uses `-Wall -Wextra` (without `-Werror`) and links the same 13 source files. The target Windows PowerShell script itself still needs to be run on the release host.

## Host-side subsystem tests

AddressSanitizer and UndefinedBehaviorSanitizer host harnesses passed for:

- XARFS directory creation, navigation, text write/append/read, binary file operations, path parsing, and Tab path completion.
- XAE embedded HELLO execution, assembler-produced COUNT loop execution, process-history reporting, and corrupted-checksum rejection.
- PMM initialization from a synthetic Limine memory map, contiguous page allocation/free, double-free rejection, heap read/write/free, and restored free-page accounting.
- PS/2 scan-code decoding for Up, Down, Tab, and a printable key.
- Shell-level command-history recall and draft restoration, built-in command completion, and XARFS filename completion.

The generated `HELLO.XAE` image was compared byte-for-byte with the embedded kernel demo image.

## Not yet verified for this exact source snapshot

- `build.ps1` has been manually reviewed but still requires execution in Windows PowerShell on the target Windows host.
- The exact 0.0.6 ISO must be generated and booted in VMware Workstation using UEFI optical boot with Secure Boot disabled.
- Framebuffer rendering, PS/2 polling, PIT timing, PC-speaker sound, PMM/heap runtime behavior, VMM behavior, XARFS commands, and XAE commands must be manually exercised in that VMware session.
- BIOS boot and USB/GPT hybrid boot are not current test targets.

## Reporting a test result

When reporting a result, include the source revision, host OS, Clang/LLD versions, Limine version if known, VMware version, firmware mode, Secure Boot state, exact command, and complete error/output around the failure. Clearly label the result as a host test, build test, or VMware boot/runtime test.
