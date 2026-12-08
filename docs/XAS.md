# XAS v2 — XA-VM Assembly Language

XAS is the human-readable source syntax accepted by `tools/xaecc.py`. The host-side Python 3 assembler emits XAE v2 bytecode for the XA-VM; it does not emit x86-64 machine instructions. The kernel continues to load XAE v1 images for backward compatibility.

## Source rules

- Conventional source extension: `.XAS`.
- Mnemonics and labels are case-insensitive.
- Blank lines and full-line `;` / `#` comments are ignored. Inline comments are not supported.
- Labels use `LABEL:` and match `[A-Za-z_][A-Za-z0-9_]*`.
- Operands are comma-separated; commas in quoted strings are preserved.
- String literals use Python literal syntax and must encode as ASCII.
- Integer literals accept decimal, `0x`, `0o`, and `0b` notation.
- `MEMORY N` declares a private byte-addressable VM memory area, 1..8192 bytes. Default: 1024 bytes.
- `DB` appends initial bytes to the data segment. Operands may be quoted ASCII strings or integer bytes (`0..255`).
- `PRINT` / `PRINTLN` strings are also stored in the data segment.
- The last executable instruction must be `HALT` or `EXIT`.

There are eight unsigned 64-bit registers: `R0`..`R7`. Registers are zeroed on every run. Arithmetic wraps modulo 2^64. The private VM memory is zeroed, then the data segment is copied to its beginning. VM memory is never a kernel pointer and is bounds-checked on every load/store.

## Instruction reference

### Output and screen

```asm
PRINT "TEXT"
PRINTLN "TEXT AND NEWLINE"
PRINTI R0
NEWLINE
CLS
LOCATE R0, R1       ; column register, row register
PUTCHAR R2          ; printable ASCII in R2
COLOR 14, 0         ; foreground/background palette indices 0..15
```

`LOCATE` is clamped by the host terminal. `PUTCHAR` prints printable ASCII or `?`. `COLOR` uses the terminal's bounded 16-color palette.

### Keyboard and time services

```asm
KEYPOLL R0          ; non-blocking: 0 means no key
TIME R1             ; monotonic milliseconds
YIELD 40            ; wait/yield for 0..1000 ms, reset the instruction slice budget
```

`KEYPOLL` returns ASCII for ordinary keys, `27` for Escape, `0x100..0x103` for Up/Down/Left/Right, and `0x104..0x105` for PgUp/PgDn. It is non-blocking. `YIELD` does not create a scheduler or run another process; it waits through the kernel timer and starts a new 100,000-instruction execution slice. A tight loop without `YIELD` faults when its slice budget is exhausted.

### Integer operations and comparison

```asm
MOV R0, 42         ; register <- immediate
MOVR R1, R0        ; register <- register
ADD R0, 3
SUB R0, 1
MULI R0, 17        ; multiply register by immediate
ADDR R0, R1        ; add another register
SUBR R0, R1        ; subtract another register
CMP R0, R1         ; unsigned compare; updates comparison state
CMPI R0, 100       ; compare register with unsigned immediate
```

`CMP` and `CMPI` update a single VM comparison state. Conditional branches use the latest comparison.

### Branches and bounded call stack

```asm
JMP LOOP
JNZ R0, LOOP
JE EQUAL
JNE NOT_EQUAL
JLT LESS_THAN
JGT GREATER_THAN
CALL DRAW_FRAME
RET
```

All branches are signed 16-bit relative offsets from the byte after the branch. The VM rejects targets outside the code segment. `CALL` / `RET` use a separate fixed 64-entry return stack; overflow and underflow fault the program. The VM is synchronous; this is a subroutine stack, not process scheduling.

### Private memory

```asm
DB "HELLO", 0
MEMORY 512

MOV R0, 65
STORE8I 10, R0     ; memory[10] = low byte of R0
LOAD8I R1, 10      ; R1 = memory[10]
MOV R2, 10
STORE8 R2, R0      ; memory[R2] = low byte of R0
LOAD8 R3, R2       ; R3 = memory[R2]
```

`LOAD8` / `STORE8` use a register address. `LOAD8I` / `STORE8I` use a 16-bit immediate address. All addresses are checked against the declared private memory size. The VM has no raw pointers, kernel-address mapping, arbitrary syscalls, or DMA access.

### Termination

```asm
HALT
EXIT 7             ; 8-bit exit code
```

Unknown opcodes, truncated operands, invalid registers, invalid branches, memory violations, call-stack faults, missing host services, and instruction-slice exhaustion fault the program.

## Complete examples

`programs/HELLO.XAS` and `programs/COUNT.XAS` remain small v1-style examples accepted by the updated assembler (they are emitted as XAE v2). `programs/PACMAN.XAS` is the first larger interactive program: it declares a maze with `DB`, uses private memory for map/game state, polls the keyboard, draws through terminal services, implements player movement, dot collection, ghost chase/patrol, collision/lives and score, and uses `YIELD` in its game loop.

## Compile

```powershell
New-Item -ItemType Directory -Force .\build | Out-Null
python .\tools\xaecc.py .\programs\PACMAN.XAS .\build\PACMAN.XAE
python .\tools\xae2inc.py .\build\PACMAN.XAE .\build\pacman.inc --force
```

The compiler reports `XAE v2`. The build script performs these two steps automatically and includes the validated installer payload in the kernel image. The game is not placed in XARFS at every boot; `PFS INSTALL PACMAN` installs it once to a mounted writable XAPFS volume. After installation, `RUN PACMAN.XAE` and `PACMAN` prefer the mounted persistent XAPFS copy.

See [`XAE.md`](XAE.md) for the v1/v2 executable layouts and runtime guarantees, and [`XA-PAC.md`](XA-PAC.md) for game installation and controls.
