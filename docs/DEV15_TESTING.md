# XA-DOS 1.0.0-dev15 — Validation Record

This record describes host-side tests and a freestanding compile/link performed
in the development container. It does not imply that the Windows ISO, VMware
boot or physical hardware has been tested.

## Host tests

Run from the repository root:

```sh
./tools/run-host-tests.sh
```

The runner builds 29 C host test groups with Clang, AddressSanitizer and
UndefinedBehaviorSanitizer, plus four Python XAS assembler tests. All passed
for this source snapshot.

DEV15 UI coverage includes:

| Test | Coverage |
|---|---|
| `tui_navigation_test` | Pane focus, category switching, command selection, command argument editing, confirmation gate, Escape exit and scrollback-capture restoration |
| `tui_framebuffer_test` | Guarded framebuffer rendering at compact 40x20, classic 80x25 and expanded 160x80 character geometries |
| `command_catalog_test` | All implemented Shell command families, exactly 80 canonical launch entries, per-category counts, safety flags and alias enumeration |
| `keyboard_page_keys_test` | PgUp/PgDn, Escape and PS/2 set-1 function-key decoding |

The remaining tests cover inherited RAMFS, terminal scrollback, ATA PIO/AHCI
predicates, partition logic, XAPFS, PCI/firmware parsing, NIC status, network
protocols, TCP/HTTP, XAE VM and XA-PAC behavior. See
[`../tools/run-host-tests.sh`](../tools/run-host-tests.sh) for the exact source
and test list.

## Freestanding compile and link

All 41 kernel C translation units were compiled for
`x86_64-unknown-none-elf` with `-std=c11 -O2 -Wall -Wextra -Werror`, freestanding
flags, no red zone and the kernel code model. LLD linked an ELF64 kernel of
230,328 bytes. `nm -u` reported zero undefined symbols. Clang static analysis
of `kernel/shell/tui.c`, `kernel/shell/command_catalog.c` and
`kernel/shell/shell.c` completed without diagnostics.

The XAS v2 XA-PAC image was assembled to 2,200 bytes, validated as XAE2, and
converted to the build-time C include used by the kernel.

## Not yet verified on target

- Exact Windows PowerShell `build.ps1` execution and ISO generation.
- UEFI boot of this exact DEV15 ISO in VMware.
- Real PS/2 F1-F10 behavior and key-repeat behavior in VMware and on hardware.
- TUI geometry, input and command-output restoration on the target framebuffer.
- All catalog commands on target devices; especially storage writes, format,
  partition editing, network bring-up and application execution.
- Real SATA/AHCI controller compatibility and the inherited cold-power-cycle
  recovery behavior.
- The previously reported low-memory baseline on this exact source snapshot.

Do not use a disk containing important data to validate format, partition,
write-arm or filesystem write commands. Use a disposable virtual disk and keep
hardware write authorization disabled unless the target device and test plan
have been explicitly checked.
