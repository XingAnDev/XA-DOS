#ifndef XA_HTTP_H
#define XA_HTTP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_HTTP_HEADER_MAX 4096u
#define XA_HTTP_MAX_BODY 65536u
#define XA_HTTP_MAX_RESPONSE (XA_HTTP_HEADER_MAX + XA_HTTP_MAX_BODY)
#define XA_HTTP_URL_HOST_MAX 127u
#define XA_HTTP_URL_PATH_MAX 511u
#define XA_HTTP_FILENAME_MAX 39u

typedef struct {
    uint16_t status_code;
    size_t body_offset;
    size_t body_length;
    bool has_content_length;
    bool chunked;
} xa_http_response_t;

bool xa_http_parse_response(uint8_t *buffer, size_t length,
                            xa_http_response_t *response);
bool xa_http_download(const char *url, const char *filename);

#endif
