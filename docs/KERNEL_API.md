# XA-DOS 1.0.0-dev11 — Kernel C Interfaces

This document describes the C declarations exposed by the headers in `include/`. These are **kernel-internal interfaces**, not a stable user-space ABI. XAE v2 exposes only the bounded host callbacks described below; it does not expose general kernel functions. No syscall entry point or ring-3 ABI exists in dev11.

## `include/xa.h` — Core, architecture, console, keyboard, timer, and speaker

### Architecture and serial

| Prototype | Behavior |
|---|---|
| `void arch_outb(uint16_t port, uint8_t value)` | Write one byte to an x86 I/O port. Privileged kernel operation. |
| `uint8_t arch_inb(uint16_t port)` | Read one byte from an x86 I/O port. Privileged kernel operation. |
| `void arch_outl(uint16_t port, uint32_t value)` | Write one 32-bit value to an x86 I/O port. Privileged kernel operation; used to select a PCI configuration dword. |
| `uint32_t arch_inl(uint16_t port)` | Read one 32-bit value from an x86 I/O port. Privileged kernel operation; used to read PCI configuration data. |
| `void arch_cli(void)` | Disable maskable interrupts on the current CPU. |
| `void arch_halt(void)` | Disable interrupts and halt forever (`noreturn`). |
| `void serial_init(void)` | Initialize the serial debug output. |
| `void serial_write(const char *text)` | Write a NUL-terminated string to serial output. |

### Framebuffer terminal

| Prototype | Behavior |
|---|---|
| `bool terminal_init(void *framebuffer, uint64_t width, uint64_t height, uint64_t pitch, uint16_t bpp, uint8_t memory_model, uint8_t red_size, uint8_t red_shift, uint8_t green_size, uint8_t green_shift, uint8_t blue_size, uint8_t blue_shift)` | Initialize the framebuffer console from Limine framebuffer metadata. Current implementation requires a 32-bit RGB framebuffer and minimum console dimensions. Returns `false` for unsupported metadata. |
| `void terminal_clear(void)` | Clear the framebuffer and reset the text cursor. |
| `void terminal_putc(char c)` | Output one ASCII character; supports newline, carriage return, backspace, and tab expansion. Non-printable/non-ASCII bytes are rendered as `?` except handled controls. |
| `void terminal_write(const char *text)` | Output a NUL-terminated string. |
| `void terminal_write_u64(uint64_t value)` | Output an unsigned 64-bit decimal integer. |
| `void terminal_newline(void)` | Advance to the next terminal line. |
| `void terminal_cursor_set(bool visible)` | Show/hide the DOS-style block cursor at the current insertion cell. |
| `uint32_t terminal_get_columns(void)` / `terminal_get_rows(void)` | Return the active framebuffer terminal dimensions in text cells. |
| `void terminal_set_cursor(uint32_t column, uint32_t row)` | Move the text cursor to a clamped cell position. Used by the bounded XAE v2 screen service. |
| `void terminal_set_color(uint8_t foreground, uint8_t background)` | Select bounded 16-color foreground/background palette indices. |

### Keyboard

| Prototype | Behavior |
|---|---|
| `void keyboard_init(void)` | Enable and initialize the first PS/2 port for polling. |
| `int keyboard_getchar(void)` | Poll for one decoded key. Returns ASCII values for supported keys (including Escape as 27) and `XA_KEY_UP`, `XA_KEY_DOWN`, `XA_KEY_LEFT`, `XA_KEY_RIGHT`, `XA_KEY_PAGEUP`, or `XA_KEY_PAGEDOWN` for supported extended keys. May wait indefinitely for input. |
| `int keyboard_try_getchar(void)` | Non-blocking decoded-key poll. Returns `-1` when no complete key event is available; used by XAE v2 `KEYPOLL`. |

Key constants are declared in `xa.h`. The current driver is PS/2 set-1 polling; it is not a USB HID driver.

### Timer and PC speaker

| Prototype | Behavior |
|---|---|
| `void timer_init(void)` | Program PIT channel 0 for the driver's millisecond timing loop. |
| `void timer_wait_ms(uint32_t milliseconds)` | Busy-wait for approximately the requested number of PIT milliseconds. |
| `void speaker_beep_ms(uint32_t duration_ms)` | Program PIT channel 2 and enable the PC speaker for the requested duration. |
| `void speaker_off(void)` | Disable the PC speaker gate bits. |

