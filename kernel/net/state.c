#include "xa_net_state.h"

static xa_netif_t interfaces[XA_NETIF_MAX];
static xa_net_route_t routes[XA_NET_ROUTE_MAX];
static bool route_used[XA_NET_ROUTE_MAX];

typedef struct {
    bool used;
    uint8_t ipv4[4];
    uint8_t mac[6];
    uint64_t expires_at_ms;
} arp_entry_t;

static arp_entry_t arp_cache[XA_NET_ARP_MAX];

static bool bytes_zero(const uint8_t *bytes, size_t count) {
    uint8_t value = 0u;
    for (size_t i = 0; i < count; ++i) value |= bytes[i];
    return value == 0u;
}

static bool ip_is_unicast(const uint8_t ip[4]) {
    return ip != NULL && ip[0] != 0u && ip[0] != 127u && ip[0] < 224u &&
           !(ip[0] == 255u && ip[1] == 255u && ip[2] == 255u && ip[3] == 255u);
}

static bool mac_is_unicast(const uint8_t mac[6]) {
    return mac != NULL && !bytes_zero(mac, 6u) && (mac[0] & 1u) == 0u;
}

static bool mask_prefix(const uint8_t mask[4], uint8_t *prefix) {
    if (mask == NULL || prefix == NULL) return false;
    bool saw_zero = false;
    uint8_t bits = 0u;
    for (size_t i = 0; i < 4u; ++i) {
        for (uint8_t bit = 0x80u; bit != 0u; bit >>= 1) {
            bool set = (mask[i] & bit) != 0u;
            if (saw_zero && set) return false;
            if (set) ++bits;
            else saw_zero = true;
        }
    }
    *prefix = bits;
    return true;
}

static bool ip_equal(const uint8_t a[4], const uint8_t b[4]) {
    for (size_t i = 0; i < 4u; ++i) if (a[i] != b[i]) return false;
    return true;
}

static bool ip_matches(const uint8_t address[4], const uint8_t network[4],
                       const uint8_t mask[4]) {
    for (size_t i = 0; i < 4u; ++i) {
        if ((address[i] & mask[i]) != (network[i] & mask[i])) return false;
    }
    return true;
}

static bool valid_name(const char *name, size_t *length_out) {
    if (name == NULL || length_out == NULL || name[0] == '\0') return false;
    size_t length = 0u;
    while (length < XA_NETIF_NAME_MAX && name[length] != '\0') {
        char c = name[length];
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.';
        if (!ok) return false;
        ++length;
    }
    if (length == 0u || length >= XA_NETIF_NAME_MAX || name[length] != '\0') return false;
    *length_out = length;
    return true;
}

void xa_net_state_init(void) {
    for (size_t i = 0; i < XA_NETIF_MAX; ++i) {
        for (size_t j = 0; j < sizeof(interfaces[i]); ++j) ((uint8_t *)&interfaces[i])[j] = 0u;
    }
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) {
        route_used[i] = false;
        for (size_t j = 0; j < sizeof(routes[i]); ++j) ((uint8_t *)&routes[i])[j] = 0u;
    }
    for (size_t i = 0; i < XA_NET_ARP_MAX; ++i) {
        arp_cache[i].used = false;
        arp_cache[i].expires_at_ms = 0u;
        for (size_t j = 0; j < 4u; ++j) arp_cache[i].ipv4[j] = 0u;
        for (size_t j = 0; j < 6u; ++j) arp_cache[i].mac[j] = 0u;
    }
}

int xa_netif_register(const char *name, const uint8_t mac[6], uint16_t mtu) {
    size_t length = 0u;
    if (!valid_name(name, &length) || !mac_is_unicast(mac) || mtu < 576u || mtu > 1500u) return -1;
    size_t free_index = XA_NETIF_MAX;
    for (size_t i = 0; i < XA_NETIF_MAX; ++i) {
        if (interfaces[i].used) {
            size_t j = 0u;
            while (j < XA_NETIF_NAME_MAX && interfaces[i].name[j] != '\0' &&
                   interfaces[i].name[j] == name[j]) ++j;
            if (j == length && j < XA_NETIF_NAME_MAX &&
                interfaces[i].name[j] == '\0' && name[j] == '\0') return -1;
        } else if (free_index == XA_NETIF_MAX) {
            free_index = i;
        }
    }
    if (free_index == XA_NETIF_MAX) return -1;
    xa_netif_t *iface = &interfaces[free_index];
    for (size_t i = 0; i < sizeof(*iface); ++i) ((uint8_t *)iface)[i] = 0u;
    for (size_t i = 0; i < length; ++i) iface->name[i] = name[i];
    iface->name[length] = '\0';
    for (size_t i = 0; i < 6u; ++i) iface->mac[i] = mac[i];
    iface->mtu = mtu;
    iface->used = true;
    return (int)free_index;
}

