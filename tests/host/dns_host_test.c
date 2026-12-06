#include "xa.h"
#include "xa_dns.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

enum { DNS_MODE_A = 0, DNS_MODE_CNAME, DNS_MODE_BAD_SOURCE, DNS_MODE_BAD_QUESTION, DNS_MODE_BAD_POINTER };
static int test_mode;
static uint64_t fake_time;
static const uint8_t dns_server[4] = {192u, 0u, 2u, 53u};
static const uint8_t iface_ip[4] = {192u, 0u, 2u, 10u};

uint64_t timer_get_ms(void) { return fake_time++; }

bool xa_netif_get_by_name(const char *name, uint8_t *index_out, xa_netif_t *out) {
    if (name == NULL || strcmp(name, "eth0") != 0) return false;
    if (index_out != NULL) *index_out = 1u;
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
        out->used = true; out->up = true; out->has_ipv4 = true;
        memcpy(out->name, "eth0", 5u); memcpy(out->ipv4, iface_ip, 4u);
    }
    return true;
}

bool xa_net_resolve_ipv4(uint8_t interface_index, const uint8_t address[4],
                         uint8_t mac_out[6], uint32_t timeout_ms) {
    (void)timeout_ms;
    if (interface_index != 1u || address == NULL || mac_out == NULL ||
        memcmp(address, dns_server, 4u) != 0) return false;
    const uint8_t mac[6] = {2u, 0u, 0u, 0u, 0u, 53u};
    memcpy(mac_out, mac, sizeof(mac));
    return true;
}

static size_t append_a_answer(uint8_t *response, size_t pos, uint8_t last) {
    response[pos++] = 0xC0u; response[pos++] = 0x0Cu;
    response[pos++] = 0u; response[pos++] = 1u;
    response[pos++] = 0u; response[pos++] = 1u;
    response[pos++] = 0u; response[pos++] = 0u; response[pos++] = 0u; response[pos++] = 60u;
    response[pos++] = 0u; response[pos++] = 4u;
    response[pos++] = 198u; response[pos++] = 51u; response[pos++] = 100u; response[pos++] = last;
    return pos;
}

bool xa_net_udp_exchange(uint8_t interface_index, const uint8_t source_ip[4],
                         const uint8_t destination_ip[4], const uint8_t destination_mac[6],
                         uint16_t source_port, uint16_t destination_port,
                         const void *payload, size_t payload_length,
                         uint8_t *response, size_t response_capacity,
                         size_t *response_length, uint8_t response_source_ip[4],
                         uint32_t timeout_ms) {
    (void)destination_mac; (void)timeout_ms;
    if (interface_index != 1u || source_ip == NULL || destination_ip == NULL ||
        memcmp(source_ip, iface_ip, 4u) != 0 || memcmp(destination_ip, dns_server, 4u) != 0 ||
        source_port != 53000u || destination_port != 53u || payload == NULL ||
        response == NULL || response_length == NULL || response_source_ip == NULL ||
        payload_length < 17u) return false;
    const uint8_t *query = (const uint8_t *)payload;
    size_t qname_end = 12u;
    while (qname_end < payload_length && query[qname_end] != 0u) {
        uint8_t label = query[qname_end++];
        if (label > 63u || label > payload_length - qname_end) return false;
        qname_end += label;
    }
    if (qname_end >= payload_length || query[qname_end] != 0u) return false;
    qname_end += 1u;
    size_t question_end = qname_end + 4u;
    if (question_end > payload_length || question_end + 16u > response_capacity) return false;

    memset(response, 0, response_capacity);
    memcpy(response, query, question_end);
    response[2] = 0x81u; response[3] = 0x80u;
    response[4] = 0u; response[5] = 1u;
    response[6] = 0u; response[7] = test_mode == DNS_MODE_CNAME ? 2u : 1u;
    if (test_mode == DNS_MODE_BAD_QUESTION) response[13] = (uint8_t)'x';
    size_t pos = question_end;

    if (test_mode == DNS_MODE_CNAME || test_mode == DNS_MODE_BAD_POINTER) {
        response[pos++] = 0xC0u; response[pos++] = 0x0Cu;
        response[pos++] = 0u; response[pos++] = 5u;
        response[pos++] = 0u; response[pos++] = 1u;
        response[pos++] = 0u; response[pos++] = 0u; response[pos++] = 0u; response[pos++] = 60u;
        response[pos++] = 0u; response[pos++] = 15u;
        size_t cname_offset = pos;
        if (test_mode == DNS_MODE_BAD_POINTER) {
            response[pos++] = 0xC0u; response[pos++] = (uint8_t)cname_offset;
        } else {
            const uint8_t alias[] = {5u, 'a','l','i','a','s', 7u, 'e','x','a','m','p','l','e', 0u};
            memcpy(response + pos, alias, sizeof(alias)); pos += sizeof(alias);
        }
        if (pos + 16u > response_capacity) return false;
        response[pos++] = 0xC0u; response[pos++] = (uint8_t)cname_offset;
        response[pos++] = 0u; response[pos++] = 1u;
        response[pos++] = 0u; response[pos++] = 1u;
        response[pos++] = 0u; response[pos++] = 0u; response[pos++] = 0u; response[pos++] = 60u;
        response[pos++] = 0u; response[pos++] = 4u;
        response[pos++] = 203u; response[pos++] = 0u; response[pos++] = 113u; response[pos++] = 9u;
    } else {
        pos = append_a_answer(response, pos, 7u);
    }
    *response_length = pos;
    memcpy(response_source_ip, dns_server, 4u);
    if (test_mode == DNS_MODE_BAD_SOURCE) response_source_ip[3] = 99u;
    return true;
}

static void test_direct_a_and_cname(void) {
    uint8_t output[4];
    test_mode = DNS_MODE_A;
    assert(xa_dns_lookup("example.com", dns_server, output, 500u));
    assert(output[0] == 198u && output[1] == 51u && output[2] == 100u && output[3] == 7u);
    test_mode = DNS_MODE_CNAME;
    assert(xa_dns_lookup("example.com", dns_server, output, 500u));
    assert(output[0] == 203u && output[1] == 0u && output[2] == 113u && output[3] == 9u);
}

static void test_source_question_and_compression_validation(void) {
    uint8_t output[4];
    test_mode = DNS_MODE_BAD_SOURCE;
    assert(!xa_dns_lookup("example.com", dns_server, output, 500u));
    test_mode = DNS_MODE_BAD_QUESTION;
    assert(!xa_dns_lookup("example.com", dns_server, output, 500u));
    test_mode = DNS_MODE_BAD_POINTER;
    assert(!xa_dns_lookup("example.com", dns_server, output, 500u));
    assert(!xa_dns_lookup("bad..example", dns_server, output, 500u));
    assert(!xa_dns_lookup("label-that-is-far-too-long-because-we-keep-appending-characters-until-it-exceeds-sixty-three-characters.example", dns_server, output, 500u));
}

int main(void) {
    test_direct_a_and_cname();
    test_source_question_and_compression_validation();
    puts("DNS query/response source, question, compression and CNAME tests: PASS");
    return 0;
}
