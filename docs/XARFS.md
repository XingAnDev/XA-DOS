# XARFS 0.1 — XA-DOS RAM Filesystem

XARFS 0.1 is a volatile in-memory filesystem with a hierarchical directory tree. It is initialized at every boot and is not a persistent disk format.

## Layout and limits

- 64 fixed node slots total, including the root node.
- 63 allocatable file/directory entries across the whole tree.
- 23-character maximum node name (the C name array is 24 bytes including NUL).
- 4096 bytes maximum file payload per node.
- Path buffer capacity is 128 bytes including NUL; a path of 128 or more bytes is rejected.
- One current working directory rooted at `OS:\`.
- Both `/` and `\` are accepted as path separators.
- `.` and `..` path components are supported.
- Lookup is ASCII case-insensitive.
- `OS:` is the only accepted volume prefix; other drive letters are rejected.
- Names with spaces are not supported by the current shell parser.

The node table and file payloads are statically reserved in kernel BSS. Each node includes a 4096-byte data array even when it represents a directory. The node count and per-file capacity are fixed.

## Initial contents

At boot, `xa_fs_init()` clears all nodes and creates:

```text
OS:\
├── README.TXT
└── SYSTEM\
    └── VERSION.TXT
```

Then `xa_exec_init()` registers the embedded `HELLO.XAE` executable in the root directory.

## Path behavior

Examples:

```text
OS:\README.TXT       absolute volume path
/SYSTEM/VERSION.TXT  root-relative path
SYSTEM\VERSION.TXT   relative path from OS:\
..                   parent directory
.                    current directory
```

Paths are resolved from the current working directory unless they start with a separator or include the supported `OS:` prefix. Only `OS:` is mounted.

## Shell operations

| Command | Operation |
|---|---|
| `dir [path]`, `ls [path]` | List a directory or show a file's size |
| `cd [path]` | Change directory; without a path, print current directory |
| `pwd` | Print current directory |
| `mkdir path` | Create a directory |
| `touch path` | Create an empty file if absent; existing regular file is accepted |
| `write file text` | Create or overwrite a text file with the remaining command text |
| `append file text` | Append text; insert a newline first if the old non-empty file lacks a trailing newline |
| `cat file`, `type file` | Display file contents |
| `rm file`, `del file`, `erase file` | Delete a regular file |
| `rmdir directory` | Delete an empty directory only |
| `tree [path]` | Recursively display a directory tree |
| `df` | Show used node slots and payload bytes |

The command parser takes the first whitespace-delimited token as a path for `write`/`append`; all remaining characters are content. Quoting, escaped spaces, timestamps, permissions, links, and persistent metadata are not implemented.

## C API (`include/xa_fs.h`)

```c
void xa_fs_init(void);
void xa_fs_getcwd(char *buffer, size_t capacity);
void xa_fs_print_cwd(void);
void xa_fs_list(const char *path);
void xa_fs_tree(const char *path);
void xa_fs_df(void);

xa_fs_result_t xa_fs_chdir(const char *path);
xa_fs_result_t xa_fs_mkdir(const char *path);
xa_fs_result_t xa_fs_touch(const char *path);
xa_fs_result_t xa_fs_write(const char *path, const char *data, bool append);
xa_fs_result_t xa_fs_write_bytes(const char *path, const void *data, size_t size);
xa_fs_result_t xa_fs_read_bytes(const char *path, void *buffer,
                                size_t capacity, size_t *size_out);
size_t xa_fs_complete(const char *partial, char *replacement, size_t capacity,
                      bool *unique, bool *is_directory);
void xa_fs_print_completions(const char *partial);
xa_fs_result_t xa_fs_cat(const char *path);
xa_fs_result_t xa_fs_remove(const char *path, bool directory);
```

### Binary write

`xa_fs_write_bytes()` creates a file when it does not exist and overwrites it when it does. The input size must be at most 4096 bytes. A null input pointer is accepted only for a zero-byte write.

### Binary read

`xa_fs_read_bytes()` reads a regular file into the caller's buffer. If `size_out` is non-null, it receives the full file size before checking the supplied capacity. If capacity is insufficient, the function returns `XA_FS_FILE_TOO_LARGE` and does not copy the file contents.

### Result codes

| Code | Meaning |
|---|---|
| `XA_FS_OK` | Success |
| `XA_FS_NOT_FOUND` | Path not found |
| `XA_FS_ALREADY_EXISTS` | Child with same name already exists |
| `XA_FS_NOT_DIRECTORY` | A path parent/component is not a directory |
| `XA_FS_IS_DIRECTORY` | A file operation targeted a directory |
| `XA_FS_NAME_TOO_LONG` | Empty or overlong node name |
| `XA_FS_NO_SPACE` | All node slots are occupied |
| `XA_FS_INVALID_PATH` | Invalid, too-long, or unsupported-volume path |
| `XA_FS_DIRECTORY_NOT_EMPTY` | Attempted to remove a non-empty directory |
| `XA_FS_FILE_TOO_LARGE` | Payload exceeds limit or read buffer is too small |

## Completion

`xa_fs_complete()` examines the final path component, resolves the parent directory, and returns the number of matching child nodes. The replacement contains the typed parent prefix plus the common prefix of matching names. When there is a unique match, `is_directory` reports whether the match is a directory. The Shell adds a backslash for a unique directory or a space for a unique file.

## Limitations

XARFS has no disk backend, filesystem-level partition mounting, mount table, journaling, permissions, timestamps, symbolic links, hard links, Unicode normalization, or persistence. A separate bounded block-device contract and read-only MBR/GPT parser are being developed, but no hardware disk driver or persistent filesystem is connected. All XARFS content is lost when `xa_fs_init()` runs on the next boot.
