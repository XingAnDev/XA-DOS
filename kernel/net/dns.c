#include "xa.h"
#include "xa_dns.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"

#define DNS_PACKET_MAX 512u
#define DNS_PORT 53u
#define DNS_CLIENT_PORT 53000u
#define DNS_MAX_ANSWERS 32u
#define DNS_MAX_CNAME_DEPTH 8u

static uint16_t dns_sequence = 0x5841u;

static void put16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}

static uint16_t get16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static char ascii_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c;
}

static bool valid_host_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '-';
}

static bool encode_name(const char *name, uint8_t *out, size_t capacity,
                        size_t *written) {
    if (name == NULL || out == NULL || written == NULL || name[0] == '\0') return false;
    size_t length = 0u;
    while (name[length] != '\0') {
        if (++length > 253u) return false;
    }

    size_t position = 0u;
    size_t label_start = 0u;
    for (size_t i = 0u; i <= length; ++i) {
        if (i != length && name[i] != '.') {
            if (!valid_host_char(name[i])) return false;
            continue;
        }
        size_t label_length = i - label_start;
        if (label_length == 0u || label_length > 63u ||
            position > capacity || label_length + 1u > capacity - position) return false;
        out[position++] = (uint8_t)label_length;
        for (size_t j = 0u; j < label_length; ++j) {
            out[position++] = (uint8_t)name[label_start + j];
        }
        label_start = i + 1u;
    }
    if (position >= capacity) return false;
    out[position++] = 0u;
    *written = position;
    return true;
}

/* Decode a DNS name, including compression pointers, into a bounded text name. */
static bool decode_name(const uint8_t *packet, size_t length, size_t *offset,
                        char *output, size_t output_capacity) {
    if (packet == NULL || offset == NULL || output == NULL || output_capacity == 0u ||
        *offset >= length) return false;

    size_t position = *offset;
    size_t resume = 0u;
    size_t output_length = 0u;
    size_t steps = 0u;
    bool jumped = false;
    bool first_label = true;

    while (position < length && steps++ < 128u) {
        uint8_t label = packet[position];
        if ((label & 0xC0u) == 0xC0u) {
            if (position + 1u >= length) return false;
            uint16_t pointer = (uint16_t)(((uint16_t)(label & 0x3Fu) << 8) |
                                           packet[position + 1u]);
            /* RFC 1035 compression pointers refer to an earlier occurrence. */
            if ((size_t)pointer >= position || (size_t)pointer >= length) return false;
            if (!jumped) {
                resume = position + 2u;
                jumped = true;
            }
            position = pointer;
            continue;
        }
        if ((label & 0xC0u) != 0u || label > 63u) return false;
        ++position;
        if (label == 0u) {
            output[output_length] = '\0';
            *offset = jumped ? resume : position;
            return true;
        }
        if ((size_t)label > length - position) return false;
        if (!first_label) {
            if (output_length + 1u >= output_capacity) return false;
            output[output_length++] = '.';
        }
        if ((size_t)label > output_capacity - output_length - 1u) return false;
        for (size_t i = 0u; i < label; ++i) {
            uint8_t ch = packet[position + i];
            if (ch < 0x21u || ch > 0x7Eu || ch == '.') return false;
            output[output_length++] = ascii_lower((char)ch);
        }
        position += label;
        first_label = false;
    }
    return false;
}

static bool name_equal_ci(const char *a, const char *b) {
    size_t i = 0u;
    if (a == NULL || b == NULL) return false;
    while (a[i] != '\0' && b[i] != '\0') {
        if (ascii_lower(a[i]) != ascii_lower(b[i])) return false;
        ++i;
    }
    return a[i] == '\0' && b[i] == '\0';
}

