# XAE v1 — XingAn Executable

XAE v1 is the first XA-DOS executable container. Its execution target is **XA-VM bytecode hosted by an x86-64 kernel**. It is not a renamed ELF file, not raw x86-64 machine code, and not a NASM object. The host-side assembler is `tools/xaecc.py` and the runtime is `kernel/exec/xae.c`.

## File layout

All integer fields are little-endian. The packed header is exactly 32 bytes. The complete image is limited to 4096 bytes by the current XARFS file limit.

| Offset | Type | Field | Meaning |
|---:|---|---|---|
| 0 | 4 bytes | `magic` | ASCII `XAE1` |
| 4 | u16 | `version` | `1` |
| 6 | u16 | `target` | `0x8664` (x86-64 host ABI) |
| 8 | u32 | `header_size` | `32` |
| 12 | u32 | `flags` | `1` = XA-VM bytecode |
| 16 | u32 | `code_size` | Bytecode bytes |
| 20 | u32 | `data_size` | Data bytes |
| 24 | u32 | `entry_offset` | Entry byte offset within code |
| 28 | u32 | `checksum` | FNV-1a of `code || data` |
| 32 | bytes | `code` | XA-VM instructions |
| `32 + code_size` | bytes | `data` | String/data segment |

FNV-1a uses 32-bit arithmetic with offset basis `2166136261` and prime `16777619`. The checksum covers the code and data bytes, not the header.

The loader rejects incorrect magic, version, target, header size, flags, zero-length code, invalid entry offsets, inconsistent total lengths, images larger than `XA_XAE_MAX_IMAGE`, and checksum mismatches.

## Registers

Eight zero-initialized unsigned 64-bit registers are available: `R0`–`R7`. Arithmetic wraps modulo 2^64.

## Opcode reference

| Opcode | Encoding | Operation |
|---:|---|---|
| `00` | `00` | `HALT`, normal exit code 0 |
| `01` | `01 u16 offset u16 length` | `PRINT` a slice of the data segment |
| `02` | `02 u8 register` | `PRINTI` unsigned register value |
| `03` | `03` | `NEWLINE` |
| `10` | `10 u8 register u64 immediate` | `MOV` immediate into register |
| `11` | `11 u8 register u64 immediate` | `ADD` immediate to register |
| `12` | `12 u8 register u64 immediate` | `SUB` immediate from register |
| `20` | `20 i16 relative` | `JMP` relative to the next instruction |
| `21` | `21 u8 register i16 relative` | `JNZ` if register is non-zero |
| `FF` | `FF u8 code` | `EXIT` with an 8-bit exit code |

All multibyte operands are little-endian. The branch relative value is measured from the byte immediately after the branch instruction. The VM requires the resulting target to be within the code segment. It does not currently keep a separate instruction-boundary table.

## XAS source syntax

The Python assembler accepts:

```asm
PRINTLN "HELLO FROM XA-DOS"
MOV R0, 40
ADD R0, 2
PRINT "ANSWER: "
PRINTI R0
NEWLINE
HALT
```

Supported mnemonics are `HALT`, `EXIT`, `PRINT`, `PRINTLN`, `PRINTI`, `NEWLINE`, `MOV`, `ADD`, `SUB`, `JMP`, and `JNZ`. Labels use `LABEL:` syntax. Full-line comments start with `;` or `#`; inline comments are not supported. String literals must be ASCII. The last instruction must be `HALT` or `EXIT`.

See [`XAS.md`](XAS.md) for the complete grammar and examples.

## Assemble

From the repository root:

```powershell
python .\tools\xaecc.py .\programs\HELLO.XAS .\build\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\build\COUNT.XAE
```

The assembler uses two passes: the first records labels and instruction offsets; the second emits bytecode and data. It writes the XAE header and FNV-1a checksum. The complete output must fit within 4096 bytes. If the output include already exists, pass `--force` to replace it.

## Convert a compiled image into a C include

When an application is embedded in the kernel, use the repository utility:

```powershell
python .\tools\xae2inc.py .\build\SW.XAE .\kernel\exec\sw.inc
```

The converter validates the complete XAE header and checksum, then writes comma-separated byte literals that can be included in a `uint8_t` array. It does not edit `xae.c` or register the program automatically.

Add to `kernel/exec/xae.c`:

```c
static const uint8_t sw_image[] = {
#include "sw.inc"
};
```

And inside `xa_exec_init()`:

```c
(void)xa_fs_write_bytes("SW.XAE", sw_image, sizeof(sw_image));
```

Keep the original `demo_image` and `HELLO.XAE` registration. Run `build.ps1` again and boot the newly generated ISO. The program will be copied into XARFS on every boot.

## Runtime model

`RUN` reads the complete image from XARFS into a kernel-heap allocation, validates it, then executes the code synchronously in the XA-VM interpreter. The runtime has a 100,000-instruction budget. Unknown opcodes, truncated operands, out-of-range data accesses, invalid registers, and invalid branch targets fault the run. `PRINT` accepts newline, carriage return, tab, and printable ASCII; other control bytes are displayed as `?`. `PS` displays up to eight recent execution records; it is not a scheduler.

## What XAE v1 does not provide

- Raw x86-64 instruction execution or NASM compatibility.
- A stack, `CALL`/`RET`, memory load/store, pointers, or heap access for VM programs.
- Keyboard input, filesystem syscalls, timers, process creation, or general system calls.
- Ring-3 user mode, per-process address spaces, or isolation from the kernel.
- Dynamic linking, imports, relocations, shared libraries, or executable permissions.

The current runtime is deliberately a small interpreted bytecode environment. A future native format and user-mode ABI would be a separate format/runtime design, not an automatic extension of the current XAE v1 header.
