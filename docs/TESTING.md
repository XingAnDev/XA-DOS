# XA-DOS 1.0.0-dev12 Historical Verification Notes

> Historical dev12 notes. For the current dev13 test record, see [`DEV13_TESTING.md`](DEV13_TESTING.md).

This document separates sanitizer-backed host tests, freestanding cross-compilation/linking, static analysis, and target-machine validation. A passing mock test or successful link does not prove a Windows ISO build, VMware boot, live network behavior, or persistent-media durability.

## Development-container build and link

The current `build.ps1` source list contains 37 freestanding kernel C translation units. They were compiled for `x86_64-unknown-none-elf` with Clang 17 using `-Wall -Wextra -Werror`, `-ffreestanding`, `-fno-builtin`, no stack protector, no PIE/PIC, no red zone, the kernel code model, and software floating point. LLD linked the ELF64 kernel (194,864 bytes). `nm -u` reported no undefined symbols. The ELF file size is not a measurement of runtime RAM use.

The exact Windows PowerShell `build.ps1` has **not** been run for this dev12 snapshot. Limine download/cache behavior on the target Windows host, Unicode path conversion, xorriso ISO creation, generated ISO checksum, and booting that exact ISO still require verification. Python 3 is now a required build dependency because the script assembles `programs/PACMAN.XAS` and converts the validated XAE v2 image into a generated C include.

## Host-side tests

Run all 25 ASan/UBSan test groups and four assembler unit tests from the repository root:

```sh
./tools/run-host-tests.sh
```

The C tests use Clang with `-Wall -Wextra -Werror`, AddressSanitizer, and UndefinedBehaviorSanitizer.

| Test | Coverage |
|---|---|
| `ramfs_path_test` | Bounded XARFS path/text scanning and basic RAMFS file round trip |
| `hwinfo_host_test` | Four-page hardware report and Escape exit using mocked data |
| `keyboard_page_keys_test` | PS/2 PgUp/PgDn and Escape make/break decoding |
| `net_packet_test` | Ethernet, ARP, IPv4, ICMP, UDP and TCP packet validation/building and checksums |
| `net_state_test` | Interface validation, route lookup/metrics and ARP expiry |
| `block_partition_test` | Block I/O bounds, read-only enforcement, MBR/GPT CRC and partition bounds |
| `partition_edit_test` | MBR preview planning, 1 MiB alignment, committed create/delete/type changes, GPT/extended refusal, injected write failure and read-back mismatch |
| `ata_identify_test` | IDENTIFY word validity, LBA28/LBA48 capacity reporting, FLUSH CACHE / EXT selection, write-cache fields, optional checksum handling |
| `ata_pio_mock_test` | Mocked ATA PIO IDENTIFY, E7/EA flush selection, successful write/flush, command errors, timeout/SRST, write disarm and read-only fallback |
| `pci_scan_test` | Synthetic PCI bridges, multifunction devices, cycles, invalid ranges and truncation |
| `firmware_parse_test` | Synthetic SMBIOS/ACPI, RSDP extended checksum, HHDM translation and memory-map allowlist |
| `pfs_test` | XAPFS format/mount/write/read/remount, CRC, rename/remove, read-only and uncertain commit recovery |
| `dhcp_host_test` | DHCP DORA, transaction/server identity, subnet validation and route setup |
| `dns_host_test` | DNS A/CNAME parsing, source/question matching and compression-pointer bounds |
| `net_loopback_test` | `PING 127.0.0.1`, ICMP reply, counters and no physical NIC auto-start |
| `network_command_test` | Case-insensitive network commands, static IPv4, route setup and DMA-stop reporting |
| `rtl8139_status_test` | RTL8139 TX ownership/success separation and RX error classification |
| `e1000_status_test` | E1000 BAR decoding and descriptor status predicates |
| `sha256_test` | SHA-256 known-answer vectors |
| `http_response_test` | HTTP status/header bounds, Content-Length, chunked framing and malformed-response rejection |
| `http_download_test` | URL/request handling, DNS/TCP mocks, HTTPS refusal, status handling and writable-XAPFS gate |
| `tcp_client_test` | Synthetic TCP handshake, ACK validation, segmented receive, FIN and close |
| `xae_vm_test` | XAE v2 arithmetic, comparisons, branches, bounded memory, host-service whitelist, YIELD, invalid operands and instruction budget |
| `pacman_vm_test` | Compiles and executes the actual `PACMAN.XAS` output in XA-VM using mocked keyboard/terminal services; exercises movement, ghost updates, score loop and Escape exit |

