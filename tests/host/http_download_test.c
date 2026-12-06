#include "xa.h"
#include "xa_dhcp.h"
#include "xa_dns.h"
#include "xa_http.h"
#include "xa_net_stack.h"
#include "xa_storage_service.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint8_t remote_ip[4] = {198u, 51u, 100u, 20u};
static const uint8_t dns_ip[4] = {192u, 168u, 3u, 2u};
static const uint8_t ok_response[] =
    "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nhello";
static const uint8_t missing_response[] =
    "HTTP/1.1 404 Not Found\r\nContent-Length: 3\r\nConnection: close\r\n\r\n404";
static const uint8_t *mock_response = ok_response;
static size_t mock_response_length = sizeof(ok_response) - 1u;
static char captured_request[1400];
static size_t captured_request_length;
static char saved_name[48];
static uint8_t saved_data[32];
static size_t saved_length;
static unsigned tcp_calls;
static unsigned dns_calls;
static unsigned storage_calls;
static bool volume_ready = true;
static bool dns_ready = true;
static bool tcp_ok = true;

void terminal_write(const char *text) { (void)text; }
void terminal_write_u64(uint64_t value) { (void)value; }
void terminal_putc(char value) { (void)value; }
void terminal_newline(void) {}
void *kmalloc(size_t size) { return malloc(size); }
bool kfree(void *pointer) { free(pointer); return true; }
bool xa_dhcp_get_dns(uint8_t address[4]) {
    if (!dns_ready || address == NULL) return false;
    memcpy(address, dns_ip, sizeof(dns_ip));
    return true;
}
bool xa_dns_lookup(const char *name, const uint8_t server[4],
                   uint8_t address[4], uint32_t timeout_ms) {
    assert(name != NULL && strcmp(name, "Example.COM") == 0);
    assert(server != NULL && memcmp(server, dns_ip, sizeof(dns_ip)) == 0);
    assert(timeout_ms == 4000u);
    ++dns_calls;
    memcpy(address, remote_ip, sizeof(remote_ip));
    return true;
}
bool xa_net_tcp_exchange(const uint8_t destination_ip[4], uint16_t destination_port,
                         const void *request, size_t request_length,
                         uint8_t *response, size_t response_capacity,
                         size_t *response_length, uint32_t timeout_ms) {
    assert(destination_ip != NULL && memcmp(destination_ip, remote_ip, 4u) == 0);
    assert(destination_port == 80u);
    assert(request != NULL && request_length < sizeof(captured_request));
    assert(response != NULL && response_length != NULL);
    assert(response_capacity >= mock_response_length);
    assert(timeout_ms == 20000u);
    memcpy(captured_request, request, request_length);
    captured_request[request_length] = '\0';
    captured_request_length = request_length;
    ++tcp_calls;
    if (!tcp_ok) return false;
    memcpy(response, mock_response, mock_response_length);
    *response_length = mock_response_length;
    return true;
}
bool xa_storage_download_ready(void) { return volume_ready; }
bool xa_storage_write_download(const char *name, const void *data, size_t size) {
    assert(name != NULL && data != NULL && size <= sizeof(saved_data));
    ++storage_calls;
    size_t i = 0u;
    while (name[i] != '\0' && i + 1u < sizeof(saved_name)) {
        saved_name[i] = name[i];
        ++i;
    }
    saved_name[i] = '\0';
    memcpy(saved_data, data, size);
    saved_length = size;
    return true;
}

int main(void) {
    assert(xa_http_download("http://Example.COM/Dir/CaseFile.bin?Q=MiXeD#ignored", "Saved.BIN"));
    assert(dns_calls == 1u && tcp_calls == 1u && storage_calls == 1u);
    assert(strcmp(saved_name, "Saved.BIN") == 0);
    assert(saved_length == 5u && memcmp(saved_data, "hello", 5u) == 0);
    const char expected_prefix[] = "GET /Dir/CaseFile.bin?Q=MiXeD HTTP/1.0\r\nHost: Example.COM\r\n";
    assert(strncmp(captured_request, expected_prefix, sizeof(expected_prefix) - 1u) == 0);
    assert(captured_request_length > 0u);

    /* HTTPS must be rejected, never silently downgraded to plain HTTP. */
    assert(!xa_http_download("https://Example.COM/secret.bin", "Secret.BIN"));
    assert(tcp_calls == 1u && storage_calls == 1u);

    /* A non-200 response is not written to the persistent volume. */
    mock_response = missing_response;
    mock_response_length = sizeof(missing_response) - 1u;
    assert(!xa_http_download("http://Example.COM/missing.bin", "Missing.BIN"));
    assert(tcp_calls == 2u && storage_calls == 1u);

    /* A volume that is not mounted writable must fail before any network I/O. */
    volume_ready = false;
    unsigned before_tcp = tcp_calls;
    assert(!xa_http_download("http://Example.COM/file.bin", "File.BIN"));
    assert(tcp_calls == before_tcp);

    /* URL control bytes and traversal-like file names are rejected. */
    volume_ready = true;
    const char bad_url[] = "http://Example.COM/a\r\nInjected: yes";
    assert(!xa_http_download(bad_url, "Bad.BIN"));
    assert(!xa_http_download("http://Example.COM/file.bin", "../BAD.BIN"));
    assert(tcp_calls == before_tcp);

    puts("HTTP download URL, DNS, request, HTTPS refusal, status handling, and XAPFS gate tests: PASS");
    return 0;
}
