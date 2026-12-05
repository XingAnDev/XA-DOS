# XAS — XA-VM Assembly Language

XAS is the human-readable source syntax accepted by `tools/xaecc.py`. The assembler is a Python 3 host tool. It produces an XAE v1 file containing XA-VM bytecode; it does not produce x86-64 machine instructions.

## Source file rules

- The conventional source extension is `.XAS` (the assembler does not require a particular extension).
- Mnemonics and labels are case-insensitive.
- Blank lines are ignored.
- A full line whose first non-whitespace character is `;` or `#` is a comment.
- Inline/trailing comments are not supported in the current parser.
- Labels use `LABEL:` syntax. A label may appear alone or before an instruction on the same line.
- Label names match `[A-Za-z_][A-Za-z0-9_]*` and are case-insensitive.
- Operands are comma-separated; commas inside quoted strings are not treated as separators.
- String literals use Python literal string syntax and must encode as ASCII.
- Integer literals use Python-style base prefixes: decimal, `0x` hexadecimal, `0o` octal, or `0b` binary.
- A program must end with `HALT` or `EXIT` as its final instruction statement.

No directives, macros, includes, procedures, stack declarations, data declarations, or conditional assembly are implemented.

## Registers

The XA-VM has eight unsigned 64-bit general-purpose registers:

```text
R0 R1 R2 R3 R4 R5 R6 R7
```

All register values are 64-bit unsigned values. `ADD` and `SUB` wrap modulo 2^64. Registers start at zero each time a program is executed.

## Instruction reference

### Program termination

```asm
HALT        ; Exit with status 0.
EXIT 7      ; Exit with status 7 (0..255).
```

`HALT` has no operands. `EXIT` requires one immediate integer in the inclusive range 0–255.

### Text and integer output

```asm
PRINT "TEXT"
PRINTLN "TEXT AND NEWLINE"
PRINTI R0
NEWLINE
```

- `PRINT` writes a string stored in the XAE data segment.
- `PRINTLN` writes the string and then emits a newline.
- `PRINTI` prints the selected register as an unsigned decimal integer.
- `NEWLINE` emits a newline.
- String literals must be ASCII. A non-ASCII literal is rejected by the current assembler's ASCII encoding step.
- Escapes accepted by Python string-literal parsing (for example `\n`, `\t`, `\\`, and `\"`) are decoded before bytes are stored.

### Immediate arithmetic

```asm
MOV R0, 42
ADD R0, 8
SUB R0, 2
```

`MOV`, `ADD`, and `SUB` each take a register and one unsigned 64-bit immediate (`0` through `18446744073709551615`). Negative immediates are not accepted. Arithmetic wraps as unsigned 64-bit arithmetic.

### Branches and labels

```asm
MOV R0, 5
LOOP:
    PRINTI R0
    NEWLINE
    SUB R0, 1
    JNZ R0, LOOP
HALT
```

- `JMP LABEL` always branches.
- `JNZ REGISTER, LABEL` branches when the register is non-zero.
- Branch offsets are signed 16-bit relative offsets measured from the byte immediately after the branch instruction.
- A branch must resolve to a defined label and fit the signed 16-bit range.
- The VM validates that the target byte offset is inside the code segment. The current format does not maintain a separate instruction-boundary map.

## Complete examples

### HELLO.XAS

```asm
; Simple console output and arithmetic.
PRINTLN "HELLO FROM XA-DOS"
MOV R0, 40
ADD R0, 2
PRINT "ANSWER: "
PRINTI R0
NEWLINE
HALT
```

Expected output:

```text
HELLO FROM XA-DOS
ANSWER: 42
```

### COUNT.XAS

```asm
; Count down from 5 to 1.
MOV R0, 5
LOOP:
PRINTI R0
NEWLINE
SUB R0, 1
JNZ R0, LOOP
PRINTLN "COUNT COMPLETE"
HALT
```

### Compile

Run from the repository root:

```powershell
python .\tools\xaecc.py .\programs\HELLO.XAS .\build\HELLO.XAE
python .\tools\xaecc.py .\programs\COUNT.XAS .\build\COUNT.XAE
```

The assembler validates operands and labels, performs a first pass to calculate instruction offsets, emits bytecode/data in a second pass, writes the XAE v1 header, and calculates the FNV-1a checksum across `code || data`.

The complete image (32-byte header + code + data) must not exceed 4096 bytes. Individual PRINT string data offsets and lengths are encoded as u16 values.

## Current limitations

XAS v1 is intentionally small. It currently has no:

- `CALL` / `RET`, stack, local variables, or function ABI;
- memory load/store instructions or pointers;
- comparisons other than `JNZ` against zero;
- multiplication, division, bitwise, floating-point, or SIMD instructions;
- keyboard input, filesystem access, system calls, interrupts, or process creation;
- dynamic linking, libraries, relocation records, or modules;
- native x86-64 instruction emission.

The assembler is not NASM-compatible. NASM source cannot be passed to `xaecc.py`; NASM emits CPU machine code, while XAE v1 contains XA-VM opcodes.
