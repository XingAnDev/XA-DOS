# XA-DOS Terminal Scrollback

## Shell scrollback

At the ordinary Shell input prompt, `PgUp` and `PgDn` browse a bounded 256-line circular history buffer. Each stored line is limited to the terminal's 160-character maximum. Navigation moves approximately one screen page at a time. The live input cursor is hidden while viewing history.

Pressing any key other than `PgUp` or `PgDn` returns to the live terminal view; that key is then processed normally by the Shell line editor. This lets the user resume typing without a separate exit command. `CLS` clears the scrollback buffer. The buffer is volatile and is lost on reboot.

## Dedicated report pagers

`HW`, `PCI`, `FDISK`, and disk/PFS report screens keep their own local page navigation. In those full-screen views, `PgUp` / `PgDn` changes the report page and `Esc` returns to the Shell. The report pager takes precedence over the global Shell scrollback handler while it is active.

## Resource bound

The ring buffer uses 256 x 160 bytes of text plus small per-line metadata (about 40 KiB of static memory). It does not allocate memory while output is being written or while the user scrolls. Full-screen XAE v2 application rendering is excluded from capture to prevent game frames from filling the Shell history.


## Full-screen DOS System Manager (DEV14)

`MENU` or `DESKTOP` opens the keyboard-first DOS System Manager. It uses a
blue title band, category strip, framed task list, contextual command hints,
reverse-video selection, a status row and a function-key legend. The classic
layout targets 80x25 character cells; compact and expanded framebuffer sizes
are handled by alternate layout bounds. See [`DEV14_UI_DESIGN.md`](DEV14_UI_DESIGN.md).

At an empty Shell prompt, F1 submits `HELP`, F2 `DISK LIST`, F3 `HW`, F4
`DIAG`, F5 `APP LIST`, F6 `DIR`, and F10 opens `MENU`. In the manager, arrows
move through the task list, Enter launches the selected report, and ESC/F10
returns to the Shell. Function keys are ignored while a command line is being
edited so that a shortcut cannot silently replace partially typed input.

The manager temporarily disables line-oriented scrollback capture because
positioned redraws are not a transcript. It restores the capture state before
returning to the Shell or launching a report. Normal report output remains
available through PgUp/PgDn, and existing report-specific pagers are unchanged.
