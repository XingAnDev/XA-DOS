# Intel 82545EM / E1000 Driver Notes — XA-DOS 1.0.0-dev6-E1000

## Supported device

The current experimental backend binds only PCI vendor/device ID `8086:100F`, identified as the Intel 82545EM copper Gigabit Ethernet controller. Other E1000-family IDs are not implicitly supported. The driver is intended to cover the VMware PRO/1000 MT virtual adapter configuration that exposes this PCI ID.

The network stack prefers this exact E1000 device when `NET START` is requested. If it is absent and E1000 has not entered DMA quarantine, the selector attempts the existing RTL8139 (`10EC:8139`) backend. Physical interfaces remain down during boot.

## Resource handling

- BAR0 is read from PCI configuration space. The driver decodes 32-bit or 64-bit memory BAR forms without writing all ones to probe BAR size.
- I/O BARs, reserved memory BAR types, zero/out-of-range addresses, and ranges overlapping PMM-managed usable RAM are rejected.
- BAR0 register space is mapped at a reserved kernel virtual range with x86 `PCD|PWT` page flags for uncached MMIO. The current implementation assumes the standard x86 PAT layout used by the boot environment; alternate PAT configuration is not negotiated.
- The driver uses legacy PCI configuration mechanism #1 through CF8/CFC. PCIe ECAM and extended capability parsing are not implemented.

## DMA layout

The driver allocates one contiguous 18-page region below 4 GiB:

| Region | Size | Purpose |
|---|---:|---|
| RX descriptor ring | 4 KiB | 16 × 16-byte legacy descriptors |
| TX descriptor ring | 4 KiB | 16 × 16-byte legacy descriptors |
| RX buffers | 32 KiB | 16 × 2 KiB buffers |
| TX buffers | 32 KiB | 16 × 2 KiB buffers |

The descriptor structures are compile-time asserted to 16 bytes. TX buffers are not reused until the device returns descriptor `DD`; the driver separately checks descriptor error bits before reporting a successful send. RX buffers are copied only after `DD` and `EOP`, a valid Ethernet frame length, and zero descriptor error flags. Invalid ordinary frames are discarded and their descriptor slots are rearmed; impossible descriptor state is not interpreted as a valid packet.

The datapath is polling-only. It does not install an interrupt handler, MSI/MSI-X, multi-queue support, jumbo frames, VLAN management, promiscuous mode, PHY-management UI, or EEPROM-write support.

## Activation sequence

`NET START` is the explicit hardware activation boundary. The driver:

1. Scans for the exact PCI ID `8086:100F`.
2. Reads and decodes BAR0 without probing or changing its size.
3. Maps only the register aperture as uncached MMIO.
4. Allocates and initializes bounded DMA descriptors and buffers below 4 GiB.
5. Enables PCI Memory Space Enable while keeping Bus Master Enable clear.
6. Resets the controller with a bounded wait, waits for EEPROM auto-read completion, and validates the factory MAC in RAL0/RAH0.
7. Programs RX/TX descriptor rings and receive filtering without promiscuous mode.
8. Enables PCI Bus Master Enable and verifies the configuration readback before enabling receive/transmit engines.
9. Exposes the interface to the existing Ethernet/ARP/IPv4/ICMP/UDP network path.

The driver does not run DHCP, DNS, or send network packets automatically during boot. After a successful `NET START`, the user may run `IFCONFIG`, `DHCP ETH0`, `PING`, or `DNS` explicitly.

## Stop and DMA safety

`NET STOP` first disables receive/transmit engines and masks device interrupts, then clears PCI Bus Master Enable and verifies it by reading PCI configuration space. DMA pages are freed only after the disable is confirmed. If the configuration write/readback fails, the driver retains the DMA region and MMIO mapping, marks the backend quarantined, and refuses restart until a later verified stop or reboot. The stop path leaves Bus Master Enable clear rather than restoring a firmware-provided enabled bit.

The driver does not claim protection against a malicious or defective PCI device, chipset-level DMA remapping is not implemented, and no IOMMU is configured. Test only in a disposable VM or on hardware where the device and its DMA behavior are trusted.

## Current verification status

The E1000 source compiles as part of the freestanding kernel. Host-side `e1000_status_test` checks 32/64-bit BAR decoding, rejects I/O/reserved/invalid addresses, and tests TX `DD`/error and RX `DD`/`EOP`/length predicates. Clang static analysis is run against the driver and its surrounding stack/memory modules.

These tests do **not** emulate the 82545EM register model or DMA engine. The maintainer reported successful runtime use of the earlier dev6-E1000 snapshot in VMware: link up, DHCP lease, `PING 8.8.8.8`, and DNS A lookup. This is not an independently captured test log and does not verify the exact dev8 source. The dev8 Windows PowerShell ISO build, VMware TCP/HTTP path, and physical E1000 hardware remain unverified. PCI enumeration alone proves device discovery only; it does not prove BAR mapping, reset, EEPROM access, DMA, link, or network interoperability.

## References

- Intel, *82545EM/82545GM/82546EB/82546GB Gigabit Ethernet Controllers Design Guide*.
- Intel 82545EM datasheet and register programming documentation.
- Linux `e1000` driver and VMware/VirtualBox E1000 device models as implementation cross-checks.


### Transmit inter-packet gap

The 82545EM copper default is programmed as `IPGT=8`, `IPGR1=8`, and `IPGR2=6`. The driver does not apply the older 82542 `IPGT=10` value. This setting is based on the 8254x programming reference and established e1000 driver definitions; it remains subject to runtime interoperability testing on the target adapter.
