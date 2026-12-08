#ifndef XA_FS_H
#define XA_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_FS_PATH_MAX 128u
#define XA_FS_FILE_MAX 4096u
#define XA_FS_MAX_NODES 64u

typedef struct {
    char path[XA_FS_PATH_MAX];
    uint32_t size_bytes;
} xa_fs_dirent_t;

typedef enum {
    XA_FS_OK = 0,
    XA_FS_NOT_FOUND,
    XA_FS_ALREADY_EXISTS,
    XA_FS_NOT_DIRECTORY,
    XA_FS_IS_DIRECTORY,
    XA_FS_NAME_TOO_LONG,
    XA_FS_NO_SPACE,
    XA_FS_INVALID_PATH,
    XA_FS_DIRECTORY_NOT_EMPTY,
    XA_FS_FILE_TOO_LARGE
} xa_fs_result_t;

void xa_fs_init(void);
void xa_fs_getcwd(char *buffer, size_t capacity);
void xa_fs_print_cwd(void);
void xa_fs_list(const char *path);
size_t xa_fs_list_files(xa_fs_dirent_t *entries, size_t capacity);
void xa_fs_tree(const char *path);
void xa_fs_df(void);
xa_fs_result_t xa_fs_chdir(const char *path);
xa_fs_result_t xa_fs_mkdir(const char *path);
xa_fs_result_t xa_fs_touch(const char *path);
xa_fs_result_t xa_fs_write(const char *path, const char *data, bool append);
xa_fs_result_t xa_fs_write_bytes(const char *path, const void *data, size_t size);
xa_fs_result_t xa_fs_read_bytes(const char *path, void *buffer, size_t capacity, size_t *size_out);
size_t xa_fs_complete(const char *partial, char *replacement, size_t capacity,
                      bool *unique, bool *is_directory);
void xa_fs_print_completions(const char *partial);
xa_fs_result_t xa_fs_cat(const char *path);
xa_fs_result_t xa_fs_remove(const char *path, bool directory);

#endif
