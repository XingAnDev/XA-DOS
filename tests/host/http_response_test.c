#include "xa_http.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static void test_content_length(void) {
    uint8_t response[] = "HTTP/1.0 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nhello";
    xa_http_response_t parsed;
    assert(xa_http_parse_response(response, sizeof(response) - 1u, &parsed));
    assert(parsed.status_code == 200u && parsed.has_content_length && !parsed.chunked);
    assert(parsed.body_length == 5u);
    assert(memcmp(response + parsed.body_offset, "hello", 5u) == 0);
}

static void test_chunked(void) {
    uint8_t response[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\nWiki\r\n5;ext=yes\r\npedia\r\n0\r\n\r\n";
    xa_http_response_t parsed;
    assert(xa_http_parse_response(response, sizeof(response) - 1u, &parsed));
    assert(parsed.status_code == 200u && parsed.chunked && !parsed.has_content_length);
    assert(parsed.body_length == 9u);
    assert(memcmp(response + parsed.body_offset, "Wikipedia", 9u) == 0);
}

static void test_reject_ambiguous_or_incomplete(void) {
    uint8_t ambiguous[] = "HTTP/1.1 200 OK\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n";
    uint8_t truncated[] = "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nabc";
    uint8_t malformed_chunk[] = "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nZZ\r\nxx\r\n0\r\n\r\n";
    xa_http_response_t parsed;
    assert(!xa_http_parse_response(ambiguous, sizeof(ambiguous) - 1u, &parsed));
    assert(!xa_http_parse_response(truncated, sizeof(truncated) - 1u, &parsed));
    assert(!xa_http_parse_response(malformed_chunk, sizeof(malformed_chunk) - 1u, &parsed));
}

static void test_status_and_header_bounds(void) {
    uint8_t not_found[] = "HTTP/1.1 404 Not Found\r\nContent-Length: 3\r\n\r\nbad";
    uint8_t no_terminator[XA_HTTP_HEADER_MAX + 8u];
    memset(no_terminator, 'A', sizeof(no_terminator));
    xa_http_response_t parsed;
    assert(xa_http_parse_response(not_found, sizeof(not_found) - 1u, &parsed));
    assert(parsed.status_code == 404u);
    assert(!xa_http_parse_response(no_terminator, sizeof(no_terminator), &parsed));
}

int main(void) {
    test_content_length();
    test_chunked();
    test_reject_ambiguous_or_incomplete();
    test_status_and_header_bounds();
    /* Chunk extensions are ignored only when they contain visible ASCII. */
    uint8_t bad_extension[] =
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
        "1;note=bad\001\r\nx\r\n0\r\n\r\n";
    xa_http_response_t parsed;
    assert(!xa_http_parse_response(bad_extension, sizeof(bad_extension) - 1u, &parsed));

    puts("HTTP response framing, chunk decoding and rejection tests: PASS");
    return 0;
}