bool xa_netif_set_up(uint8_t index, bool up) {
    if (index >= XA_NETIF_MAX || !interfaces[index].used) return false;
    interfaces[index].up = up;
    return true;
}

static void remove_interface_routes(uint8_t index) {
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) {
        if (route_used[i] && routes[i].interface_index == index) {
            route_used[i] = false;
            for (size_t j = 0; j < sizeof(routes[i]); ++j) ((uint8_t *)&routes[i])[j] = 0u;
        }
    }
}

bool xa_netif_clear_ipv4(uint8_t index) {
    if (index >= XA_NETIF_MAX || !interfaces[index].used) return false;
    xa_netif_t *iface = &interfaces[index];
    iface->has_ipv4 = false;
    for (size_t i = 0; i < 4u; ++i) {
        iface->ipv4[i] = 0u; iface->netmask[i] = 0u; iface->gateway[i] = 0u;
    }
    remove_interface_routes(index);
    return true;
}

void xa_netif_account_rx(uint8_t index) {
    if (index < XA_NETIF_MAX && interfaces[index].used && interfaces[index].rx_packets != UINT64_MAX)
        ++interfaces[index].rx_packets;
}

void xa_netif_account_tx(uint8_t index) {
    if (index < XA_NETIF_MAX && interfaces[index].used && interfaces[index].tx_packets != UINT64_MAX)
        ++interfaces[index].tx_packets;
}

bool xa_netif_set_ipv4(uint8_t index, const uint8_t address[4],
                       const uint8_t netmask[4], const uint8_t gateway[4]) {
    if (index >= XA_NETIF_MAX || !interfaces[index].used || address == NULL ||
        netmask == NULL || gateway == NULL) return false;
    uint8_t prefix = 0u;
    if (!mask_prefix(netmask, &prefix)) return false;
    if (!ip_is_unicast(address) && !(interfaces[index].name[0] == 'l' && interfaces[index].name[1] == 'o' && address[0] == 127u)) return false;
    if (!bytes_zero(gateway, 4u) &&
        (!ip_is_unicast(gateway) || !ip_matches(gateway, address, netmask))) return false;
    (void)prefix;
    xa_netif_t *iface = &interfaces[index];
    bool changed = !iface->has_ipv4;
    for (size_t i = 0; i < 4u; ++i) {
        if (iface->ipv4[i] != address[i] || iface->netmask[i] != netmask[i] ||
            iface->gateway[i] != gateway[i]) changed = true;
    }
    if (changed) remove_interface_routes(index);
    for (size_t i = 0; i < 4u; ++i) {
        iface->ipv4[i] = address[i];
        iface->netmask[i] = netmask[i];
        iface->gateway[i] = gateway[i];
    }
    iface->has_ipv4 = true;
    return true;
}

bool xa_netif_get(uint8_t index, xa_netif_t *out) {
    if (index >= XA_NETIF_MAX || out == NULL || !interfaces[index].used) return false;
    *out = interfaces[index];
    return true;
}

bool xa_netif_get_by_name(const char *name, uint8_t *index_out, xa_netif_t *out) {
    if (name == NULL) return false;
    for (uint8_t i = 0; i < XA_NETIF_MAX; ++i) {
        if (!interfaces[i].used) continue;
        size_t j = 0u;
        while (j < XA_NETIF_NAME_MAX && interfaces[i].name[j] == name[j] && name[j] != '\0') ++j;
        if (j < XA_NETIF_NAME_MAX && interfaces[i].name[j] == '\0' && name[j] == '\0') {
            if (index_out != NULL) *index_out = i;
            if (out != NULL) *out = interfaces[i];
            return true;
        }
    }
    return false;
}

size_t xa_netif_count(void) {
    size_t count = 0u;
    for (size_t i = 0; i < XA_NETIF_MAX; ++i) if (interfaces[i].used) ++count;
    return count;
}

bool xa_net_route_add(const xa_net_route_t *route) {
    if (route == NULL || route->interface_index >= XA_NETIF_MAX ||
        !interfaces[route->interface_index].used) return false;
    uint8_t prefix = 0u;
    if (!mask_prefix(route->netmask, &prefix) || prefix != route->prefix_length ||
        !interfaces[route->interface_index].has_ipv4) return false;
    for (size_t i = 0; i < 4u; ++i) {
        if ((route->destination[i] & route->netmask[i]) != route->destination[i]) return false;
    }
    bool gateway_zero = bytes_zero(route->gateway, 4u);
    if (!gateway_zero) {
        const xa_netif_t *iface = &interfaces[route->interface_index];
        if (!iface->has_ipv4 || !ip_is_unicast(route->gateway) ||
            !ip_matches(route->gateway, iface->ipv4, iface->netmask)) return false;
    }
    size_t free_index = XA_NET_ROUTE_MAX;
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) {
        if (route_used[i]) {
            const xa_net_route_t *old = &routes[i];
            if (old->interface_index == route->interface_index &&
                ip_equal(old->destination, route->destination) &&
                ip_equal(old->netmask, route->netmask)) {
                routes[i] = *route;
                return true;
            }
        } else if (free_index == XA_NET_ROUTE_MAX) {
            free_index = i;
        }
    }
    if (free_index == XA_NET_ROUTE_MAX) return false;
    routes[free_index] = *route;
    route_used[free_index] = true;
    return true;
}

