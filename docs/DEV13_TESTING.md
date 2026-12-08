# XA-DOS 1.0.0-dev13 — verification record

This document records tests run against the current dev13 source tree. It deliberately separates host-side tests and cross-compilation from VMware and physical-hardware validation.

## Results completed in the development container

| Check | Result | Scope |
|---|---|---|
| ASan/UBSan host suite | PASS — 26 groups | Mocked/pure logic; not a real controller emulator |
| XAS assembler suite | PASS — 4 tests | XAE header/checksum, invalid instructions/labels, bounds |
| Freestanding kernel compile | PASS — 39 C translation units | `x86_64-unknown-none-elf`, `-Wall -Wextra -Werror`, kernel code model |
| LLD link | PASS | ELF64, 212,952 bytes, `nm -u` reports 0 undefined symbols |
| Targeted Clang static analysis | PASS — 6 modules, no diagnostics | `ahci.c`, `ahci_spec.c`, `pfs.c`, `storage_command.c`, `xae.c`, `xae_vm.c` |
| Source ZIP integrity | PASS | `unzip -t` reports no archive errors; SHA-256 sidecar is included with the release artifact |

The current host suite includes RAMFS path/enumeration, terminal scrollback, keyboard page keys, block and partition bounds, MBR edits, ATA IDENTIFY/PIO mocks, AHCI pure validation, PCI and firmware parsing, XAPFS V1/V2, network protocol modules, HTTP/TCP, XAE VM, and the assembled PACMAN bytecode run under mocked input/output.

## Build checks reproduced

The kernel build was reproduced with the same C source list and strict flags defined in `build.ps1`. `programs/PACMAN.XAS` assembled to a 2,200-byte XAE v2 image, and `tools/xae2inc.py` generated the build-only `pacman.inc`. All 39 C units compiled and LLD linked the ELF64 kernel. This does not include Limine acquisition, xorriso ISO creation, or an actual Windows PowerShell invocation of `build.ps1`.

Host test command:

```sh
bash tools/run-host-tests.sh
```

Core cross-compile flags:

```text
--target=x86_64-unknown-none-elf -std=c11 -O2 -Wall -Wextra -Werror
-ffreestanding -fno-builtin -fno-stack-protector -fno-pic -fno-pie
-fno-asynchronous-unwind-tables -fno-unwind-tables -mno-red-zone
-mcmodel=kernel -mno-sse -mno-sse2 -mno-mmx -msoft-float
```

## What the tests do not prove

- `ahci_spec_test` checks BAR5 decoding, SATA link/signature predicates, DMA address ranges and supported logical sector size. It does not run commands against a live AHCI HBA, prove BIOS ownership handoff on a target board, or validate real device DMA behavior.
- The AHCI block driver is read-only in dev13. No AHCI write, cache flush, hot-plug, multi-controller, or physical SATA compatibility claim is made.
- PFS host tests exercise memory-backed block devices and injected logical failure paths. They do not simulate every possible power interruption, controller cache behavior, firmware bug, or physical media failure.
- XAE host tests validate bytecode bounds and execution with mocked host services. The VM remains synchronous and in kernel address space, without ring-3 or per-process address-space isolation.
- Successful compilation and ELF linking do not establish that the bootloader, framebuffer, PS/2 keyboard, timer, AHCI BAR mapping, or target firmware work at runtime.

## Target validation still required

1. Run the exact `build.ps1` on the user's Windows PowerShell environment. Record PowerShell, Python, Clang, LLD, xorriso and Limine versions, full output, and ISO SHA-256.
2. Boot the exact ISO in VMware UEFI. Verify the DOS-style header, prompt, command history, Tab completion, PgUp/PgDn, `SYSINFO`, `DIAG`, and `APP` commands.
3. Use a newly created disposable IDE VMDK. Confirm that `DISK PROBE`, `FDISK`, MBR preview/commit, XAPFS V2 format, write/read/check, clean unmount, cold reboot, re-probe and remount behave as intended. Do not use a host system disk or valuable data.
4. Attach a separate disposable SATA VMDK through an AHCI controller. Verify controller detection, port/link state, IDENTIFY, partition scanning and read-only XAPFS mount. Confirm `DISK ARM-WRITE` and `PFS FORMAT` refuse AHCI media. Do not expect SATA writes in dev13.
5. For the blank 1 GiB VMware disk previously inspected with no MBR partitions, expect `PFS MOUNT` to report `DISK HAS NO PARTITIONS`; first inspect and intentionally prepare a partition on the disposable target before formatting XAPFS. A raw unpartitioned disk is not itself an XAPFS partition.
6. Install and run PACMAN on a disposable writable IDE/PATA-backed XAPFS volume. Test `APP LIST`, `APP INFO`, `APP RUN`, `APP PS`, then clean unmount and cold-boot persistence.
7. Test dirty-state recovery on a disposable image by forcing an unclean shutdown in a controlled VM. Confirm the next mount is recovery-locked, `PFS CHECK` reports file/metadata errors correctly, and `PFS RECOVER CONFIRM` is refused unless the full check passes and write support is explicitly authorized.
8. Repeat the low-memory baseline and check actual runtime memory use. Kernel ELF file size is not runtime RAM consumption.

No destructive operation is required to validate AHCI read-only detection. Any partition initialization or format test must be limited to a freshly created disposable virtual disk after checking its model, capacity and selected partition.
