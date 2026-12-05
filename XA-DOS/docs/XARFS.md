# XARFS 0.1 — XA-DOS RAM Filesystem

XARFS 0.1 is a volatile in-memory filesystem with a hierarchical directory tree.
It is initialized at every boot and is not a persistent disk format.

## Layout

- 64 fixed node slots total, including the root node.
- 63 allocatable file/directory entries across the whole tree.
- 23-byte maximum name, looked up case-insensitively.
- 4096 bytes maximum file payload per node.
- One current working directory addressed from the `OS:` root.
- Both `/` and `\\` are accepted as path separators.
- `.` and `..` path components are supported.

The node table and file payloads are statically reserved in kernel BSS. This
keeps XARFS simple while persistent block storage is being developed.

## Shell operations

| Command | Operation |
|---|---|
| `dir [path]`, `ls [path]` | List a directory or show a file's size |
| `cd [path]` | Change directory; without a path, print the current directory |
| `pwd` | Print the current directory |
| `mkdir name` | Create a directory |
| `touch name` | Create an empty file if it does not exist |
| `write file text` | Create or overwrite a file with one line of text |
| `append file text` | Append text on a new line |
| `cat file`, `type file` | Display file contents |
| `rm file`, `del file` | Delete a file |
| `rmdir directory` | Delete an empty directory |
| `tree [path]` | Display a directory tree |
| `df` | Show node and payload capacity use |

Names containing spaces, timestamps, permissions, links, and persistent metadata
are outside this RAM filesystem revision.