The Python assembler tests cover XAE v2 header/checksum generation, unknown instruction and unresolved-label rejection, and declared-memory/data bounds. The PACMAN VM test proves the game source compiles and runs against a simulated terminal/keyboard; it does not prove physical keyboard input, framebuffer rendering, timing quality, or VMware gameplay.

All 25 ASan/UBSan test groups and all four assembler tests passed in the development container for this snapshot.

## Static analysis

A full-project Clang static-analysis run exceeded the execution time limit in this development session. The six storage-critical modules changed for dev12 (`ata_identify.c`, `ata_pio.c`, `block.c`, `partition_edit.c`, `pfs.c`, and `storage_command.c`) were analyzed separately with no diagnostics. Static analysis is not a proof of correctness and cannot validate device timing, hardware DMA, firmware behavior, or target-specific integration.

## Previously reported runtime baseline

The maintainer manually reported that an earlier dev6-E1000 build booted in VMware with Intel 82545EM (`8086:100F`), brought the link up, obtained a DHCP lease, pinged `8.8.8.8`, and resolved `google.com` through DNS server `192.168.3.2`. This is a user-reported earlier-version result, not an independently captured test log and not evidence that dev12 TCP/HTTP, XAE v2, XA-PAC, or XAPFS installation works on VMware.

## Required dev12 target validation

1. Run the exact dev12 `build.ps1` on the target Windows PowerShell host. Record PowerShell version, Python version, Clang/LLD versions, Limine release, xorriso version, build output, and ISO SHA-256.
2. Boot that exact ISO in VMware Workstation using UEFI optical boot. Record VMware version, virtual hardware version, firmware mode, Secure Boot, CPU/RAM configuration, and ISO hash.
3. Confirm XAE v1 compatibility and run the v2 `HELLO` / `COUNT` samples. Verify malformed XAE images fail closed.
4. Prepare a disposable IDE ATA PIO VMDK, partition and format XAPFS, run `PFS INSTALL PACMAN`, and launch `PACMAN`. Do not use a host system disk or valuable media.
5. Exercise WASD and arrow keys, wall collisions, dot collection, both ghost behaviors, lives, win/game-over state, and Escape return to Shell. Confirm the game does not leave the terminal palette/cursor in a broken state.
6. Run `PFS UNMOUNT`, fully power off the VM (do not suspend or restore a snapshot), cold boot, reprobe and remount the same XAPFS volume, then run `PACMAN` again. This verifies persistent installation rather than RAM/XARFS survival.
7. Repeat XAPFS installation and game launch with read-only mount, full file table, missing `PACMAN.XAE`, corrupted executable checksum, and write/flush/readback failure injection. The game must not run an invalid image.
8. Re-run the previously reported dev6-E1000 checks on this exact build: `PCI`, `NET START`, `IFCONFIG`, `DHCP ETH0`, `ROUTE SHOW`, `PING 8.8.8.8`, and `DNS google.com`.
9. Test dev8 TCP/HTTP against a controlled server only after the networking regression passes. Verify that downloaded files can be stored on XAPFS and survive a cold power cycle; HTTPS must remain refused until TLS trust validation is implemented.
10. Re-test the 8 MiB RAM / one-core / one-thread target and measure actual memory use and game responsiveness. Link-image size and host test duration are not substitutes for runtime measurements.

## Known limitations / not verified

