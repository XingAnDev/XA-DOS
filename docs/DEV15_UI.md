# XA-DOS 1.0.0-dev15 — Complete DOS Command Manager

DEV15 turns the DEV14 F10 System Manager from a small launcher into a command
catalog backed by the same command-line parser as the Shell. It remains a fixed
character-cell interface: no mouse, window manager, GUI toolkit, heap-backed UI
model or external runtime is required.

## Main layout

At 80x25, the manager presents:

1. A blue title band and cyan category strip.
2. A left category pane: System, Files, Storage, Network, Applications,
   Hardware and Power.
3. A right command pane containing the commands belonging to the selected
   category. The list scrolls independently and uses reverse-video selection.
4. A lower detail area showing the selected command, its purpose and usage.
5. A status row and a keyboard legend.

On larger character geometries the command list displays more rows; on compact
framebuffers the same two-pane focus model is retained in a simplified layout.
The renderer reserves the final terminal column to avoid triggering the
terminal's implicit wrap behavior during positioned drawing.

A rendered 80x25 preview using the actual framebuffer terminal and TUI sources
is included at [`DEV15_TUI_PREVIEW.png`](DEV15_TUI_PREVIEW.png). It is a host
rendering preview, not a screenshot of a booted VM.

## Categories and command coverage

The menu's `command_catalog.c` table lists canonical launch lines for all
implemented Shell command families:

- **System:** HELP, VER, SYSINFO, DIAG, MEM, MEMMAP, VMSTAT, HEAP, HISTORY,
  CLEARHIST, CLS, BEEP and ECHO.
- **Files:** DIR, TREE, DF, PWD, CD, MKDIR, TOUCH, WRITE, APPEND, TYPE, RM,
  RMDIR and OS:.
- **Storage:** DISK PROBE/LIST/INFO/STATUS/PARTITIONS/VERIFY/ARM-WRITE/
  DISARM-WRITE; FDISK view, MBR INIT, CREATE, DELETE and TYPE; and the
  implemented PFS INFO/SPACE/CHECK/VERIFY/FORMAT/MOUNT/UNMOUNT/LS/CAT/WRITE/
  RM/RENAME/RECOVER/INSTALL operations.
- **Network:** NET START/STOP, IFCONFIG status/configuration, IP ADDR,
  ROUTE SHOW/ADD/DEL, PING, DHCP, DNS, NSLOOKUP, HTTP GET and DOWNLOAD.
- **Applications:** APP LIST/INFO/RUN/PS, RUN, XAEINFO, PS and PACMAN.
- **Hardware:** HW, PCI and FWINFO.
- **Power:** SHUTDOWN and REBOOT.

The catalog currently contains **80 selectable launch entries** across the
seven categories: System 13, Files 13, Storage 27, Network 14, Applications 8,
Hardware 3 and Power 2. The command name/alias list used by Shell Tab completion
is exposed from the same catalog module. Aliases are not repeated as separate
menu entries when a canonical entry already exposes the same operation.
MENU/DESKTOP itself is not listed as a command because it is the manager
currently being displayed.

The menu launches normal Shell command lines. It does not duplicate disk,
filesystem, network or VM operations. Thus a menu command receives the same
argument validation, error reporting, write-protection, preview and device
checks as the corresponding command entered at the Shell prompt.

## Navigation

The initial focus is the right command list, so Up/Down immediately selects a
launchable command. Move focus to the left category pane with Left or Tab;
select a category with Up/Down; use Right or Tab to return to the command list.
Enter on a category moves focus to its command list; Enter on a command opens
its launcher.

| Key | Action |
|---|---|
| Up / Down | Select category or command in the focused pane |
| Left / Right | Switch focus between category and command panes |
| Tab | Toggle pane focus |
| PgUp / PgDn | Page through the command list |
| Enter | Focus the command pane, or launch the selected command |
| F1 | Launch HELP |
| F2 | Jump to Storage |
| F3 / F8 | Jump to Hardware |
| F4 | Select DIAG in System |
| F5 | Jump to Applications |
| F6 | Jump to Files |
| F7 | Jump to Network |
| Esc / F10 | Return to the command interpreter |

At the Shell prompt, the existing F1-F6 shortcuts and F10 manager shortcut
remain available when the input line is empty.

## Command arguments and confirmations

Entries that accept parameters open a one-line command editor prefilled with
the canonical command. Type to insert, Backspace to delete, Left/Right to move
the insertion point, Enter to submit and Esc to cancel. Required-argument
entries cannot be submitted with an empty argument field. Optional-argument
entries may be submitted as-is.

Commands marked as state-changing or destructive show an additional launcher
confirmation and require `Y`. FDISK MBR init/create/delete/type, route changes,
interface configuration and XAPFS unmount have dedicated menu entries. This is
an extra UI gate, not a replacement for
the existing subsystem safeguards. For example, PFS FORMAT still requires its
explicit format token and the storage command's preview confirmation; partition
operations retain their own preview/Y-N confirmation; disk write arming still
checks the underlying device's reported capabilities. SATA/AHCI remains
hardware read-only in this development baseline.

SHUTDOWN and REBOOT are also protected by the manager's `Y` confirmation. The
same commands typed directly at the Shell retain their existing direct-command
semantics.

## Scrollback and lifecycle

Positioned full-screen drawing is excluded from the line-based Shell scrollback.
When a command is launched, its output is rendered by the normal terminal and
can use the existing PgUp/PgDn scrollback or report-specific pager. Returning to
the manager restores the TUI without copying its character grid into Shell
history.

## Current limits

- The command editor supports insertion, Backspace, Left/Right movement and a
  horizontally scrolling input viewport, but does not yet implement Home/End,
  Delete, clipboard or command history within the modal editor.
- The manager lists implemented commands; it does not imply that an unsupported
  hardware operation has become supported. The original command handler may
  correctly return UNSUPPORTED or a device-specific refusal.
- File operations still use the existing XARFS/XAPFS command implementations;
  a full Norton Commander-style dual-directory file browser is future work.
- F1-F10 decoding is present in the PS/2 set-1 keyboard path, but the exact
  VMware/physical keyboard behavior still requires target-machine validation.
