# XA-DOS Hardware Inspector (`HW`)

## Purpose

`HW` is a keyboard-only, passive hardware report. It is designed as the first
step toward a maintenance environment while keeping safety and reliability
ahead of feature count. The report is split into pages; it does not use a mouse
or a graphical scroll bar.

## Controls

- `PgDn`: next page.
- `PgUp`: previous page.
- `Esc`: return to the shell.

The hardware data is collected once when `HW` is entered. Page changes only
redraw the cached snapshot; they do not rescan devices.

## Data available through 1.0.0-dev6

| Section | Source | Meaning |
|---|---|---|
| CPU vendor / brand | CPUID | Processor identification strings returned by the CPU. |
| Family / model / stepping | CPUID leaf 1 | Decoded processor identification fields. |
| Feature flags | CPUID leaf 1 | CPU-advertised SSE/AVX-related flags, not proof that the OS has enabled every feature. |
| Managed usable memory | Limine memory map as consumed by PMM | Usable pages managed by the current physical allocator; not a complete SPD/DIMM inventory. |
| Free / allocated pages | PMM counters | Allocator accounting at the time the report is opened. |
| Display mode | Limine framebuffer response | Active framebuffer dimensions, pitch, and bits per pixel; not the discrete GPU model. |
| PCI inventory | Conventional PCI configuration space | BDF, numeric vendor/device IDs, class/subclass and scan counts. |

AVX, XSAVE, and OSXSAVE are shown only as CPUID flags. The current report does not
read `XCR0`, does not independently verify the active extended-state mask, and
does not execute AVX instructions.

## Firmware and controller information

`FWINFO` separately displays bounded SMBIOS and ACPI parser results. SMBIOS extracts selected system, baseboard, BIOS, processor and memory-device fields. It does not decode every structure or SPD data. ACPI validates the RSDP and RSDT/XSDT table checksums and counts selected child-table signatures; it does not execute AML, configure interrupt routing, or power off the machine. See [`FIRMWARE.md`](FIRMWARE.md).

The PCI inventory can show storage/network/display controller class codes, but does not automatically make a detected device usable. `DISK PROBE` separately checks supported legacy ATA PIO devices; `NET START` separately activates a supported Intel 82545EM/E1000 or RTL8139. No model, link state, SMART health, USB peripheral inventory, or DIMM SPD details are guessed when the source does not provide them.

## Passive-mode boundary

The `HW` command (apart from keyboard UI input and framebuffer output):

- Executes CPUID and reads already-initialized boot/allocator metadata.
- Performs one bounded conventional PCI configuration scan when opened. It selects a config dword through CF8 and reads CFC; it does not write device configuration registers.
- Uses the already-parsed cached SMBIOS/ACPI summary only through the separate `FWINFO` view; it does not activate firmware-described devices.
- Does not enable bus mastering, configure DMA, initialize a driver, transmit/receive packets, or write XARFS/XAPFS.
- Does not allocate from the heap for its page-rendered report.

This describes `HW` / `FWINFO`; it is not a claim that the entire dev6 kernel is passive. `NET START` explicitly enables a supported Intel 82545EM/E1000 or RTL8139 device, and `DISK ARM-WRITE` explicitly authorizes writes to a probed legacy ATA disk.

This is a property of the inspector command, not a claim that the entire
pre-release kernel has a complete security model. XA-DOS currently has no user
mode isolation, no process sandbox, and no general memory-protection boundary
for XAE programs. Those limitations remain important.

## Future expansion

1. Add more tested NIC backends (for example other E1000/e1000e IDs) and storage backends (AHCI/NVMe/virtio) without weakening the default-off / default-read-only policy.
2. Add TCP, TFTP and a download manager only after sockets, TLS verification, temporary-file limits, and persistent commit semantics are tested.
3. Expand SMBIOS/ACPI coverage and device-specific diagnostics without trusting unvalidated firmware pointers.
4. Add USB HID and additional maintenance tooling after driver reset, DMA, timeout, and error-recovery review.

## PCI device inventory (1.0.0-dev6)

The `HW` report now includes PCI scan counts, and the standalone `PCI`
command displays BDF, numeric vendor/device IDs, class/subclass and broad
class names. The PCI scan is passive with respect to device registers: only
CF8 configuration-address selection is written, while CFC configuration data
is read. No device config register is written and no driver/DMA/MMIO setup is
performed. Full details and limitations are in [`PCI_DISCOVERY.md`](PCI_DISCOVERY.md).
