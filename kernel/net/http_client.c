#include "xa.h"
#include "xa_dhcp.h"
#include "xa_dns.h"
#include "xa_http.h"
#include "xa_memory.h"
#include "xa_net_stack.h"
#include "xa_sha256.h"
#include "xa_storage_service.h"

#define HTTP_REQUEST_MAX 1100u
#define HTTP_TIMEOUT_MS 20000u

typedef struct {
    char host[XA_HTTP_URL_HOST_MAX + 1u];
    char path[XA_HTTP_URL_PATH_MAX + 1u];
    uint16_t port;
} http_url_t;

static char lower_char(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool starts_ci(const char *text, const char *prefix) {
    size_t i = 0u;
    while (prefix[i] != '\0') {
        if (text[i] == '\0' || lower_char(text[i]) != lower_char(prefix[i])) return false;
        ++i;
    }
    return true;
}

static bool parse_ipv4_literal(const char *text, uint8_t out[4]) {
    if (text == NULL || out == NULL) return false;
    uint32_t value = 0u;
    unsigned digits = 0u;
    size_t octet = 0u;
    for (size_t i = 0u;; ++i) {
        char c = text[i];
        if (c >= '0' && c <= '9') {
            if (++digits > 3u) return false;
            value = value * 10u + (uint32_t)(c - '0');
            if (value > 255u) return false;
        } else if (c == '.' || c == '\0') {
            if (digits == 0u || octet >= 4u) return false;
            out[octet++] = (uint8_t)value;
            value = 0u;
            digits = 0u;
            if (c == '\0') break;
        } else return false;
    }
    return octet == 4u;
}

static bool host_char_valid(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-' || c == '.';
}

static bool parse_url(const char *text, http_url_t *url) {
    if (text == NULL || url == NULL) return false;
    if (starts_ci(text, "https://")) return false;
    if (!starts_ci(text, "http://")) return false;
    const char *authority = text + 7u;
    const char *authority_end = authority;
    while (*authority_end != '\0' && *authority_end != '/' &&
           *authority_end != '?' && *authority_end != '#') ++authority_end;
    if (authority_end == authority) return false;
    for (const char *p = authority; p < authority_end; ++p)
        if (*p == '@' || *p == '[' || *p == ']') return false; /* No userinfo / IPv6 literal yet. */

    const char *port_sep = NULL;
    for (const char *p = authority; p < authority_end; ++p) {
        if (*p == ':') {
            if (port_sep != NULL) return false;
            port_sep = p;
        }
    }
    const char *host_end = port_sep != NULL ? port_sep : authority_end;
    size_t host_length = (size_t)(host_end - authority);
    if (host_length == 0u || host_length > XA_HTTP_URL_HOST_MAX) return false;
    for (size_t i = 0u; i < host_length; ++i) {
        char c = authority[i];
        if (!host_char_valid(c)) return false;
        url->host[i] = c;
    }
    url->host[host_length] = '\0';
    if (url->host[0] == '.' || url->host[host_length - 1u] == '.' ||
        url->host[0] == '-' || url->host[host_length - 1u] == '-') return false;

    url->port = 80u;
    if (port_sep != NULL) {
        const char *p = port_sep + 1u;
        if (p == authority_end) return false;
        uint32_t port = 0u;
        for (; p < authority_end; ++p) {
            if (*p < '0' || *p > '9') return false;
            port = port * 10u + (uint32_t)(*p - '0');
            if (port > 65535u) return false;
        }
        if (port == 0u) return false;
        url->port = (uint16_t)port;
    }

    const char *path = authority_end;
    const char *fragment = path;
    while (*fragment != '\0' && *fragment != '#') ++fragment;
    const char *path_end = fragment;
    size_t path_length = (size_t)(path_end - path);
    if (path_length == 0u) {
        url->path[0] = '/';
        url->path[1] = '\0';
    } else {
        size_t output_length = 0u;
        if (*path == '?') url->path[output_length++] = '/';
        for (size_t i = 0u; i < path_length; ++i) {
            unsigned char c = (unsigned char)path[i];
            if (c <= 0x20u || c >= 0x7Fu || c == '\\' || c == '\r' || c == '\n') return false;
            if (output_length + 1u >= sizeof(url->path)) return false;
            url->path[output_length++] = (char)c;
        }
        url->path[output_length] = '\0';
    }
    return true;
}

static bool filename_valid(const char *name) {
    if (name == NULL || name[0] == '\0') return false;
    size_t length = 0u;
    while (name[length] != '\0') {
        if (++length > XA_HTTP_FILENAME_MAX) return false;
        char c = name[length - 1u];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    }
    return !(length == 1u && name[0] == '.') &&
           !(length == 2u && name[0] == '.' && name[1] == '.');
}

static bool append_text(char *buffer, size_t capacity, size_t *length, const char *text) {
    if (buffer == NULL || length == NULL || text == NULL) return false;
    for (size_t i = 0u; text[i] != '\0'; ++i) {
        if (*length + 1u >= capacity) return false;
        buffer[(*length)++] = text[i];
    }
    buffer[*length] = '\0';
    return true;
}

static bool append_port(char *buffer, size_t capacity, size_t *length, uint16_t port) {
    char digits[5];
    size_t count = 0u;
    do {
        digits[count++] = (char)('0' + (port % 10u));
        port = (uint16_t)(port / 10u);
    } while (port != 0u && count < sizeof(digits));
    if (*length + count >= capacity) return false;
    while (count != 0u) buffer[(*length)++] = digits[--count];
    buffer[*length] = '\0';
    return true;
}

static void print_digest(const uint8_t digest[32]) {
    static const char hex[] = "0123456789abcdef";
    for (size_t i = 0u; i < 32u; ++i) {
        terminal_putc(hex[digest[i] >> 4]);
        terminal_putc(hex[digest[i] & 0x0Fu]);
    }
    terminal_newline();
}

bool xa_http_download(const char *url_text, const char *filename) {
    http_url_t url;
    uint8_t remote_ip[4];
    uint8_t dns_server[4];
    uint8_t digest[32];
    uint8_t *response = NULL;
    char request[HTTP_REQUEST_MAX];
    size_t request_length = 0u;
    size_t response_length = 0u;
    xa_http_response_t parsed;
    bool numeric_host;

    if (!filename_valid(filename)) {
        terminal_write("DOWNLOAD REFUSED: INVALID XAPFS FILE NAME (1-39 ASCII CHARACTERS).\n");
        return false;
    }
    if (!xa_storage_download_ready()) {
        terminal_write("DOWNLOAD REFUSED: MOUNT A WRITABLE XAPFS VOLUME FIRST.\n");
        return false;
    }
    if (url_text != NULL && starts_ci(url_text, "https://")) {
        terminal_write("HTTPS REFUSED: TLS AND CERTIFICATE VALIDATION ARE NOT IMPLEMENTED. NO HTTP DOWNGRADE.\n");
        return false;
    }
    if (!parse_url(url_text, &url)) {
        terminal_write("USAGE: DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME\n");
        return false;
    }

    numeric_host = parse_ipv4_literal(url.host, remote_ip);
    if (!numeric_host) {
        if (!xa_dhcp_get_dns(dns_server)) {
            terminal_write("DNS SERVER UNAVAILABLE. RUN DHCP ETH0 OR USE AN IPV4 URL.\n");
            return false;
        }
        terminal_write("RESOLVING "); terminal_write(url.host); terminal_write(" ... ");
        if (!xa_dns_lookup(url.host, dns_server, remote_ip, 4000u)) {
            terminal_write("DNS FAILED.\n");
            return false;
        }
        terminal_write("OK\n");
    }

    request[0] = '\0';
    if (!append_text(request, sizeof(request), &request_length, "GET ") ||
        !append_text(request, sizeof(request), &request_length, url.path) ||
        !append_text(request, sizeof(request), &request_length, " HTTP/1.0\r\nHost: ") ||
        !append_text(request, sizeof(request), &request_length, url.host)) {
        terminal_write("HTTP REQUEST TOO LARGE.\n");
        return false;
    }
    if (url.port != 80u) {
        if (!append_text(request, sizeof(request), &request_length, ":") ||
            !append_port(request, sizeof(request), &request_length, url.port)) {
            terminal_write("HTTP REQUEST TOO LARGE.\n");
            return false;
        }
    }
    if (!append_text(request, sizeof(request), &request_length,
                     "\r\nUser-Agent: XA-DOS/1.0.0-dev11\r\nAccept: */*\r\n"
                     "Accept-Encoding: identity\r\nConnection: close\r\n\r\n")) {
        terminal_write("HTTP REQUEST TOO LARGE.\n");
        return false;
    }

    response = (uint8_t *)kmalloc(XA_HTTP_MAX_RESPONSE);
    if (response == NULL) {
        terminal_write("DOWNLOAD FAILED: INSUFFICIENT MEMORY FOR 64-KIB STAGING BUFFER.\n");
        return false;
    }

    terminal_write("HTTP GET "); terminal_write(url.host); terminal_write(url.path); terminal_newline();
    terminal_write("TCP CONNECT ... ");
    if (!xa_net_tcp_exchange(remote_ip, url.port, request, request_length,
                             response, XA_HTTP_MAX_RESPONSE, &response_length,
                             HTTP_TIMEOUT_MS)) {
        terminal_write("FAILED / TIMEOUT / CONNECTION RESET.\n");
        (void)kfree(response);
        return false;
    }
    terminal_write("RECEIVED "); terminal_write_u64(response_length); terminal_write(" RESPONSE BYTES.\n");

    if (!xa_http_parse_response(response, response_length, &parsed)) {
        terminal_write("HTTP RESPONSE REJECTED: INVALID OR INCOMPLETE FRAMING.\n");
        (void)kfree(response);
        return false;
    }
    if (parsed.status_code != 200u) {
        terminal_write("HTTP STATUS "); terminal_write_u64(parsed.status_code);
        terminal_write("; FILE NOT COMMITTED. REDIRECTS ARE NOT FOLLOWED.\n");
        (void)kfree(response);
        return false;
    }
    if (parsed.body_length == 0u || parsed.body_length > XA_HTTP_MAX_BODY) {
        terminal_write("DOWNLOAD REFUSED: EMPTY BODY OR 64-KIB LIMIT EXCEEDED.\n");
        (void)kfree(response);
        return false;
    }

    const uint8_t *body = response + parsed.body_offset;
    xa_sha256_compute(body, parsed.body_length, digest);
    terminal_write("SHA-256 CALCULATED (FINGERPRINT ONLY; NO TRUSTED SERVER DIGEST).\n");

    terminal_write("COMMITTING TO XAPFS: "); terminal_write(filename); terminal_write(" ... ");
    if (!xa_storage_write_download(filename, body, parsed.body_length)) {
        terminal_write("FAILED: COMMIT OR READ-BACK CHECK FAILED. VOLUME MAY BE UNMOUNTED; REMOUNT AND RUN PFS LS / CAT BEFORE RETRYING.\n");
        (void)kfree(response);
        return false;
    }
    terminal_write("COMMITTED; XAPFS READ-BACK / CRC32 VERIFICATION PASSED.\n");
    terminal_write("SIZE: "); terminal_write_u64(parsed.body_length); terminal_write(" BYTES\nSHA-256: ");
    print_digest(digest);
    (void)kfree(response);
    return true;
}
