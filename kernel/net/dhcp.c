#include "xa.h"
#include "xa_dhcp.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"

#define DHCP_FIXED_SIZE 240u
#define DHCP_MAX_PACKET 576u
#define DHCP_CLIENT_PORT 68u
#define DHCP_SERVER_PORT 67u
#define DHCP_MAGIC 0x63825363u

static uint8_t dns_server[4];
static bool dns_server_valid;
static uint32_t transaction_id;

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}
static uint32_t get32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | p[3];
}
static bool ip_zero(const uint8_t p[4]) {
    return (p[0] | p[1] | p[2] | p[3]) == 0u;
}
static bool ip_unicast(const uint8_t p[4]) {
    return p != NULL && p[0] != 0u && p[0] != 127u && p[0] < 224u &&
           !(p[0] == 255u && p[1] == 255u && p[2] == 255u && p[3] == 255u);
}
static bool mask_prefix(const uint8_t mask[4], uint8_t *prefix) {
    bool zero_seen = false;
    uint8_t bits = 0u;
    if (mask == NULL || prefix == NULL) return false;
    for (size_t i = 0u; i < 4u; ++i) {
        for (uint8_t bit = 0x80u; bit != 0u; bit >>= 1) {
            bool set = (mask[i] & bit) != 0u;
            if (zero_seen && set) return false;
            if (set) ++bits; else zero_seen = true;
        }
    }
    *prefix = bits;
    return true;
}
static bool same_ip(const uint8_t a[4], const uint8_t b[4]) {
    for (size_t i = 0u; i < 4u; ++i) if (a[i] != b[i]) return false;
    return true;
}
static bool ip_in_subnet(const uint8_t ip[4], const uint8_t address[4], const uint8_t mask[4]) {
    for (size_t i = 0u; i < 4u; ++i) {
        if ((ip[i] & mask[i]) != (address[i] & mask[i])) return false;
    }
    return true;
}

static size_t make_packet(uint8_t *packet, size_t capacity, uint8_t type,
                          const uint8_t mac[6], const uint8_t requested[4],
                          const uint8_t server[4]) {
    if (packet == NULL || mac == NULL || capacity < DHCP_FIXED_SIZE + 32u) return 0u;
    for (size_t i = 0u; i < DHCP_FIXED_SIZE; ++i) packet[i] = 0u;
    packet[0] = 1u; packet[1] = 1u; packet[2] = 6u;
    put32(packet + 4u, transaction_id);
    packet[10] = 0x80u; /* Broadcast: the client has no configured IPv4 address yet. */
    for (size_t i = 0u; i < 6u; ++i) packet[28u + i] = mac[i];
    put32(packet + 236u, DHCP_MAGIC);

    size_t p = DHCP_FIXED_SIZE;
    packet[p++] = 53u; packet[p++] = 1u; packet[p++] = type;
    if (type == 3u && requested != NULL) {
        packet[p++] = 50u; packet[p++] = 4u;
        for (size_t i = 0u; i < 4u; ++i) packet[p++] = requested[i];
    }
    if (type == 3u && server != NULL) {
        packet[p++] = 54u; packet[p++] = 4u;
        for (size_t i = 0u; i < 4u; ++i) packet[p++] = server[i];
    }
    packet[p++] = 55u; packet[p++] = 4u;
    packet[p++] = 1u; packet[p++] = 3u; packet[p++] = 6u; packet[p++] = 51u;
    packet[p++] = 61u; packet[p++] = 7u; packet[p++] = 1u;
    for (size_t i = 0u; i < 6u; ++i) packet[p++] = mac[i];
    packet[p++] = 255u;
    return p;
}

typedef struct {
    uint8_t type;
    uint8_t mask[4];
    uint8_t router[4];
    uint8_t dns[4];
    uint8_t server[4];
    uint32_t lease_seconds;
    bool has_mask, has_router, has_dns, has_server, has_lease;
} dhcp_options_t;

static bool parse_options(const uint8_t *p, size_t length, dhcp_options_t *out) {
    if (p == NULL || out == NULL) return false;
    for (size_t i = 0u; i < sizeof(*out); ++i) ((uint8_t *)out)[i] = 0u;
    size_t pos = 0u;
    bool ended = false;
    while (pos < length) {
        uint8_t code = p[pos++];
        if (code == 0u) continue; /* PAD */
        if (code == 255u) { ended = true; break; }
        if (pos >= length) return false;
        uint8_t n = p[pos++];
        if ((size_t)n > length - pos) return false;
        switch (code) {
            case 53u:
                if (n != 1u || out->type != 0u) return false;
                out->type = p[pos];
                break;
            case 1u:
                if (n != 4u || out->has_mask) return false;
                for (size_t i = 0u; i < 4u; ++i) out->mask[i] = p[pos + i];
                out->has_mask = true;
                break;
            case 3u:
                if (n < 4u || (n % 4u) != 0u || out->has_router) return false;
                for (size_t i = 0u; i < 4u; ++i) out->router[i] = p[pos + i];
                out->has_router = true;
                break;
            case 6u:
                if (n < 4u || (n % 4u) != 0u || out->has_dns) return false;
                for (size_t i = 0u; i < 4u; ++i) out->dns[i] = p[pos + i];
                out->has_dns = true;
                break;
            case 51u:
                if (n != 4u || out->has_lease) return false;
                out->lease_seconds = get32(p + pos);
                out->has_lease = true;
                break;
            case 54u:
                if (n != 4u || out->has_server) return false;
                for (size_t i = 0u; i < 4u; ++i) out->server[i] = p[pos + i];
                out->has_server = true;
                break;
            default:
                break;
        }
        pos += n;
    }
    return ended && out->type != 0u;
}

