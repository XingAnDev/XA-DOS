# XA-DOS Roadmap

## 0.0.1 — First boot

- [x] Limine boot and x86-64 kernel entry.
- [x] Framebuffer terminal.
- [x] PS/2 polling keyboard.
- [x] Initial shell commands.
- [x] Boot memory-map inspection.

## 0.0.2 — RAM filesystem and interactive terminal

- [x] DOS-style blinking block cursor.
- [x] Input bell on Backspace at an empty command line.
- [x] XARFS RAM filesystem with directories and bounded file data.
- [x] Directory navigation and basic file commands.
- [x] Explicitly report that RAM filesystem data is volatile.

## 0.0.3 — Memory management foundation

- [x] Limine HHDM request and usable-memory range discovery.
- [x] 4 KiB physical page bitmap allocator.
- [x] Page-backed `kmalloc` / `kfree` bootstrap heap.
- [x] PMM and heap self-tests.

## 0.0.4 — Virtual memory foundation

- [x] Current-CR3 page-table walker.
- [x] 4 KiB map, translate, and unmap APIs.
- [x] Writable and user PTE flags.
- [x] Local TLB invalidation and mapping self-test.
- [ ] Separate address spaces and process isolation.

## 0.0.5 — XA-VM execution foundation

- [x] Bounded XA-VM execution context with registers, exit status, and step budget.
- [x] Basic XA-VM operations: `PRINT`, arithmetic, branches, `HALT`, and `EXIT` bytecode.
- [x] Recent execution history (`PS`).
- [ ] User-mode ABI: hardware ring-3 transition and system-call entry.
- [ ] Preemptive scheduler and concurrent processes.

## 0.0.6 — XAE v1

- [x] XAE v1 header and x86-64 host target identifier.
- [x] XA-VM bytecode payload and FNV-1a integrity check.
- [x] Bounded loader/interpreter and embedded `HELLO.XAE` test program.
- [x] Python assembler (`tools/xaecc.py`) and XAS samples.
- [x] Up/down command history and command/path Tab completion.
- [ ] Raw x86-64 native-code format and user-mode loader (future XAE format/runtime revision).

## Later storage and hardware work

- [ ] Block-device abstraction and first supported disk driver.
- [ ] Persistent on-disk filesystem and volume mounting (`OS:`, `B:`–`Z:`).
- [ ] USB HID keyboard support.
- [ ] ACPI power-off and firmware-independent reset.
- [ ] SMP-safe allocators, interrupt infrastructure, and TLB shootdowns.
