#include "xa.h"
#include "xa_dhcp.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static xa_netif_t mock_interface;
static xa_net_route_t mock_routes[XA_NET_ROUTE_MAX];
static size_t mock_route_count;
static uint64_t fake_time;
static unsigned exchange_count;
static int test_mode; /* 0 success, 1 ACK from a different server, 2 invalid subnet mask */
static const uint8_t server_id[4] = {192u, 0u, 2u, 1u};
static const uint8_t leased_ip[4] = {192u, 0u, 2u, 100u};
static const uint8_t router_ip[4] = {192u, 0u, 2u, 1u};
static const uint8_t dns_ip[4] = {192u, 0u, 2u, 53u};
static const uint8_t client_mac[6] = {2u, 0u, 0u, 0u, 0u, 10u};

uint64_t timer_get_ms(void) { return fake_time++; }

bool xa_netif_get(uint8_t index, xa_netif_t *out) {
    if (index != 0u || out == NULL || !mock_interface.used) return false;
    *out = mock_interface;
    return true;
}

bool xa_netif_clear_ipv4(uint8_t index) {
    if (index != 0u || !mock_interface.used) return false;
    mock_interface.has_ipv4 = false;
    memset(mock_interface.ipv4, 0, sizeof(mock_interface.ipv4));
    memset(mock_interface.netmask, 0, sizeof(mock_interface.netmask));
    memset(mock_interface.gateway, 0, sizeof(mock_interface.gateway));
    mock_route_count = 0u;
    return true;
}

bool xa_netif_set_ipv4(uint8_t index, const uint8_t address[4],
                       const uint8_t netmask[4], const uint8_t gateway[4]) {
    if (index != 0u || address == NULL || netmask == NULL || gateway == NULL) return false;
    mock_interface.has_ipv4 = true;
    memcpy(mock_interface.ipv4, address, 4u);
    memcpy(mock_interface.netmask, netmask, 4u);
    memcpy(mock_interface.gateway, gateway, 4u);
    return true;
}

bool xa_net_route_add(const xa_net_route_t *route) {
    if (route == NULL || !mock_interface.has_ipv4 || mock_route_count >= XA_NET_ROUTE_MAX) return false;
    mock_routes[mock_route_count++] = *route;
    return true;
}

static void put32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)(value >> 24); p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8); p[3] = (uint8_t)value;
}
static void append_option(uint8_t *p, size_t *pos, uint8_t code,
                          const uint8_t *data, uint8_t length) {
    p[(*pos)++] = code; p[(*pos)++] = length;
    memcpy(p + *pos, data, length); *pos += length;
}

bool xa_net_udp_exchange(uint8_t interface_index, const uint8_t source_ip[4],
                         const uint8_t destination_ip[4], const uint8_t destination_mac[6],
                         uint16_t source_port, uint16_t destination_port,
                         const void *payload, size_t payload_length,
                         uint8_t *response, size_t response_capacity,
                         size_t *response_length, uint8_t response_source_ip[4],
                         uint32_t timeout_ms) {
    (void)destination_mac; (void)timeout_ms;
    if (interface_index != 0u || source_ip == NULL || destination_ip == NULL ||
        source_port != 68u || destination_port != 67u || payload == NULL ||
        payload_length < 243u || response == NULL || response_length == NULL ||
        response_source_ip == NULL || response_capacity < 280u) return false;
    const uint8_t *request = (const uint8_t *)payload;
    uint8_t message_type = request[242u];
    assert(request[240u] == 53u && request[241u] == 1u);
    if (exchange_count == 0u) assert(message_type == 1u);
    else assert(message_type == 3u);

    memset(response, 0, response_capacity);
    response[0] = 2u; response[1] = 1u; response[2] = 6u;
    memcpy(response + 4u, request + 4u, 4u);
    memcpy(response + 16u, leased_ip, 4u);
    memcpy(response + 28u, client_mac, 6u);
    put32(response + 236u, 0x63825363u);
    size_t pos = 240u;
    uint8_t type = exchange_count == 0u ? 2u : 5u;
    response[pos++] = 53u; response[pos++] = 1u; response[pos++] = type;
    const uint8_t mask_good[4] = {255u, 255u, 255u, 0u};
    const uint8_t mask_bad[4] = {255u, 0u, 255u, 0u};
    append_option(response, &pos, 1u, test_mode == 2 && exchange_count != 0u ? mask_bad : mask_good, 4u);
    append_option(response, &pos, 3u, router_ip, 4u);
    append_option(response, &pos, 6u, dns_ip, 4u);
    const uint8_t other_server[4] = {192u, 0u, 2u, 2u};
    const uint8_t *selected_server = (test_mode == 1 && exchange_count != 0u) ? other_server : server_id;
    append_option(response, &pos, 54u, selected_server, 4u);
    response[pos++] = 255u;
    *response_length = pos;
    memcpy(response_source_ip, selected_server, 4u);
    ++exchange_count;
    return true;
}

static void reset_case(int mode) {
    memset(&mock_interface, 0, sizeof(mock_interface));
    mock_interface.used = true; mock_interface.up = true;
    memcpy(mock_interface.name, "eth0", 5u);
    memcpy(mock_interface.mac, client_mac, sizeof(client_mac));
    mock_interface.mtu = 1500u;
    mock_route_count = 0u; exchange_count = 0u; test_mode = mode; fake_time = 100u;
}

static void test_successful_dora_and_route_dns_setup(void) {
    reset_case(0);
    assert(xa_dhcp_configure(0u, 500u));
    assert(exchange_count == 2u && mock_interface.has_ipv4);
    assert(memcmp(mock_interface.ipv4, leased_ip, 4u) == 0);
    assert(memcmp(mock_interface.netmask, "\xFF\xFF\xFF\x00", 4u) == 0);
    assert(memcmp(mock_interface.gateway, router_ip, 4u) == 0);
    assert(mock_route_count == 2u);
    uint8_t dns[4];
    assert(xa_dhcp_get_dns(dns) && memcmp(dns, dns_ip, 4u) == 0);
}

static void test_reject_changed_server_and_bad_mask(void) {
    reset_case(1);
    assert(!xa_dhcp_configure(0u, 500u));
    assert(!mock_interface.has_ipv4 && mock_route_count == 0u);
    uint8_t dns[4]; assert(!xa_dhcp_get_dns(dns));

    reset_case(2);
    assert(!xa_dhcp_configure(0u, 500u));
    assert(!mock_interface.has_ipv4 && mock_route_count == 0u);
}

int main(void) {
    test_successful_dora_and_route_dns_setup();
    test_reject_changed_server_and_bad_mask();
    puts("DHCP DORA, server identity, subnet validation and route setup tests: PASS");
    return 0;
}