static bool parse_reply(const uint8_t *packet, size_t length, const uint8_t mac[6],
                        uint8_t expected_type, uint8_t offered[4],
                        dhcp_options_t *options) {
    if (packet == NULL || mac == NULL || offered == NULL || options == NULL ||
        length < DHCP_FIXED_SIZE || packet[0] != 2u || packet[1] != 1u ||
        packet[2] != 6u || get32(packet + 4u) != transaction_id ||
        get32(packet + 236u) != DHCP_MAGIC) return false;
    for (size_t i = 0u; i < 6u; ++i) if (packet[28u + i] != mac[i]) return false;
    if (!parse_options(packet + DHCP_FIXED_SIZE, length - DHCP_FIXED_SIZE, options) ||
        options->type != expected_type || !options->has_server ||
        !ip_unicast(options->server)) return false;
    for (size_t i = 0u; i < 4u; ++i) offered[i] = packet[16u + i];
    return ip_unicast(offered);
}

bool xa_dhcp_configure(uint8_t interface_index, uint32_t timeout_ms) {
    xa_netif_t iface;
    if (timeout_ms == 0u || !xa_netif_get(interface_index, &iface) ||
        !iface.up || iface.name[0] == 'l') return false;

    transaction_id = (uint32_t)(timer_get_ms() ^ 0x58414436u);
    for (size_t i = 0u; i < 6u; ++i) transaction_id = (transaction_id * 16777619u) ^ iface.mac[i];
    if (transaction_id == 0u) transaction_id = 0x58414436u;
    dns_server_valid = false;

    const uint8_t zero_ip[4] = {0u, 0u, 0u, 0u};
    const uint8_t broadcast_ip[4] = {255u, 255u, 255u, 255u};
    const uint8_t broadcast_mac[6] = {255u, 255u, 255u, 255u, 255u, 255u};
    uint8_t request[DHCP_MAX_PACKET], response[DHCP_MAX_PACKET];
    uint8_t server_ip[4], offered[4], selected_server[4];
    size_t request_length = make_packet(request, sizeof(request), 1u, iface.mac, NULL, NULL);
    size_t response_length = 0u;
    dhcp_options_t options;

    if (request_length == 0u ||
        !xa_net_udp_exchange(interface_index, zero_ip, broadcast_ip, broadcast_mac,
            DHCP_CLIENT_PORT, DHCP_SERVER_PORT, request, request_length, response,
            sizeof(response), &response_length, server_ip, timeout_ms) ||
        !parse_reply(response, response_length, iface.mac, 2u, offered, &options)) return false;
    for (size_t i = 0u; i < 4u; ++i) selected_server[i] = options.server[i];

    request_length = make_packet(request, sizeof(request), 3u, iface.mac, offered, selected_server);
    response_length = 0u;
    if (request_length == 0u ||
        !xa_net_udp_exchange(interface_index, zero_ip, broadcast_ip, broadcast_mac,
            DHCP_CLIENT_PORT, DHCP_SERVER_PORT, request, request_length, response,
            sizeof(response), &response_length, server_ip, timeout_ms) ||
        !parse_reply(response, response_length, iface.mac, 5u, offered, &options) ||
        !options.has_mask || !same_ip(options.server, selected_server)) return false;

    uint8_t prefix = 0u;
    if (!mask_prefix(options.mask, &prefix)) return false;
    uint8_t router[4] = {0u, 0u, 0u, 0u};
    if (options.has_router) {
        for (size_t i = 0u; i < 4u; ++i) router[i] = options.router[i];
        if (!ip_unicast(router) || !ip_in_subnet(router, offered, options.mask)) return false;
    }
    if (options.has_dns && !ip_unicast(options.dns)) return false;

    uint8_t network[4];
    for (size_t i = 0u; i < 4u; ++i) network[i] = (uint8_t)(offered[i] & options.mask[i]);
    if (!xa_netif_clear_ipv4(interface_index) ||
        !xa_netif_set_ipv4(interface_index, offered, options.mask, router)) return false;

    xa_net_route_t connected = {{0u,0u,0u,0u}, {0u,0u,0u,0u},
                                {0u,0u,0u,0u}, prefix, interface_index, 0u};
    for (size_t i = 0u; i < 4u; ++i) {
        connected.destination[i] = network[i];
        connected.netmask[i] = options.mask[i];
    }
    if (!xa_net_route_add(&connected)) {
        (void)xa_netif_clear_ipv4(interface_index);
        return false;
    }
    if (!ip_zero(router)) {
        xa_net_route_t default_route = {{0u,0u,0u,0u}, {0u,0u,0u,0u},
                                        {0u,0u,0u,0u}, 0u, interface_index, 100u};
        for (size_t i = 0u; i < 4u; ++i) default_route.gateway[i] = router[i];
        if (!xa_net_route_add(&default_route)) {
            (void)xa_netif_clear_ipv4(interface_index);
            return false;
        }
    }
    if (options.has_dns) {
        for (size_t i = 0u; i < 4u; ++i) dns_server[i] = options.dns[i];
        dns_server_valid = true;
    }
    return true;
}

bool xa_dhcp_get_dns(uint8_t address[4]) {
    if (!dns_server_valid || address == NULL) return false;
    for (size_t i = 0u; i < 4u; ++i) address[i] = dns_server[i];
    return true;
}