bool xa_net_route_remove(const uint8_t destination[4], const uint8_t netmask[4],
                         uint8_t interface_index) {
    if (destination == NULL || netmask == NULL) return false;
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) {
        if (!route_used[i]) continue;
        if (routes[i].interface_index == interface_index &&
            ip_equal(routes[i].destination, destination) && ip_equal(routes[i].netmask, netmask)) {
            route_used[i] = false;
            return true;
        }
    }
    return false;
}

bool xa_net_route_lookup(const uint8_t destination[4], xa_net_route_t *out,
                         uint8_t *next_hop) {
    if (destination == NULL || out == NULL || next_hop == NULL) return false;
    size_t best = XA_NET_ROUTE_MAX;
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) {
        if (!route_used[i]) continue;
        const xa_net_route_t *route = &routes[i];
        if (!interfaces[route->interface_index].up ||
            !ip_matches(destination, route->destination, route->netmask)) continue;
        if (best == XA_NET_ROUTE_MAX || route->prefix_length > routes[best].prefix_length ||
            (route->prefix_length == routes[best].prefix_length && route->metric < routes[best].metric)) {
            best = i;
        }
    }
    if (best == XA_NET_ROUTE_MAX) return false;
    *out = routes[best];
    for (size_t i = 0; i < 4u; ++i) {
        next_hop[i] = bytes_zero(routes[best].gateway, 4u) ? destination[i] : routes[best].gateway[i];
    }
    return true;
}

bool xa_net_route_get(size_t index, xa_net_route_t *out) {
    if (out == NULL) return false;
    size_t current = 0u;
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) {
        if (!route_used[i]) continue;
        if (current++ == index) { *out = routes[i]; return true; }
    }
    return false;
}

size_t xa_net_route_count(void) {
    size_t count = 0u;
    for (size_t i = 0; i < XA_NET_ROUTE_MAX; ++i) if (route_used[i]) ++count;
    return count;
}

bool xa_net_arp_update(const uint8_t ipv4[4], const uint8_t mac[6],
                       uint64_t now_ms, uint64_t lifetime_ms) {
    if (!ip_is_unicast(ipv4) || !mac_is_unicast(mac) || lifetime_ms == 0u) return false;
    size_t slot = XA_NET_ARP_MAX;
    for (size_t i = 0; i < XA_NET_ARP_MAX; ++i) {
        if (arp_cache[i].used && ip_equal(arp_cache[i].ipv4, ipv4)) { slot = i; break; }
        if ((!arp_cache[i].used || now_ms >= arp_cache[i].expires_at_ms) && slot == XA_NET_ARP_MAX) slot = i;
    }
    if (slot == XA_NET_ARP_MAX) return false;
    arp_cache[slot].used = true;
    for (size_t i = 0; i < 4u; ++i) arp_cache[slot].ipv4[i] = ipv4[i];
    for (size_t i = 0; i < 6u; ++i) arp_cache[slot].mac[i] = mac[i];
    arp_cache[slot].expires_at_ms = lifetime_ms > UINT64_MAX - now_ms ? UINT64_MAX : now_ms + lifetime_ms;
    return true;
}

bool xa_net_arp_lookup(const uint8_t ipv4[4], uint64_t now_ms, uint8_t mac_out[6]) {
    if (ipv4 == NULL || mac_out == NULL) return false;
    for (size_t i = 0; i < XA_NET_ARP_MAX; ++i) {
        if (!arp_cache[i].used || !ip_equal(arp_cache[i].ipv4, ipv4)) continue;
        if (now_ms >= arp_cache[i].expires_at_ms) {
            arp_cache[i].used = false;
            return false;
        }
        for (size_t j = 0; j < 6u; ++j) mac_out[j] = arp_cache[i].mac[j];
        return true;
    }
    return false;
}

void xa_net_arp_expire(uint64_t now_ms) {
    for (size_t i = 0; i < XA_NET_ARP_MAX; ++i) {
        if (arp_cache[i].used && now_ms >= arp_cache[i].expires_at_ms) arp_cache[i].used = false;
    }
}

size_t xa_net_arp_count(uint64_t now_ms) {
    xa_net_arp_expire(now_ms);
    size_t count = 0u;
    for (size_t i = 0; i < XA_NET_ARP_MAX; ++i) if (arp_cache[i].used) ++count;
    return count;
}
