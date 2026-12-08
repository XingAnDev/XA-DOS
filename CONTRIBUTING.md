# Contributing to XA-DOS

Thank you for your interest in contributing. XA-DOS is an experimental x86-64 operating-system project and is still changing quickly.

## Before opening an issue

- Check the README and the subsystem documents in `docs/`.
- Include the XA-DOS version, host OS, LLVM version, Limine version if known, VMware firmware mode, and the exact build or boot error.
- Clearly distinguish a result reproduced in VMware from a host-side unit/sanitizer test.
- Do not include passwords, access tokens, private keys, or unrelated personal data in logs.

## Pull requests

- Keep each change focused and explain the motivation.
- Update the relevant documentation and `CHANGELOG.md` when behavior or commands change.
- Preserve freestanding x86-64 constraints. Avoid hosted C library dependencies in kernel code.
- Check integer bounds, memory ownership, page alignment, and failure paths.
- Do not claim SMP, user-mode, persistent storage, native XAE, or hardware support unless that functionality is actually implemented and tested.
- Do not commit generated build output, ISO/ELF/object files, Python bytecode, XAE binaries, or the downloaded Limine cache.

## Testing

At minimum, report which of these you ran:

1. Python assembler checks for changed `.XAS` programs.
2. Clang cross-compilation and LLD link on Windows.
3. ISO generation with `build.ps1`.
4. VMware UEFI optical boot and the affected runtime test.
5. Host-side sanitizer tests, if relevant.

The current project has no promise of stable APIs or backward compatibility. Discuss large architectural changes in an issue before investing in a large pull request.
