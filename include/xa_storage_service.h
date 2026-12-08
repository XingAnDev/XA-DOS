#ifndef XA_STORAGE_SERVICE_H
#define XA_STORAGE_SERVICE_H

#include <stdbool.h>
#include <stddef.h>
#include "xa_pfs.h"

bool xa_storage_download_ready(void);
bool xa_storage_write_download(const char *name, const void *data, size_t size);
bool xa_storage_read_program(const char *name, void *buffer, size_t capacity, size_t *size_out);
size_t xa_storage_list_files(xa_pfs_dirent_t *entries, size_t capacity);
bool xa_storage_get_volume_info(xa_pfs_info_t *info, size_t *disk_out, size_t *partition_out);
void xa_storage_print_diagnostics(void);

#endif
