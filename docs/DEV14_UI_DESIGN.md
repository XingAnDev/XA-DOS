# XA-DOS 1.0.0-dev14 — Classic DOS Text UI

DEV14 adds a keyboard-first full-screen System Manager on top of the existing
framebuffer character terminal. The interface borrows interaction patterns
from MS-DOS Shell, Norton Commander and other DOS-era text applications. It is
not a graphical desktop and does not add a window manager, mouse dependency,
font service or external UI runtime.

## Design principles

- Fixed-width character cells and deterministic cursor positioning.
- VGA-style 16-colour palette, with blue panels, cyan headings, reverse-video
  selection, monochrome command output, and explicit warning/status colours.
- ASCII box drawing (`+`, `-`, `|`, `=`) so the interface does not depend on a
  CP437 glyph renderer or Unicode font support.
- Keyboard-first navigation. The mouse is not required.
- Existing command-line tools remain the authoritative operations. The manager
  is a launcher and navigation layer; it does not duplicate disk or filesystem
  mutation logic.
- TUI drawing is excluded from the Shell's line-oriented scrollback buffer.
  Reports launched by the manager continue to use the normal Shell history and
  any report-specific pager.

## Layout

At the classic 80x25 size the screen uses:

1. A blue title band with product/version identity.
2. A cyan tab strip showing System, Files, Storage, Hardware, Diagnostics,
   Apps and Shell categories.
3. A framed main area with a task list on the left and contextual descriptions,
   command hints and safety notes on the right.
4. A reverse-video selection bar.
5. A status row and function-key legend.

For a larger framebuffer the panel is centered and capped at 104 columns. On
small framebuffers the manager switches to a compact single-column layout.
The framebuffer test covers 40x20, 80x25 and 160x80 character geometries.
The renderer reserves the final terminal column to avoid the terminal's
implicit wrap/scroll behavior during positioned drawing.

## Navigation and actions

| Key | Action |
|---|---|
| Up / Down | Move through the task list |
| Left / Right | Move through the task list (alternate navigation) |
| Enter | Launch the selected report |
| Esc / F10 | Return to the command interpreter |
| F1 | Help |
| F2 | Disk list |
| F3 | Hardware report |
| F4 | System diagnostics |
| F5 | Application catalog |
| F6 | RAM filesystem directory |

At the Shell prompt the same F1-F6 shortcuts submit their corresponding
commands when the current input line is empty. F10 submits `MENU` to open the
System Manager. Function keys do not overwrite partially typed input.

## Operational boundaries

- Opening Disk Manager runs `DISK LIST`, not `DISK PROBE`; it does not silently
  rescan controllers or disarm an existing write state.
- No UI action formats a volume, edits a partition table, arms disk writes,
  mounts a volume or starts a network interface automatically.
- Disk write authorization and confirmation remain in the existing storage
  command handlers.
- The Hardware item calls the existing paged `HW` report. Escape exits that
  report; PgUp/PgDn retain their report-specific behavior.
- The Applications item lists catalog entries; executing an application still
  requires an explicit `APP RUN` command.

## Current limitations

- The tab strip is a visual category strip; navigation is performed using the
  task list and function-key shortcuts rather than mouse-driven menus.
- There is no interactive dual-pane file manager yet. The Files item launches
  the existing `DIR` command and documents related file commands.
- There is no modal drop-down menu system, mouse input, editor, or native DOS
  program compatibility.
- The terminal renderer currently uses a built-in 5x7 bitmap glyph set scaled
  to each cell; the TUI intentionally uses printable ASCII only.
- The framebuffer and menu input path are host-tested, but the exact Windows ISO
  build, VMware resolution behavior, and physical PS/2 keyboard function-key
  behavior still require target validation.
