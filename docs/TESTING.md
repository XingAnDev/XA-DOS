# XA-DOS 0.0.6 verification notes

This release was validated in the development container with the following
checks. The Windows PowerShell ISO script and VMware firmware boot still need
execution on the target Windows host.

## Cross compilation and link

All 13 kernel C translation units compiled for `x86_64-unknown-none-elf` with
Clang using `-Wall -Wextra -Werror`, freestanding flags, no red zone, and the
kernel code model. `ld.lld` linked the objects into an ELF64 x86-64 executable
using `linker.ld`.

## Host-side subsystem tests

AddressSanitizer and UndefinedBehaviorSanitizer host harnesses passed for:

- XARFS directory creation, navigation, text write/append/read, and Tab path
  completion.
- XAE embedded HELLO execution, assembler-produced COUNT loop execution,
  process-history reporting, and corrupted-checksum rejection.
- PMM initialization from a synthetic Limine memory map, contiguous page
  allocation/free, double-free rejection, heap read/write/free, and restored
  free-page accounting.
- PS/2 scan-code decoding for Up, Down, Tab, and a printable key.
- Shell-level command-history recall and draft restoration, built-in command
  completion, and XARFS filename completion.

The generated `HELLO.XAE` image was also compared byte-for-byte with the
embedded kernel demo image.

## Not yet verified

- `build.ps1` was manually reviewed but could not be executed in the Linux
  development container; Windows PowerShell parsing and the actual ISO build
  must be confirmed on the user's Windows host.
- Limine boot and framebuffer/keyboard/memory behavior have not yet been
  rerun in VMware with this 0.0.6 kernel.
- BIOS boot and USB/GPT hybrid boot are not the current test targets. Use UEFI
  optical boot in VMware with Secure Boot disabled.