These routines use legacy x86 PIT/PC-speaker I/O ports. They are hardware-specific and not a general audio API.

### Kernel control entry points

| Prototype | Behavior |
|---|---|
| `void shell_run(void)` | Enter the non-returning command interpreter loop. |
| `void xa_shutdown(void)` | Print the shutdown message, disable the speaker, and halt the CPU; no ACPI power-off. |
| `void xa_reboot(void)` | Request reset through the 8042 keyboard-controller interface; halts if reset does not occur. |

## `include/xa_hwinfo.h` — Hardware report (no device activation)

| Prototype | Behavior |
|---|---|
| `void hwinfo_init(uint64_t width, uint64_t height, uint64_t pitch, uint16_t bpp, uint64_t framebuffer_count, uint64_t memmap_entry_count)` | Cache display and boot memory-map metadata supplied by Limine. Does not probe or activate a device. |
| `void hwinfo_show(void)` | Collect CPU CPUID fields, PMM counters, and one bounded read-only PCI scan per invocation, then display the snapshot. `PgUp`/`PgDn` change pages without rescanning; `Esc` exits. It does not allocate heap memory, write PCI device registers, activate devices, configure DMA, or perform network I/O. |

The report only displays data actually available in this snapshot. It enumerates conventional PCI configuration space. `FWINFO` displays bounded SMBIOS/ACPI parsing results. This does not decode all firmware structures or identify USB peripherals, SMART health, or every NIC link state. See [`HARDWARE_INSPECTOR.md`](HARDWARE_INSPECTOR.md), [`FIRMWARE.md`](FIRMWARE.md), and [`PCI_DISCOVERY.md`](PCI_DISCOVERY.md).

## `include/xa_net.h` — Bounded network packet primitives

These routines inspect or build caller-supplied buffers. They do not allocate memory, touch hardware ports, send frames, or register a network interface.

| API | Behavior |
|---|---|
| `uint16_t xa_net_checksum(const void *data, size_t length)` | Compute the Internet one's-complement checksum. |
| `xa_net_parse_ethernet(...)` | Validate an Ethernet II header and return a bounded payload view for IPv4/ARP EtherTypes. |
| `xa_net_parse_arp(...)` | Validate Ethernet/IPv4 ARP field sizes and request/reply opcodes. |
| `xa_net_parse_ipv4(...)` | Validate IPv4 version, IHL, total length, header checksum, TTL, and fragment offset. Fragment reassembly is not implemented. |
| `xa_net_parse_icmpv4(...)` | Validate the ICMP checksum and return type/code/identifier/sequence/payload fields. |
| `xa_net_parse_udp(...)` | Validate UDP length and the IPv4 pseudo-header checksum when the UDP checksum is nonzero. |
| `xa_net_parse_tcp(...)` | Validate TCP data offset and the TCP pseudo-header checksum. This is not a TCP connection implementation. |
| `xa_net_build_ethernet(...)`, `xa_net_build_ipv4(...)`, `xa_net_build_icmp_echo(...)` | Construct bounded Ethernet II, IPv4, and ICMP Echo packets in caller-owned buffers. |

All parsers return an `xa_net_result_t`. Payload pointers in view structures borrow the original input buffer and must not outlive it. Callers must validate the returned result before reading any view. Unsupported fragmentation is rejected rather than partially interpreted.

## `include/xa_net_state.h` — Network configuration data models

| API | Behavior |
|---|---|
| `void xa_net_state_init(void)` | Clear the fixed-capacity interface, route, and ARP tables. |
| `int xa_netif_register(...)` | Register a validated unicast MAC/name/MTU tuple; returns a small interface index or `-1`. No NIC is probed. |
| `bool xa_netif_set_ipv4(...)` / `xa_netif_set_up(...)` / `xa_netif_get(...)` | Validate/store IPv4 address, contiguous netmask, same-subnet gateway, and administrative state. |
| `bool xa_net_route_add(...)` / `xa_net_route_remove(...)` | Add/update/remove a bounded route entry after mask, destination, interface, and gateway validation. |
| `bool xa_net_route_lookup(...)` | Select an active route by longest-prefix match, then lowest metric, and return the next hop. |
| `bool xa_net_arp_update(...)` / `xa_net_arp_lookup(...)` / `xa_net_arp_expire(...)` | Maintain a bounded in-memory ARP cache with caller-supplied monotonic time and expiry lifetime. |

