# XA-DOS 1.0.0-dev14 — Validation Record

This record describes what was executed in the development container. It does
not imply Windows ISO construction, VMware boot, or physical-machine testing.

## Host tests

Run from the repository root:

```sh
./tools/run-host-tests.sh
```

The current DEV14 runner contains 28 C host test groups built with Clang,
AddressSanitizer and UndefinedBehaviorSanitizer, plus four Python XAS assembler
tests. All passed in the development container.

New UI-focused coverage:

| Test | Coverage |
|---|---|
| `keyboard_page_keys_test` | Existing PgUp/PgDn/Escape handling plus PS/2 set-1 F1 and F10 make-code decoding |
| `tui_navigation_test` | Up/down and left/right wrap, invalid selection normalization, Enter dispatch, F-key dispatch, Escape exit |
| `tui_framebuffer_test` | Guarded framebuffer rendering at 40x20, 80x25 and 160x80 character geometries; verifies scrollback capture resumes after leaving the TUI |

The remaining host tests cover the inherited RAM filesystem, terminal scrollback,
PCI/firmware parsers, ATA/AHCI predicates, partition logic, XAPFS, network stack,
HTTP/TCP, XAE VM and XA-PAC bytecode. See `tools/run-host-tests.sh` for the exact
source list.

## Freestanding compile and link

The Windows `build.ps1` source list now includes `kernel/shell/tui.c`. In the
development container, all 40 freestanding C translation units were separately
compiled for `x86_64-unknown-none-elf` using:

- `-std=c11 -O2 -Wall -Wextra -Werror`
- `-ffreestanding -fno-builtin -fno-stack-protector`
- no PIE/PIC, no red zone, kernel code model, software floating point

LLD produced an ELF64 kernel of 221,608 bytes. `nm -u` returned no undefined
symbols. The generated `PACMAN.XAE` image passed XAE2 validation and generated
the build include successfully.

Clang static analysis was run separately on the three changed control-input
modules (`kernel/shell/tui.c`, `kernel/shell/shell.c`, and
`kernel/drivers/keyboard.c`) with no diagnostics.

A rendered 80x25 character-mode preview is included at
[`DEV14_TUI_PREVIEW.png`](DEV14_TUI_PREVIEW.png). It is produced by a host
framebuffer harness using the actual terminal and TUI C sources; it is not a
photograph or screenshot of a booted VM.

## Not yet verified

- The exact DEV14 Windows PowerShell `build.ps1` and ISO creation.
- Booting this exact source revision in VMware UEFI.
- Actual PS/2 keyboard F1-F10 behavior in VMware and on physical hardware.
- Screen layout on the user's real framebuffer mode and display scaling.
- Interaction between the new TUI and all pre-existing report pagers on target.
- Any new physical storage behavior; DEV14's UI work does not change the DEV13
  read-only AHCI boundary or the storage write authorization model.
- Real-hardware low-memory performance and the previously reported 8 MiB test
  baseline.

Do not use a valuable disk for validation. The manager's Disk item runs only
`DISK LIST`; it does not probe, format, mount, partition or arm writes.
