#ifndef XA_SHA256_H
#define XA_SHA256_H

#include <stddef.h>
#include <stdint.h>

void xa_sha256_compute(const void *data, size_t length, uint8_t digest[32]);

#endif