These tables are single-core, unsynchronized bootstrap structures connected to the polling Intel 82545EM/E1000 and RTL8139 IPv4 paths and network Shell commands. An interrupt-driven/SMP implementation needs explicit locking and ownership rules.

## `include/xa_block.h` — Block-device contract and partition discovery

| API | Behavior |
|---|---|
| `bool xa_block_read(...)` | Invoke a registered backend read for 512-byte sectors after validating device, buffer, transfer count, and LBA range. |
| `bool xa_block_write(...)` | Invoke a backend write only when the device is explicitly writable and all bounds pass. |
| `uint32_t xa_crc32(...)` | Compute CRC32 using the reflected IEEE polynomial. |
| `size_t xa_partition_scan(...)` | Read MBR/GPT metadata through the supplied block backend. Returns count, `0` for empty/unsupported MBR, or `SIZE_MAX` on malformed/read error. Copies at most 16 results; GPT checks header/entry CRCs and partition bounds. |

The block layer is backed by explicit legacy IDE/PATA ATA PIO and a separate read-only AHCI SATA DMA backend. ATA PIO disks start read-only; writes require a separate user command. AHCI disks remain hardware read-only. MBR/GPT discovery remains read-only. XAPFS V1/V2 can be mounted separately on a selected partition; it does not make XARFS persistent. See `xa_ata.h`, `xa_ahci.h`, `xa_pfs.h`, `BLOCK_STORAGE.md`, and `XAPFS.md`.

## `include/xa_firmware.h` — SMBIOS and ACPI summaries

| API | Behavior |
|---|---|
| `xa_smbios_parse(...)` | Parse a bounded SMBIOS entry point/table through an injected physical-reader callback; validates entry checksum, structure/string bounds and end-of-table marker. |
| `xa_acpi_parse(...)` | Validate RSDP/RSDT/XSDT lengths/checksums and count bounded child table signatures. Does not execute AML. |
| `xa_firmware_init(...)` | Normalize Limine HHDM pointers, keep the HHDM offset/memory map, and build cached SMBIOS/ACPI summaries. Physical table reads must lie entirely in allowed mapped memory-map types. |
| `xa_firmware_show()` | Display the cached `FWINFO` report. |

## `include/xa_ata.h` — Legacy ATA PIO

| API | Behavior |
|---|---|
| `xa_ata_probe()` | Explicitly probe legacy IDE primary/secondary master/slave devices using IDENTIFY. Accepts ATA LBA28 only. |
| `xa_ata_get_info(...)` / `xa_ata_get_block(...)` | Return information or a 512-byte block interface for a detected device. Devices start read-only. |
| `xa_ata_arm_write(index, true)` | Enable writes only after the Shell confirmation command. The driver uses bounded PIO polling and ATA FLUSH CACHE. |

The separate `include/xa_ahci.h` backend handles one AHCI controller and bounded read-only 512-byte DMA reads; AHCI write/flush, hot-plug, multiple controllers, NVMe, SCSI, virtio and USB storage remain unsupported. Do not use the ATA write arm on a valuable physical disk during development.

## `include/xa_pfs.h` — XAPFS V1/V2

XAPFS is a flat persistent filesystem on an explicitly selected block-device partition. V1 remains mountable; new formats use V2 with a CRC-protected CLEAN/DIRTY state and explicit recovery gate. Both versions have a 64-file table, 39-character ASCII names, 1 MiB maximum per file, copy-on-write extents, two metadata tables/superblocks, generations and CRC32 validation. A failed/uncertain superblock commit invalidates the mount and requires remount/recovery. `xa_pfs_format` is destructive within the selected volume. CRC32 is not cryptographic authentication. See [`XAPFS.md`](XAPFS.md).

## `include/xa_rtl8139.h` — RTL8139 NIC backend

The RTL8139 (`10EC:8139`) polling driver allocates bounded DMA buffers below 4 GiB and is started only by `NET START`. It is one of two live NIC backends in this snapshot; the other is the exact Intel 82545EM (`8086:100F`) backend described below. Neither backend supports VMXNET3, RTL8125, Wi-Fi, or arbitrary PCI network devices. DMA and privileged device I/O are single-core bootstrap code and require further physical-device validation.

## `include/xa_e1000.h` — Intel 82545EM NIC backend