bool xa_dns_lookup(const char *name, const uint8_t server[4],
                   uint8_t address[4], uint32_t timeout_ms) {
    if (name == NULL || server == NULL || address == NULL || timeout_ms == 0u) return false;

    uint8_t interface_index = 0u;
    xa_netif_t iface;
    if (!xa_netif_get_by_name("eth0", &interface_index, &iface) ||
        !iface.up || !iface.has_ipv4) return false;

    uint8_t destination_mac[6];
    if (!xa_net_resolve_ipv4(interface_index, server, destination_mac,
                             timeout_ms / 2u + 1u)) return false;

    uint8_t query[DNS_PACKET_MAX];
    for (size_t i = 0u; i < sizeof(query); ++i) query[i] = 0u;
    dns_sequence = (uint16_t)(dns_sequence + 0x9E37u);
    uint16_t id = (uint16_t)(dns_sequence ^ (uint16_t)timer_get_ms());
    put16(query, id);
    put16(query + 2u, 0x0100u); /* recursion desired */
    put16(query + 4u, 1u);

    size_t encoded_length = 0u;
    if (!encode_name(name, query + 12u, sizeof(query) - 16u, &encoded_length)) return false;
    size_t query_length = 12u + encoded_length;
    put16(query + query_length, 1u);      /* A */
    put16(query + query_length + 2u, 1u); /* IN */
    query_length += 4u;

    uint8_t response[DNS_PACKET_MAX];
    uint8_t response_source[4];
    size_t response_length = 0u;
    if (!xa_net_udp_exchange(interface_index, iface.ipv4, server, destination_mac,
            DNS_CLIENT_PORT, DNS_PORT, query, query_length, response,
            sizeof(response), &response_length, response_source, timeout_ms)) return false;

    /* Do not accept a DNS packet merely because it guessed the transaction ID. */
    for (size_t i = 0u; i < 4u; ++i) if (response_source[i] != server[i]) return false;
    if (response_length < 12u || get16(response) != id) return false;

    uint16_t flags = get16(response + 2u);
    uint16_t questions = get16(response + 4u);
    uint16_t answers = get16(response + 6u);
    if ((flags & 0x8000u) == 0u || (flags & 0x7800u) != 0u ||
        (flags & 0x0200u) != 0u || (flags & 0x0070u) != 0u ||
        (flags & 0x000Fu) != 0u || questions != 1u ||
        answers == 0u || answers > DNS_MAX_ANSWERS) return false;

    char question_name[254];
    size_t position = 12u;
    if (!decode_name(response, response_length, &position,
                     question_name, sizeof(question_name)) ||
        !name_equal_ci(question_name, name) || position + 4u > response_length ||
        get16(response + position) != 1u || get16(response + position + 2u) != 1u) return false;
    position += 4u;

    uint16_t answer_offsets[DNS_MAX_ANSWERS];
    for (uint16_t i = 0u; i < answers; ++i) {
        if (position > UINT16_MAX) return false;
        answer_offsets[i] = (uint16_t)position;
        char owner[254];
        if (!decode_name(response, response_length, &position, owner, sizeof(owner)) ||
            position + 10u > response_length) return false;
        uint16_t data_length = get16(response + position + 8u);
        position += 10u;
        if ((size_t)data_length > response_length - position) return false;
        position += data_length;
    }

    char current_name[254];
    size_t current_len = 0u;
    while (name[current_len] != '\0' && current_len + 1u < sizeof(current_name)) {
        current_name[current_len] = ascii_lower(name[current_len]);
        ++current_len;
    }
    if (name[current_len] != '\0') return false;
    current_name[current_len] = '\0';

    /* Follow bounded CNAME chains contained in this response. */
    for (size_t depth = 0u; depth <= DNS_MAX_CNAME_DEPTH; ++depth) {
        bool followed_alias = false;
        for (uint16_t i = 0u; i < answers; ++i) {
            size_t rr_position = answer_offsets[i];
            char owner[254];
            if (!decode_name(response, response_length, &rr_position, owner, sizeof(owner)) ||
                rr_position + 10u > response_length) return false;
            uint16_t type = get16(response + rr_position);
            uint16_t klass = get16(response + rr_position + 2u);
            uint16_t data_length = get16(response + rr_position + 8u);
            size_t data_position = rr_position + 10u;
            size_t data_end = data_position + data_length;
            if (data_end > response_length) return false;
            if (klass != 1u || !name_equal_ci(owner, current_name)) continue;
            if (type == 1u && data_length == 4u) {
                for (size_t j = 0u; j < 4u; ++j) address[j] = response[data_position + j];
                return true;
            }
            if (type == 5u) { /* CNAME */
                size_t cname_position = data_position;
                char alias[254];
                if (!decode_name(response, data_end, &cname_position, alias, sizeof(alias)) ||
                    cname_position > data_end || cname_position != data_end ||
                    name_equal_ci(alias, current_name)) return false;
                size_t alias_length = 0u;
                while (alias[alias_length] != '\0' && alias_length + 1u < sizeof(current_name)) {
                    current_name[alias_length] = ascii_lower(alias[alias_length]);
                    ++alias_length;
                }
                if (alias[alias_length] != '\0') return false;
                current_name[alias_length] = '\0';
                followed_alias = true;
                break;
            }
        }
        if (!followed_alias) return false;
    }
    return false;
}
