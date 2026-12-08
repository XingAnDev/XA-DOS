#include "xa_http.h"

static char lower_ascii(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool equal_ci_n(const uint8_t *text, size_t length, const char *literal) {
    size_t i = 0u;
    while (literal[i] != '\0') {
        if (i >= length || lower_ascii((char)text[i]) != lower_ascii(literal[i])) return false;
        ++i;
    }
    return i == length;
}

static bool find_header_end(const uint8_t *buffer, size_t length, size_t *header_end) {
    size_t limit = length < XA_HTTP_HEADER_MAX ? length : XA_HTTP_HEADER_MAX;
    for (size_t i = 0u; i + 3u < limit; ++i) {
        if (buffer[i] == '\r' && buffer[i + 1u] == '\n' &&
            buffer[i + 2u] == '\r' && buffer[i + 3u] == '\n') {
            *header_end = i + 4u;
            return true;
        }
    }
    return false;
}

static bool parse_decimal(const uint8_t *p, size_t length, uint64_t *value) {
    if (p == NULL || value == NULL || length == 0u) return false;
    uint64_t n = 0u;
    for (size_t i = 0u; i < length; ++i) {
        if (p[i] < '0' || p[i] > '9') return false;
        uint8_t digit = (uint8_t)(p[i] - '0');
        if (n > (UINT64_MAX - digit) / 10u) return false;
        n = n * 10u + digit;
    }
    *value = n;
    return true;
}

static bool parse_chunked(uint8_t *buffer, size_t length,
                          size_t body_start, size_t *decoded_length) {
    size_t src = body_start;
    size_t dst = body_start;
    while (src < length) {
        size_t line_end = src;
        while (line_end + 1u < length &&
               !(buffer[line_end] == '\r' && buffer[line_end + 1u] == '\n')) {
            if (buffer[line_end] == '\n' || buffer[line_end] == '\r') return false;
            ++line_end;
        }
        if (line_end + 1u >= length || line_end == src) return false;
        size_t size_end = src;
        while (size_end < line_end && buffer[size_end] != ';') ++size_end;
        if (size_end == src || size_end - src > 16u) return false;
        if (size_end < line_end) {
            /* Chunk extensions are ignored, but control bytes are never accepted. */
            for (size_t i = size_end + 1u; i < line_end; ++i)
                if (buffer[i] < 0x20u || buffer[i] > 0x7Eu) return false;
        }
        uint64_t chunk_size = 0u;
        for (size_t i = src; i < size_end; ++i) {
            uint8_t c = buffer[i];
            uint8_t digit;
            if (c >= '0' && c <= '9') digit = (uint8_t)(c - '0');
            else if (c >= 'a' && c <= 'f') digit = (uint8_t)(c - 'a' + 10u);
            else if (c >= 'A' && c <= 'F') digit = (uint8_t)(c - 'A' + 10u);
            else return false;
            if (chunk_size > (UINT64_MAX - digit) / 16u) return false;
            chunk_size = chunk_size * 16u + digit;
        }
        src = line_end + 2u;
        if (chunk_size == 0u) {
            /* Validate trailer lines; empty trailer section is a single CRLF. */
            while (src + 1u < length) {
                size_t trailer_end = src;
                while (trailer_end + 1u < length &&
                       !(buffer[trailer_end] == '\r' && buffer[trailer_end + 1u] == '\n')) {
                    if (buffer[trailer_end] == '\n' || buffer[trailer_end] == '\r') return false;
                    ++trailer_end;
                }
                if (trailer_end + 1u >= length) return false;
                if (trailer_end == src) {
                    src += 2u;
                    if (src != length) return false;
                    *decoded_length = dst - body_start;
                    return true;
                }
                bool colon = false;
                for (size_t i = src; i < trailer_end; ++i) if (buffer[i] == ':') colon = true;
                if (!colon) return false;
                src = trailer_end + 2u;
            }
            return false;
        }
        if (chunk_size > (uint64_t)(length - src) ||
            chunk_size > (uint64_t)(SIZE_MAX - dst)) return false;
        size_t chunk = (size_t)chunk_size;
        if (chunk > length - src || length - src - chunk < 2u) return false;
        if (buffer[src + chunk] != '\r' || buffer[src + chunk + 1u] != '\n') return false;
        for (size_t i = 0u; i < chunk; ++i) buffer[dst + i] = buffer[src + i];
        dst += chunk;
        src += chunk + 2u;
    }
    return false;
}

bool xa_http_parse_response(uint8_t *buffer, size_t length,
                            xa_http_response_t *response) {
    if (buffer == NULL || response == NULL || length < 12u) return false;
    size_t header_end = 0u;
    if (!find_header_end(buffer, length, &header_end)) return false;

    size_t first_end = 0u;
    while (first_end + 1u < header_end &&
           !(buffer[first_end] == '\r' && buffer[first_end + 1u] == '\n')) ++first_end;
    if (first_end + 1u >= header_end || first_end < 12u) return false;
    bool version_ok = (buffer[0] == 'H' || buffer[0] == 'h') &&
        (buffer[1] == 'T' || buffer[1] == 't') &&
        (buffer[2] == 'T' || buffer[2] == 't') &&
        (buffer[3] == 'P' || buffer[3] == 'p') && buffer[4] == '/' &&
        ((buffer[5] == '1' && buffer[6] == '.' && (buffer[7] == '0' || buffer[7] == '1')));
    if (!version_ok || buffer[8] != ' ') return false;
    if (buffer[9] < '0' || buffer[9] > '9' ||
        buffer[10] < '0' || buffer[10] > '9' ||
        buffer[11] < '0' || buffer[11] > '9') return false;

    uint16_t status = (uint16_t)((buffer[9] - '0') * 100u +
                                  (buffer[10] - '0') * 10u +
                                  (buffer[11] - '0'));
    bool has_length = false;
    bool has_transfer = false;
    uint64_t content_length = 0u;
    size_t pos = first_end + 2u;
    while (pos + 1u < header_end - 2u) {
        size_t line_end = pos;
        while (line_end + 1u < header_end &&
               !(buffer[line_end] == '\r' && buffer[line_end + 1u] == '\n')) ++line_end;
        if (line_end + 1u >= header_end || line_end == pos) break;
        size_t colon = pos;
        while (colon < line_end && buffer[colon] != ':') ++colon;
        if (colon == pos || colon == line_end) return false;
        size_t value_start = colon + 1u;
        while (value_start < line_end && (buffer[value_start] == ' ' || buffer[value_start] == '\t')) ++value_start;
        size_t value_end = line_end;
        while (value_end > value_start && (buffer[value_end - 1u] == ' ' || buffer[value_end - 1u] == '\t')) --value_end;
        if (equal_ci_n(buffer + pos, colon - pos, "content-length")) {
            uint64_t parsed = 0u;
            if (has_length || !parse_decimal(buffer + value_start, value_end - value_start, &parsed)) return false;
            has_length = true;
            content_length = parsed;
        } else if (equal_ci_n(buffer + pos, colon - pos, "transfer-encoding")) {
            if (has_transfer || !equal_ci_n(buffer + value_start, value_end - value_start, "chunked")) return false;
            has_transfer = true;
        }
        pos = line_end + 2u;
    }
    if (has_length && has_transfer) return false; /* Reject ambiguous framing. */

    size_t body_available = length - header_end;
    response->status_code = status;
    response->body_offset = header_end;
    response->has_content_length = has_length;
    response->chunked = has_transfer;
    if (has_length) {
        if (content_length > XA_HTTP_MAX_BODY || content_length > SIZE_MAX ||
            body_available != (size_t)content_length) return false;
        response->body_length = (size_t)content_length;
        return true;
    }
    if (has_transfer) {
        size_t decoded = 0u;
        if (!parse_chunked(buffer, length, header_end, &decoded) || decoded > XA_HTTP_MAX_BODY) return false;
        response->body_length = decoded;
        return true;
    }
    if (body_available > XA_HTTP_MAX_BODY) return false;
    response->body_length = body_available; /* HTTP close-delimited response. */
    return true;
}
