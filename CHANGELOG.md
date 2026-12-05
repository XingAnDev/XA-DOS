# Changelog

## XA-DOS 0.0.6 — Integrated kernel/runtime milestone

- Added a Limine HHDM request and a 4 KiB physical page allocator backed by a
  64 GiB physical-address bitmap. Only Limine usable ranges are allocated.
- Added a page-backed `kmalloc` / `kfree` bootstrap heap with basic integrity
  checking and allocation counters.
- Added current-address-space virtual memory operations for 4 KiB pages:
  map, translate, unmap, user/writable flags, and local TLB invalidation.
- Added boot-time PMM, heap, and page-table self-tests.
- Increased XARFS maximum file payload to 4096 bytes and added binary read/write
  APIs plus path completion support.
- Changed the input cursor to a traditional DOS-style blinking block.
- Added PS/2 Up/Down arrow handling and a 16-entry command history.
- Added Tab completion for command names and XARFS paths, including ambiguous
  match display; Backspace on an empty line still emits a short PC-speaker bell.
- Added XAE v1, a bounded x86-64-hosted XA-VM bytecode format with checksum
  validation, eight 64-bit registers, arithmetic, branches, output, and exit.
- Added `RUN`, `XAEINFO`, and `PS`, plus the `tools/xaecc.py` assembler and sample
  `.XAS` programs. Added `tools/xae2inc.py` to validate an XAE v1 image and convert it into a C include for kernel embedding.
- Corrected Limine asset staging to locate each required file recursively in
  the binary release cache rather than assuming all files share one directory.
- The optical ISO recipe omits `limine bios-install`; it is not an MBR/GPT disk
  image. BIOS/UEFI optical entries are included, but VMware UEFI is the current
  primary test path.

## Limitations carried forward

- The VMM still edits one shared kernel address space; there is no ring-3
  privilege transition, per-process address space, or preemptive scheduler.
- XAE v1 runs bounded VM bytecode; it does not execute raw x86-64 machine code.
- XARFS remains volatile RAM storage. No disk driver, persistent filesystem,
  USB HID driver, or ACPI power-off is included.

## XA-DOS 0.0.2 — RAM filesystem and interactive terminal

- Added XARFS 0.1, a volatile RAM filesystem with directories and file contents.
- Added file and directory commands, blinking underline cursor, and empty-line
  Backspace speaker feedback.
- Corrected the optical ISO build path to omit the inapplicable `bios-install`
  post-processing step.
