# XA-DOS 0.0.6 — Kernel C Interfaces

This document describes the C declarations exposed by the headers in `include/`. These are **kernel-internal interfaces**, not a stable user-space ABI. XAE v1 programs cannot call these functions. No syscall entry point or ring-3 ABI exists in 0.0.6.

## `include/xa.h` — Core, architecture, console, keyboard, timer, and speaker

### Architecture and serial

| Prototype | Behavior |
|---|---|
| `void arch_outb(uint16_t port, uint8_t value)` | Write one byte to an x86 I/O port. Privileged kernel operation. |
| `uint8_t arch_inb(uint16_t port)` | Read one byte from an x86 I/O port. Privileged kernel operation. |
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

### Keyboard

| Prototype | Behavior |
|---|---|
| `void keyboard_init(void)` | Enable and initialize the first PS/2 port for polling. |
| `int keyboard_getchar(void)` | Poll for one decoded key. Returns ASCII values for supported keys and `XA_KEY_UP`, `XA_KEY_DOWN`, `XA_KEY_LEFT`, or `XA_KEY_RIGHT` for extended arrows. May wait indefinitely for input. |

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

## `include/xa_memory.h` — PMM, heap, and VMM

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

## `include/xa_exec.h` — XAE runtime

Important constants:

- `XA_XAE_VERSION`: 1.
- `XA_XAE_TARGET_X86_64`: `0x8664`.
- `XA_XAE_FLAG_VM_BYTECODE`: 1.
- `XA_XAE_MAX_IMAGE`: 4096 bytes.

`xa_xae_header_t` is packed and is exactly 32 bytes. It describes the `XAE1` container and its code/data segment lengths, entry offset, and checksum. `xa_process_state_t` contains `EMPTY`, `RUNNING`, `EXITED`, and `FAULTED`.

| Prototype | Behavior |
|---|---|
| `void xa_exec_init(void)` | Reset the fixed execution-history ring and register the embedded `HELLO.XAE` file in XARFS. |
| `bool xa_exec_run(const char *path)` | Read, validate, and synchronously interpret an XAE v1 image. Returns true on normal HALT/EXIT, false on read/validation/VM fault. |
| `void xa_exec_print_processes(void)` | Print the bounded recent execution history (up to eight entries). |
| `void xa_exec_print_info(const char *path)` | Validate an XAE image and display its header fields. |

The process records are execution records, not scheduled tasks. XAE runs synchronously in the kernel's interpreter and has no syscall ABI.

## ABI status

There is no user-space ABI in 0.0.6. The headers above are internal kernel declarations compiled into the kernel. XAE bytecode can currently access only the operations explicitly implemented by the XA-VM (console output, integer registers/arithmetic, branches, and exit). It cannot call the kernel APIs listed here.
