# XAE executable formats — v1 compatibility and v2 sandbox

XAE is a container for XA-VM bytecode hosted by the x86-64 XA-DOS kernel. It is not ELF, raw x86-64 machine code, or a NASM object. The runtime retains the XAE v1 interpreter and adds XAE v2.

## XAE v1

XAE v1 uses a 32-byte little-endian header:

| Offset | Type | Field | Value / meaning |
|---:|---|---|---|
| 0 | 4 bytes | magic | `XAE1` |
| 4 | u16 | version | 1 |
| 6 | u16 | target | `0x8664` |
| 8 | u32 | header_size | 32 |
| 12 | u32 | flags | 1 (XA-VM bytecode) |
| 16 | u32 | code_size | code bytes |
| 20 | u32 | data_size | data bytes |
| 24 | u32 | entry_offset | entry byte offset in code |
| 28 | u32 | checksum | FNV-1a of code followed by data |

The complete v1 image is limited to 4096 bytes. Existing v1 images continue to load and execute with the original small instruction set and 100,000-instruction total budget.

## XAE v2

XAE v2 uses a 36-byte little-endian header:

| Offset | Type | Field | Value / meaning |
|---:|---|---|---|
| 0 | 4 bytes | magic | `XAE2` |
| 4 | u16 | version | 2 |
| 6 | u16 | target | `0x8664` |
| 8 | u32 | header_size | 36 |
| 12 | u32 | flags | 3 (XA-VM v2 bytecode + bounded private memory) |
| 16 | u32 | code_size | code bytes |
| 20 | u32 | data_size | initial data bytes |
| 24 | u32 | entry_offset | entry byte offset in code |
| 28 | u32 | checksum | FNV-1a of code followed by data |
| 32 | u32 | memory_size | private VM memory bytes, 1..8192 |

The image limit is 16 KiB. The data segment must fit inside the declared memory. The VM allocates a zeroed private memory area, copies the data segment to offset zero, and bounds-checks each memory operation. The guest never receives a kernel pointer.

## XAE v2 opcode families

| Opcode | Operation | Safety / notes |
|---:|---|---|
| `00` | HALT | Normal exit code 0 |
| `01` | PRINT u16 offset, u16 length | Bounded within private memory |
| `02` | PRINTI register | Unsigned decimal |
| `03` | NEWLINE | Host terminal service |
| `04` | CLS | Host terminal service |
| `05` | LOCATE x-reg, y-reg | Host terminal service; coordinates clamped |
| `06` | PUTCHAR register | Printable ASCII only |
| `07` | KEYPOLL register | Non-blocking input; zero means no key |
| `08` | TIME register | Monotonic milliseconds |
| `09` | YIELD u16 milliseconds | 0..1000 ms; resets instruction-slice budget |
| `10` | MOV register, u64 | Immediate move |
| `11` | ADD register, u64 | Unsigned wrapping addition |
| `12` | SUB register, u64 | Unsigned wrapping subtraction |
| `13` | CMP reg, reg | Updates unsigned comparison state |
| `14` | CMPI reg, u64 | Updates unsigned comparison state |
| `15` | MULI reg, u64 | Unsigned wrapping multiply |
| `16` | ADDR reg, reg | Register addition |
| `17` | SUBR reg, reg | Register subtraction |
| `18` | MOVR reg, reg | Register copy |
| `20` | JMP i16 | Relative jump |
| `21` | JNZ reg, i16 | Jump if register nonzero |
| `22` | JE i16 | Jump if comparison equal |
| `23` | JNE i16 | Jump if comparison not equal |
| `24` | CALL i16 | Relative call; 64-entry private return stack |
| `25` | RET | Return; underflow faults |
| `26` | JLT i16 | Jump if latest unsigned comparison is less |
| `27` | JGT i16 | Jump if latest unsigned comparison is greater |
| `30` | LOAD8 dst-reg, address-reg | Bounds-checked private-memory read |
| `31` | STORE8 address-reg, src-reg | Bounds-checked private-memory write |
| `32` | LOAD8I dst-reg, u16 address | Bounds-checked private-memory read |
| `33` | STORE8I u16 address, src-reg | Bounds-checked private-memory write |
| `40` | COLOR foreground, background | Palette indices are masked to 0..15 |
| `FF` | EXIT u8 | Exit code |

All multibyte values are little-endian. Branch offsets are signed 16-bit relative to the byte immediately after the branch. The current VM verifies target range but does not maintain a full instruction-boundary bitmap; malformed targets can cause a VM fault, but the bounded interpreter does not execute native guest instructions.

## Execution model and limits

- Eight zero-initialized 64-bit registers.
- Private data memory: maximum 8192 bytes.
- XAE v2 image: maximum 16384 bytes.
- Fixed call stack: 64 return addresses.
- Maximum 100,000 VM instructions per execution slice. A valid `YIELD` waits through the kernel timer and resets the slice counter.
- `KEYPOLL` is non-blocking. Keyboard values are ASCII, Escape 27, arrows `0x100..0x103`, PgUp/PgDn `0x104..0x105`.
- `YIELD` is a cooperative delay, not a scheduler: XA-DOS does not currently run another process concurrently.
- Unknown opcodes, truncated operands, invalid registers/branches, memory bounds, call-stack errors, unavailable host services, and exhausted instruction slices fault the run.
- No general filesystem syscall, socket syscall, raw port I/O, DMA, kernel pointer, dynamic linker, ring-3 isolation, or native x86 execution is exposed to XAS.

## Persistent application loading

`RUN` first attempts to read the requested executable from the currently mounted XAPFS volume, then falls back to XARFS for small legacy/bootstrap programs. `PFS INSTALL PACMAN` copies the validated built-in installer payload into the mounted writable XAPFS volume. After installation, the game is loaded from the persistent XAPFS file on subsequent runs; it is not copied into the volatile RAM filesystem at every boot.

The built-in PACMAN image remains an installation payload in the kernel so the user can install the game without a host-to-guest file-transfer mechanism. The running program is read from XAPFS when installed and mounted.

See [`XAS.md`](XAS.md) for source syntax and [`XA-PAC.md`](XA-PAC.md) for the game.

## dev13 application catalog and lifecycle

The Shell exposes a small application catalog interface:

- `APP LIST` enumerates `.XAE` files in the volatile `OS:\` XARFS and the currently mounted XAPFS volume.
- `APP INFO FILE.XAE` validates the header and checksum and reports v1/v2 image metadata.
- `APP RUN FILE.XAE` uses the application loader; the loader searches persistent XAPFS first and then the bootstrap XARFS.
- `APP PS` shows the bounded recent execution history (eight records), including running/exited/faulted state where recorded.

The Shell only invokes the application subsystem through the `xa_exec_*` interface. The bytecode VM is a separate module and only receives its explicit host-service table. This gives applications a stable file format, loader and restricted VM interface rather than direct access to Shell internals.

This is not yet a complete user-mode process architecture. Execution remains synchronous inside the kernel address space; there is no ring-3 transition, per-process address-space isolation, preemptive scheduler, concurrent tasks, native x86-64 image loader, or general filesystem/network system-call ABI. The process history is observability, not proof of multitasking or fault isolation from kernel defects.
