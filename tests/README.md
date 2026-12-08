# XA-DOS host tests

Run the complete host-side suite from the repository root:

```sh
./tools/run-host-tests.sh
```

The runner compiles 25 C test groups with Clang, `-Wall -Wextra -Werror`, AddressSanitizer and UndefinedBehaviorSanitizer, and then runs four XAS assembler unit tests. The tests use synthetic packet buffers, fake disks, mock network peers, and a mocked keyboard/terminal for XA-PAC; they do not execute privileged hardware I/O or replace Windows ISO / VMware / physical-device validation.

Coverage includes XARFS, hardware-report and keyboard paging, Ethernet/ARP/IPv4/ICMP/UDP/TCP parsing, interface/route/ARP state, block and partition bounds, MBR edit planning and write/read-back failure injection, ATA IDENTIFY capability/flush parsing, mocked ATA PIO read/write/flush/error/timeout recovery, PCI enumeration, SMBIOS/ACPI parsing, XAPFS recovery, DHCP, DNS, loopback networking, Shell network commands, RTL8139/E1000 descriptor status, SHA-256, HTTP, TCP client exchange, XAE v2 sandboxing, and execution of the compiled `programs/PACMAN.XAS` game.

For the exact test matrix and target validation requirements, see [`../docs/TESTING.md`](../docs/TESTING.md).
