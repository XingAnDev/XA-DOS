# PCI device discovery

## Scope in 1.0.0-dev6-E1000

XA-DOS adds a bounded, read-only PCI Configuration Mechanism #1 enumerator.
It starts at bus 0 and follows only structurally valid PCI-to-PCI bridge
secondary-bus links. A 256-entry bus queue/visited set prevents duplicate bus
visits and bridge cycles. The scanner examines at most 32 device numbers and
8 functions per bus, and retains at most 128 functions for display.

The scanner reads the first 256 bytes of conventional PCI configuration space
through the legacy CF8/CFC mechanism. It extracts the BDF address, vendor/device
ID, revision, programming interface, subclass, class code, and header type.

## Commands

- `HW` now includes the number of PCI functions and buses discovered.
- `PCI` shows the device list, eight entries per page. Use `PgUp` / `PgDn` to
  navigate and `Esc` to return to the shell.

Each row shows the BDF address (`bus:device.function`), numeric vendor/device
IDs, class/subclass, and a broad class label. The class label is not a vendor
identity database and does not claim a device is supported by a driver.

## Safety boundary

- The scanner writes only the PCI configuration-address selector at I/O port
  `0xCF8`, then reads the selected dword from `0xCFC`. It does not write a PCI
  device configuration register.
- The generic scanner does not size-probe BARs, enable I/O/memory decoding,
  enable bus mastering, allocate DMA buffers, map MMIO, reset devices, or bind
  drivers. A separate device-specific driver may do so only through an explicit
  command and after its own resource checks. In the dev8 snapshot, supported activation is limited to the
  Intel 82545EM (`8086:100F`) and RTL8139 (`10EC:8139`) drivers via `NET START`.
- It is run only when the user invokes `HW` or `PCI`; it is not part of early
  boot device activation.
- The current kernel is single-core and keeps interrupts disabled. Before
  adding interrupts, SMP, or concurrent PCI users, configuration access must
  be serialized and protected against interleaving.
- This implementation uses legacy configuration mechanism #1, not PCIe ECAM.
  Platforms where CF8/CFC is absent or inaccessible may report no functions.
  Extended PCIe configuration space is not scanned.
- Bridge traversal validates the bridge's primary bus against the current bus,
  and requires a nonzero secondary bus not greater than subordinate. Cycles and
  repeated secondary-bus links are ignored.

## Explicit limitations

Enumeration means only that configuration space returned a valid-looking
function ID. It does not prove the device is healthy, connected, correctly
powered, or usable. It does not identify vendor names, disk contents, SMART
health, or USB-attached peripherals. PCI class codes help identify controller
categories. Only the explicitly selected Intel 82545EM (`8086:100F`) and
RTL8139 (`10EC:8139`) backends are connected to live drivers; other discovered
devices remain identification-only.

The host-side test uses an injected synthetic configuration reader. It does not
execute `inl` / `outl` and is not a substitute for VMware or physical-machine
validation. The Windows ISO build and runtime checks must be recorded separately.