The polling backend supports only Intel `8086:100F` (82545EM copper). It uses a reserved uncached MMIO alias, a single contiguous DMA allocation below 4 GiB, 16 RX and 16 TX legacy descriptors, and 2 KiB buffers. `xa_e1000_start` is explicit; boot does not start the NIC. The driver keeps PCI Bus Master Enable clear while preparing rings, then verifies it after enabling. `xa_e1000_stop` disables queues and verifies bus-master disable before freeing DMA pages; otherwise the buffers remain quarantined. BAR decoding and descriptor-status predicates are separately unit-tested. The maintainer reported successful dev6-E1000 bring-up in VMware with this PCI ID, DHCP, ICMP and DNS. The exact dev8 image and its TCP/HTTP path still require separate target validation.


## `include/xa_dhcp.h` and `include/xa_dns.h` — UDP clients

`xa_dhcp_configure` performs bounded initial DHCP DORA acquisition and installs IPv4/routes/DNS state. It does not renew/release leases. `xa_dns_lookup` resolves A records and bounded CNAME chains through a selected IPv4 DNS server; it validates transaction/question/source and compression bounds. No DNS cache, AAAA, DNSSEC, encrypted DNS, or TCP fallback is implemented.

## `include/xa_net_stack.h` — Network stack and bounded TCP client

| API | Behavior |
|---|---|
| `xa_net_start()` / `xa_net_stop()` | Explicitly activate or stop a supported NIC. Network hardware remains down at boot. |
| `xa_net_ping_ipv4(...)` | Send one bounded ICMPv4 Echo request and wait for a matching response. |
| `xa_net_tcp_exchange(...)` | Perform one synchronous TCP active-open transaction: SYN/SYN-ACK, one request segment up to 1,200 bytes, ACK validation, bounded in-order response, retry/time limits, and best-effort close. The caller owns both buffers. It is not a persistent socket object, listener, concurrent TCP API, or full POSIX socket subsystem. |
| `xa_net_udp_exchange(...)` / `xa_net_resolve_ipv4(...)` | Bounded UDP request/response and ARP neighbor resolution helpers used by DHCP/DNS/HTTP paths. |

The TCP client has a fixed advertised 8 KiB receive window and does not implement congestion control, SACK, window scaling, IPv6, IP fragmentation reassembly, out-of-order buffering, or CSPRNG-backed initial sequence numbers. See [`TCP_SOCKET.md`](TCP_SOCKET.md).

## `include/xa_http.h` and `include/xa_sha256.h` — HTTP download and fingerprint

| API | Behavior |
|---|---|
| `xa_http_parse_response(...)` | Parse bounded HTTP/1.x status/headers and Content-Length, chunked, or close-delimited framing. Reject ambiguous or malformed framing. |
| `xa_http_download(url, filename)` | Perform an HTTP/1.0 GET using the bounded TCP client, accept status 200, stage at most 64 KiB, and commit to an explicitly mounted writable XAPFS volume. HTTPS and redirects are rejected. |
| `xa_sha256_compute(data, length, digest)` | Compute SHA-256 over caller-provided bytes. In the downloader this is a local fingerprint only, not remote authentication. |

HTTP headers are capped at 4 KiB and the body at 64 KiB. The shell input line is 128 bytes including NUL, so command-line URLs are practically limited to 127 input bytes. The downloader reads the committed XAPFS file back and validates its CRC32; CRC32 detects accidental storage corruption and does not authenticate a plaintext server. See [`HTTP_DOWNLOAD.md`](HTTP_DOWNLOAD.md).

## `include/xa_fs.h` — XARFS

### Constants

- `XA_FS_PATH_MAX`: 128 bytes including NUL terminator.
- `XA_FS_FILE_MAX`: 4096 bytes per file.

### Result values

`xa_fs_result_t`:

| Value | Meaning |
|---|---|
| `XA_FS_OK` | Operation succeeded. |
| `XA_FS_NOT_FOUND` | Path does not exist. |
| `XA_FS_ALREADY_EXISTS` | A node with the same name already exists in the parent. |
| `XA_FS_NOT_DIRECTORY` | A path component or parent is not a directory. |
| `XA_FS_IS_DIRECTORY` | A file operation targeted a directory. |
| `XA_FS_NAME_TOO_LONG` | Name is empty or exceeds the 23-character implementation limit. |
| `XA_FS_NO_SPACE` | All allocatable node slots are occupied. |
| `XA_FS_INVALID_PATH` | Path is malformed, too long, or references an unsupported volume. |
| `XA_FS_DIRECTORY_NOT_EMPTY` | `rmdir` targeted a non-empty directory. |
| `XA_FS_FILE_TOO_LARGE` | File payload exceeds 4096 bytes or read buffer capacity is insufficient. |

