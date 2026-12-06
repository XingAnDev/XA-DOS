# Publishing XA-DOS 0.0.6 on GitHub

Suggested repository metadata:

- Repository name: `XA-DOS`
- Description: `An experimental independent x86-64 command-line operating system.`
- Visibility: Public
- License: MIT
- Suggested topics: `operating-system`, `osdev`, `x86-64`, `kernel`, `freestanding`, `limine`, `c`, `python`, `virtual-machine`
- Suggested first tag: `v0.0.6` (mark the GitHub Release as a **pre-release**)

## Before publishing

1. Extract this source archive.
2. Review `README.md`, `README.zh-CN.md`, `LICENSE`, and `THIRD_PARTY_NOTICES.md`.
3. Search the working tree for personal paths, credentials, private data, and files you do not intend to publish.
4. Decide separately whether personal sample programs such as `SW.XAS`, `sw.inc`, or custom `MYAPP` resources should be public. They are not part of the clean 0.0.6 source snapshot by default.
5. Do not upload `build/`, ISO/ELF/object outputs, or `tools/limine-cache/`.

## Create the public repository

On GitHub, create a new **Public** repository named `XA-DOS`. Do not ask GitHub to pre-create a README, `.gitignore`, or license; this source tree already contains them.

From PowerShell in the extracted `XA-DOS` directory, use Git if installed:

```powershell
git init -b main
git add .
git status --short
git commit -m "XA-DOS 0.0.6: initial open-source release"
git remote add origin https://github.com/<YOUR-ACCOUNT>/XA-DOS.git
git push -u origin main
```

Inspect `git status --short` before committing. Replace `<YOUR-ACCOUNT>` with your GitHub account or organization name.

## Create the pre-release

After the first push:

```powershell
git tag -a v0.0.6 -m "XA-DOS 0.0.6 experimental preview"
git push origin v0.0.6
```

Then open GitHub Releases, create a release from tag `v0.0.6`, mark it as a pre-release, and use the highlights and limitations from `CHANGELOG.md` and `docs/TESTING.md` as the notes.

Important: the 0.0.6 source has passed documented development-container cross-compilation/link and host-side subsystem tests, but the Windows PowerShell ISO build and VMware boot still need to be confirmed by the project maintainer on the target Windows host. Do not label it stable or production-ready.
