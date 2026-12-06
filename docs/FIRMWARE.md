# XA-DOS Firmware and Controller Discovery — 1.0.0-dev6-E1000

## Limine handoff

The kernel requests Limine Base Revision 6, the HHDM, memory map, SMBIOS entry point, and ACPI RSDP. Limine response pointers are HHDM virtual addresses under the requested interface; embedded SMBIOS and ACPI table addresses are physical addresses. The firmware reader converts and validates each physical range before adding the HHDM offset and dereferencing it.

Firmware table reads are accepted only when the complete requested range lies inside one allowed memory-map entry (`RESERVED_MAPPED`, `ACPI_RECLAIMABLE`, or `ACPI_NVS`). The parser does not treat arbitrary firmware-provided addresses as safe pointers.

## SMBIOS

The bounded parser supports SMBIOS 2.x and 3.x entry points, validates anchor/checksum/length, caps the total table length and structure count, checks each formatted structure length, bounds every string-set read, and requires the end-of-table structure. It extracts selected system, board, BIOS, processor, and memory-device fields into fixed-size sanitized strings/counters. It does not decode every SMBIOS structure or claim a full SPD/DIMM inventory.

## ACPI

The parser validates the RSDP legacy checksum and the full declared extended checksum for revision 2+, then validates the RSDT/XSDT root table length/checksum. It enumerates bounded child table signatures and counts known APIC, FADT, HPET, MCFG, DSDT, and SSDT tables. It does not execute AML, configure APIC routing, interpret all FADT fields, perform ACPI power transitions, or initialize PCIe ECAM.

## Storage controller discovery

`PCI` identifies mass-storage-class PCI functions from class/subclass/programming-interface fields. `DISK PROBE` separately checks only legacy ATA PIO channels. AHCI/NVMe/virtio/SCSI controllers may be visible in PCI output but are not usable by the disk driver in this snapshot.

## Device activation policy

- Firmware parsing and PCI enumeration are passive reads.
- The ATA probe is user initiated and issues IDENTIFY only. Its block devices are read-only by default.
- Intel 82545EM/E1000 (`8086:100F`) and RTL8139 (`10EC:8139`) devices are not initialized at boot. `NET START` is the explicit activation command; the selector prefers exact E1000, then falls back to RTL8139.
- PCI bus mastering is never enabled by generic PCI enumeration. A supported NIC driver enables it only after allocating and validating its own DMA buffers below 4 GiB; E1000 first enables memory decoding while keeping Bus Master Enable clear.
- Storage writes require an explicit disk write-arm command and a separate volume format confirmation.

## Tests and limitations

`firmware_parse_test.c` uses synthetic SMBIOS/ACPI structures and a memory-map-backed reader. It tests checksums, bounds, HHDM conversion, and rejection of a USABLE memory range. It does not prove that a specific firmware's tables are complete or conformant. Real UEFI/BIOS firmware testing remains required.