### Functions

| Prototype | Behavior |
|---|---|
| `void xa_fs_init(void)` | Reset all nodes and initialize `OS:\`, `README.TXT`, and `SYSTEM\VERSION.TXT`. All prior RAM contents are discarded. |
| `void xa_fs_getcwd(char *buffer, size_t capacity)` | Write the current absolute path into the caller's buffer, truncated to fit. |
| `void xa_fs_print_cwd(void)` | Print the current absolute path. |
| `void xa_fs_list(const char *path)` | Print a directory listing or a file's size. `NULL`/empty path means current directory. |
| `void xa_fs_tree(const char *path)` | Recursively print the selected directory tree; `NULL`/empty means current directory. |
| `void xa_fs_df(void)` | Print fixed node capacity and current file-payload byte use. |
| `xa_fs_result_t xa_fs_chdir(const char *path)` | Change the current directory. |
| `xa_fs_result_t xa_fs_mkdir(const char *path)` | Create a directory node. |
| `xa_fs_result_t xa_fs_touch(const char *path)` | Create an empty file if absent; an existing regular file is accepted. |
| `xa_fs_result_t xa_fs_write(const char *path, const char *data, bool append)` | Create or overwrite text, or append text. Append inserts a newline first if the existing file is non-empty and lacks a trailing newline. |
| `xa_fs_result_t xa_fs_write_bytes(const char *path, const void *data, size_t size)` | Create or overwrite a binary file. `data == NULL` is valid only when `size == 0`. |
| `xa_fs_result_t xa_fs_read_bytes(const char *path, void *buffer, size_t capacity, size_t *size_out)` | Read a regular file. If supplied, `size_out` receives the file size before the capacity check. Returns `XA_FS_FILE_TOO_LARGE` when `capacity` is too small. |
| `size_t xa_fs_complete(const char *partial, char *replacement, size_t capacity, bool *unique, bool *is_directory)` | Resolve path-component completion against the current RAM tree. Returns the number of matches; writes the common-prefix replacement. |
| `void xa_fs_print_completions(const char *partial)` | Print matching path-component candidates. |
| `xa_fs_result_t xa_fs_cat(const char *path)` | Print file contents directly to the terminal. |
| `xa_fs_result_t xa_fs_remove(const char *path, bool directory)` | Remove a file (`false`) or an empty directory (`true`). Root cannot be removed. |

Paths are case-insensitive for ASCII letters, accept `/` and `\`, and support `.` and `..`. The only accepted explicit volume is `OS:`. Relative paths are resolved from the current directory. Names containing spaces are not supported by the Shell parser.

## `include/xa_vm.h` — XAE v2 guest runtime contract

- `xa_vm_host_t` is a callback table supplied by the kernel. Guest bytecode can use only the explicitly provided keyboard poll, monotonic time, bounded yield, terminal clear/locate/character/color, and print callbacks.
- `xa_vm_execute_v2(...)` executes a code segment against caller-allocated private guest memory. The interpreter validates the code size, entry offset, register indices, operand lengths, branch targets, private-memory bounds, fixed call stack and per-slice instruction budget.
- `XA_VM_V2_MAX_MEMORY` is 8192 bytes, `XA_VM_V2_MAX_STEPS_PER_SLICE` is 100,000, and `XA_VM_V2_MAX_YIELD_MS` is 1000 ms.
- `YIELD` waits through the host timer callback and resets the current instruction slice. It is not a scheduler or process preemption mechanism.
- No callback exposes a kernel pointer, file handle, network socket, raw port I/O, MMIO, DMA or native-code execution.

## `include/xa_memory.h` — PMM, heap, and VMM

`XA_VM_UNCACHED` requests x86 PCD|PWT page attributes for device MMIO aliases. `vm_map_mmio_range` and `vm_unmap_mmio_range` map bounded page-aligned apertures in the current kernel address space; they do not configure PCI BARs or make a device safe to access by themselves. The E1000 driver performs BAR validation, memory-overlap checks, and PCI command sequencing separately.

### Constants and flags

- `XA_PAGE_SIZE`: 4096 bytes.
- `XA_VM_WRITE`: request a writable page-table entry.
- `XA_VM_USER`: request user-accessible page-table entries. This flag does **not** create a user process or switch to ring 3 by itself.

### Statistics

`xa_memory_stats_t` contains:

- `total_usable_pages`, `free_pages`, `allocated_pages`;
- `hhdm_offset`, `max_physical_address`;
- `heap_allocations`, `heap_pages`.

### Initialization and statistics

| Prototype | Behavior |
|---|---|
| `bool memory_init(void *memmap_response, uint64_t hhdm_offset)` | Initialize the PMM from a Limine memory-map response and HHDM offset. Returns false if initialization data is absent or no eligible pages are found. |
| `void memory_get_stats(xa_memory_stats_t *stats)` | Fill the supplied statistics structure. |
| `void memory_print_summary(void)` | Print physical page counts, approximate free MiB, HHDM offset, and the PMM physical limit. |
| `bool memory_self_test(void)` | Exercise a two-page PMM allocation and a small heap allocation/write/free sequence. |

### Physical page allocator (PMM)

| Prototype | Behavior |
|---|---|
| `uint64_t pmm_alloc_pages(size_t count)` | Allocate a contiguous run of zero-filled pages; return physical base address or 0 on failure. |
| `uint64_t pmm_alloc_page(void)` | Allocate one page. |
| `bool pmm_free_pages(uint64_t physical_address, size_t count)` | Validate and free a page run. Rejects unaligned addresses, non-usable pages, and pages that are not currently allocated. |
| `bool pmm_free_page(uint64_t physical_address)` | Free one page. |
| `void *pmm_phys_to_virt(uint64_t physical_address)` | Convert a physical address to its HHDM virtual address; returns `NULL` before PMM initialization or on overflow. |

The current PMM uses a static bitmap, considers only Limine usable ranges, excludes physical memory below 1 MiB, and caps managed physical addresses at 64 GiB. It is a single-core bootstrap allocator without locks/SMP safety.

### Kernel heap

| Prototype | Behavior |
|---|---|
| `void *kmalloc(size_t size)` | Allocate `size` bytes using a contiguous PMM page run; returns `NULL` on failure. A header is stored before the returned pointer. |
| `bool kfree(void *pointer)` | Free a pointer returned by `kmalloc`; `NULL` is accepted. Returns false if the header/guard or underlying PMM free validation fails. |
| `void memory_print_heap(void)` | Print active allocation and page counters. |
| `void heap_get_stats(uint64_t *allocations, uint64_t *pages)` | Return active allocation/page counters through optional output pointers. |

This is not a slab allocator. A small request still consumes at least one 4096-byte page plus its header. There is no `realloc`, alignment parameter, or per-process heap.

### Virtual memory (VMM)

| Prototype | Behavior |
|---|---|
| `bool vm_map_page(uint64_t virtual_address, uint64_t physical_address, uint64_t flags)` | Map one aligned 4 KiB physical page at an aligned virtual address in the current CR3. Supports writable/user PTE flags. Fails if a mapping already exists or a walk encounters an unsupported huge-page entry. |
| `bool vm_unmap_page(uint64_t virtual_address, uint64_t *physical_address_out)` | Remove a present 4 KiB mapping and optionally return its physical frame. Does not free the physical frame. |
| `bool vm_translate(uint64_t virtual_address, uint64_t *physical_address_out)` | Translate a mapped virtual address, preserving the page offset. |
| `void vm_print_summary(void)` | Print current CR3, 4096-byte page size, and shared-address-space warning. |
| `bool vm_self_test(void)` | Allocate/map/translate/unmap/free a page at a test virtual address. |

The VMM edits one shared kernel address space. It does not build per-process page tables, enable ring-3 transitions, split huge pages, or perform remote CPU TLB shootdowns. Callers remain responsible for physical-frame ownership and mapping lifetime.

## `include/xa_exec.h` — XAE v1/v2 runtime

- `XA_XAE_V1_MAX_IMAGE` is 4096 bytes. XAE v1 uses the packed 32-byte `xa_xae_header_t` and remains supported for older bytecode images.
- `XA_XAE_MAX_IMAGE` is 16384 bytes. XAE v2 uses the packed 36-byte `xa_xae_v2_header_t`, `XAE2` magic, version 2, x86-64 target identifier, bytecode/private-memory flags, code/data sizes, entry offset, FNV-1a checksum, and declared private-memory size.
- XAE v2 private memory is allocated and zeroed for each run; the data segment is copied to offset zero. The declared memory size must be 1..8192 bytes and at least the data-segment size.

| Prototype | Behavior |
|---|---|
| `void xa_exec_init(void)` | Reset the fixed execution-history ring and register the small embedded `HELLO.XAE` compatibility example in XARFS. It does not install XA-PAC at boot. |
| `bool xa_exec_run(const char *path)` | Read the image from the currently mounted XAPFS volume first, then fall back to XARFS; validate and synchronously run XAE v1 or v2. Returns true on normal HALT/EXIT, false on read, validation or VM fault. |
| `bool xa_exec_install_pacman(void)` | Install the build-validated PACMAN XAE payload to the current writable XAPFS volume through the bounded storage service. Caller must preview/confirm before calling. |
| `void xa_exec_print_processes(void)` | Print the bounded recent execution history (up to eight entries). |
| `void xa_exec_print_info(const char *path)` | Read and validate an XAE v1/v2 image and display its header fields. |

Execution records are not scheduled tasks. XAE runs synchronously in the kernel interpreter. No ring-3 transition, syscall entry, process scheduler, per-process address space, or native x86-64 execution exists.

## `include/xa_vm.h` — XAE v2 guest runtime contract

- `xa_vm_host_t` is the callback table supplied by the kernel. Guest bytecode can use only the explicitly provided non-blocking keyboard poll, monotonic time, bounded yield, terminal clear/locate/character/color, and print callbacks.
- `xa_vm_execute_v2(...)` runs a code segment against caller-allocated private guest memory. The interpreter checks code bounds, entry offset, register indices, operand lengths, branch targets, private-memory access, fixed call stack, host-service availability and per-slice instruction budget.
- `XA_VM_V2_MAX_MEMORY` is 8192 bytes, `XA_VM_V2_MAX_STEPS_PER_SLICE` is 100,000, and `XA_VM_V2_MAX_YIELD_MS` is 1000 ms.
- `KEYPOLL` is non-blocking. `YIELD` waits through the timer callback and resets the current VM instruction slice. It is not a scheduler or process-preemption mechanism.
- No callback exposes kernel pointers, file handles, network sockets, raw port I/O, MMIO, DMA or native-code execution.

## ABI status

There is no general user-space ABI in dev11. XAE v2 is sandboxed bytecode, but it is still executed synchronously in kernel context. Its explicit host-service whitelist is not a substitute for ring-3 isolation or memory protection between kernel and application. A future user-mode execution design must add separate address spaces, privilege transitions and a reviewed syscall ABI.

## `include/xa_pci.h` — PCI discovery

| API | Behavior |
|---|---|
| `bool xa_pci_scan_with_reader(...)` | Enumerate PCI functions using an injected configuration reader. Used by host tests; does not perform hardware I/O itself. |
| `bool xa_pci_scan(...)` | Enumerate through legacy CF8/CFC configuration mechanism #1. Reads configuration dwords only and follows valid bridge secondary-bus links. |
| `void xa_pci_show(void)` | Display the bounded device list using the keyboard-paged `PCI` command. |

`xa_pci_scan_stats_t` reports total discovered functions, buses scanned,
retained functions, and whether results were truncated. At most 128 functions
are retained. `PCI` discovery does not probe BAR sizes, alter device command
registers, enable bus mastering, map MMIO, allocate DMA buffers, or initialize
drivers. It scans only the conventional 256-byte configuration header. This
API is currently used in a single-core, interrupts-disabled environment; add
serialization before concurrent/interrupt-driven/SMP access.


## Terminal scrollback

The terminal keeps a bounded 256-line history (up to 160 characters per line, about 40 KiB of static storage). At the normal Shell input prompt, `PgUp` and `PgDn` move by one screen page through prior output. Any other key exits history view and is passed through to the active Shell line editor, so typing can resume immediately. `CLS` clears the history. Full-screen XAE v2 applications are excluded from history capture; report-specific pagers (`HW`, `PCI`, `FDISK`, disk/PFS views) retain their own page-navigation behavior.