- XAE v2 is a synchronous in-kernel bytecode VM. It has eight 64-bit registers, up to 8 KiB private memory, a 64-entry call stack, a 100,000-instruction slice, a bounded host-service whitelist, and cooperative `YIELD`. It does not provide ring-3 isolation, a scheduler, process concurrency, native x86 execution, arbitrary filesystem/network syscalls, or protection from every kernel-level VM defect.
- `YIELD` is a timer wait and instruction-slice checkpoint, not a real multitasking scheduler. A guest program monopolizes the synchronous execution path except while it waits through the timer service.
- XA-PAC is the first compact character-maze game: 17x9 map, WASD/arrows, dots, score, lives, one chasing ghost and one patrol ghost. It is not a pixel-perfect implementation of all original Pac-Man mechanics. Runtime play has only been tested with mocked host keyboard/terminal services so far.
- The PACMAN XAE image is included in the kernel as an installer payload because there is no general host-to-guest file transfer mechanism. It is copied to a selected writable XAPFS volume only after `PFS INSTALL PACMAN` confirmation. On later boots, probe and mount the same volume before running it. The game is not copied to volatile XARFS on every boot.
- XAPFS v1 is a flat experimental filesystem (64 files, ASCII names up to 39 characters, 1 MiB maximum file size) with no directories, permissions, journal, snapshots, encryption, or general repair. `OS:\` is a separate volatile XARFS volume.
- Historical dev12 storage was legacy IDE ATA PIO LBA28 only. The dev13 read-only AHCI backend and its limits are described in `DEV13_DESIGN.md`. ATA flush/read-verify and XAPFS power-loss durability still require disposable-VMDK and physical-device validation.
- Network drivers remain limited to Intel 82545EM (`8086:100F`) and RTL8139 (`10EC:8139`). VMXNET3, other E1000 variants, modern laptop NICs, RTL8125, Wi-Fi and USB NICs are unsupported.
- TCP is a bounded synchronous active-open client exchange, not a general socket subsystem. HTTP is plaintext HTTP/1.0 only, status 200, maximum 64 KiB body and 4 KiB header; no TLS/HTTPS, redirects, authentication, resume, compression or IPv6. A local SHA-256 fingerprint does not authenticate the server.
- The exact Windows ISO build, VMware boot, XAE v2 runtime, interactive XA-PAC play, persistent install/cold-boot loading, TCP/HTTP interoperability, physical-device behavior, and 8 MiB/one-core resource baseline were not verified in the historical dev12 run. Current dev13 status is recorded separately in `DEV13_TESTING.md`.

## Reporting a result

Include source revision, host OS, PowerShell and Python versions, Clang/LLD versions, Limine version if known, xorriso version, VMware version, firmware mode, Secure Boot state, virtual NIC model/PCI ID, virtual disk controller/model, exact command, complete output, and ISO SHA-256. Label each result as host test, static analysis, cross-build/link, ISO build, VMware runtime, physical hardware, storage durability, game runtime, or network interoperability.


### dev11-hotfix2 historical terminal and installer checks

- [x] Add a host-side framebuffer test for 256-line terminal scrollback navigation, PgUp/PgDn movement, and return-to-live behavior on an ordinary key.
- [ ] On VMware, generate more than one screen of Shell output (for example `HELP` plus additional commands), press PgUp/PgDn at the Shell prompt, and confirm that any ordinary key restores the live prompt and is entered normally.
- [ ] Confirm `PFS INSTALL PACMAN` refuses immediately without an actually mounted writable XAPFS volume and does not ask for Y/N.
- [ ] Run `DISK PROBE`, inspect `DISK INFO 0`, and only proceed if FLUSH CACHE is reported supported.

## dev12 ATA validation boundary

The dev12 host suite validates IDENTIFY parsing using synthetic 256-word payloads and validates MBR/XAPFS commit logic using memory-backed block devices with write/read-back and uncertain-commit fault injection. It does not execute real ATA port I/O, model controller timing, prove the virtual disk's flush semantics, or simulate an actual VM power cut. The target test must use a newly created disposable IDE VMDK, record `DISK INFO` raw word/capability output, initialize a blank MBR only after reviewing the target, write/verify/remount XAPFS, then power off the VM fully and cold boot. Do not use a host system disk or valuable media.


### dev12 ATA verification scope

- `ata_identify_test` exercises the pure IDENTIFY parser, including validity bits, optional checksum, LBA28 cap, and E7/EA selection.
- `ata_pio_mock_test` executes the real ATA PIO driver against mocked legacy IDE port I/O. It covers IDENTIFY, write plus flush, FLUSH CACHE EXT selection, no-flush read-only refusal, ERR capture, bounded timeout/SRST, and write-error fail-closed behavior.
- `partition_edit_test` checks MBR initialization/create/delete/type commits, read-only rejection, injected write failure, and read-back mismatch.
- `pfs_test` checks format/write/remount persistence on a memory-backed block device and uncertain metadata-commit recovery.
- These are host-side mock tests. They do not prove durability of a VMware VMDK or a physical disk after host power loss. A real disposable-IDE-VMDK cold-power-cycle test remains mandatory.
- Full-project Clang static analysis exceeded the execution time limit in this run. The ATA IDENTIFY, ATA PIO, block, partition-edit, PFS, and storage command modules were analyzed separately with no diagnostics.
