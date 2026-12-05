# XAE v1 — XingAn Executable

XAE v1 is the first XA-DOS executable container. Its current execution target is
**XA-VM bytecode hosted by an x86-64 kernel**. It is not a renamed ELF file and
is not raw x86-64 machine code. This design gives the first executable format a
bounded instruction set and avoids executing untrusted bytes in ring 0.

## File layout

All integer fields are little-endian. The current maximum complete image size is
4096 bytes so a v1 program fits in one XARFS file.

| Offset | Type | Field | Meaning |
|---:|---|---|---|
| 0 | 4 bytes | magic | ASCII `XAE1` |
| 4 | u16 | version | `1` |
| 6 | u16 | target | `0x8664` (x86-64 host ABI) |
| 8 | u32 | header_size | `32` |
| 12 | u32 | flags | `1` = XA-VM bytecode |
| 16 | u32 | code_size | Number of bytecode bytes |
| 20 | u32 | data_size | Number of read-only data bytes |
| 24 | u32 | entry_offset | Entry byte offset within code |
| 28 | u32 | checksum | FNV-1a of `code || data` |
| 32 | bytes | code | XA-VM instructions |
| 32 + code_size | bytes | data | String/data segment |

The loader rejects wrong magic/version/target/flags, inconsistent sizes,
invalid entry offsets, oversized files, and checksum failures.

## Instruction set

| Opcode | Encoding | Operation |
|---:|---|---|
| `00` | `00` | HALT, exit code 0 |
| `01` | `01 u16 offset u16 length` | PRINT data segment slice |
| `02` | `02 u8 register` | PRINTI unsigned register |
| `03` | `03` | NEWLINE |
| `10` | `10 u8 register u64 immediate` | MOV |
| `11` | `11 u8 register u64 immediate` | ADD |
| `12` | `12 u8 register u64 immediate` | SUB |
| `20` | `20 i16 relative` | JMP relative to the next instruction |
| `21` | `21 u8 register i16 relative` | JNZ if register is non-zero |
| `FF` | `FF u8 code` | EXIT with an 8-bit code |

There are eight 64-bit registers (`R0`–`R7`). The runtime enforces instruction
bounds and a 100,000-instruction execution budget. Unknown opcodes and invalid
operands fault the program.

## Assembler

The host-side Python 3 assembler is `tools/xaecc.py`:

```powershell
python .\tools\xaecc.py .\programs\HELLO.XAS .\HELLO.XAE
```

Supported source statements include `PRINT`, `PRINTLN`, `PRINTI`, `MOV`, `ADD`,
`SUB`, `JMP`, `JNZ`, `NEWLINE`, `HALT`, and `EXIT`. Labels use `name:` syntax.

`HELLO.XAE` is embedded into the boot-time RAM filesystem as a demonstration
program. Other generated `.XAE` files cannot yet be imported from the host into
XARFS because persistent disk and an import/boot-module interface have not been
implemented.

## Execution model and limitations

`RUN` executes XAE bytecode synchronously in the XA-VM interpreter. The current
`PS` command displays a bounded history of completed/faulted VM runs; it is not
a process scheduler. There is no ring-3 transition, separate process address
space, preemptive multitasking, file/network syscall ABI, dynamic linker, or raw
native x86-64 instruction loader yet. The interpreter is bounded and does not
execute guest machine code.
