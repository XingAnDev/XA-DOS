# XA-DOS Terminal Scrollback

## Shell scrollback

At the ordinary Shell input prompt, `PgUp` and `PgDn` browse a bounded 256-line circular history buffer. Each stored line is limited to the terminal's 160-character maximum. Navigation moves approximately one screen page at a time. The live input cursor is hidden while viewing history.

Pressing any key other than `PgUp` or `PgDn` returns to the live terminal view; that key is then processed normally by the Shell line editor. This lets the user resume typing without a separate exit command. `CLS` clears the scrollback buffer. The buffer is volatile and is lost on reboot.

## Dedicated report pagers

`HW`, `PCI`, `FDISK`, and disk/PFS report screens keep their own local page navigation. In those full-screen views, `PgUp` / `PgDn` changes the report page and `Esc` returns to the Shell. The report pager takes precedence over the global Shell scrollback handler while it is active.

## Resource bound

The ring buffer uses 256 x 160 bytes of text plus small per-line metadata (about 40 KiB of static memory). It does not allocate memory while output is being written or while the user scrolls. Full-screen XAE v2 application rendering is excluded from capture to prevent game frames from filling the Shell history.
