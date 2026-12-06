#ifndef XA_STORAGE_SERVICE_H
#define XA_STORAGE_SERVICE_H

#include <stdbool.h>
#include <stddef.h>

bool xa_storage_download_ready(void);
bool xa_storage_write_download(const char *name, const void *data, size_t size);
bool xa_storage_read_program(const char *name, void *buffer, size_t capacity, size_t *size_out);

#endif
