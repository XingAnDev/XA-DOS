#include "xa_net_state.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_interfaces(void) {
    xa_net_state_init();
    const uint8_t mac0[6] = {2, 0, 0, 0, 0, 1};
    const uint8_t mac1[6] = {2, 0, 0, 0, 0, 2};
    int eth0 = xa_netif_register("eth0", mac0, 1500);
    assert(eth0 == 0);
    assert(xa_netif_register("eth0", mac0, 1500) == -1);
    assert(xa_netif_register("bad/name", mac1, 1500) == -1);
    assert(xa_netif_register("eth1", mac1, 500) == -1);
    assert(xa_netif_count() == 1);
    const uint8_t ip[4] = {192, 0, 2, 10};
    const uint8_t mask[4] = {255, 255, 255, 0};
    const uint8_t gateway[4] = {192, 0, 2, 1};
    const uint8_t bad_mask[4] = {255, 0, 255, 0};
    const uint8_t bad_gateway[4] = {192, 0, 3, 1};
    assert(!xa_netif_set_ipv4((uint8_t)eth0, ip, bad_mask, gateway));
    assert(!xa_netif_set_ipv4((uint8_t)eth0, ip, mask, bad_gateway));
    assert(xa_netif_set_ipv4((uint8_t)eth0, ip, mask, gateway));
    assert(xa_netif_set_up((uint8_t)eth0, true));
    xa_netif_t copy;
    assert(xa_netif_get((uint8_t)eth0, &copy));
    assert(copy.up && copy.has_ipv4 && copy.mtu == 1500 && copy.ipv4[3] == 10);
}

static void test_routes_longest_prefix_and_metrics(void) {
    const uint8_t mac[6] = {2, 1, 2, 3, 4, 5};
    int idx = xa_netif_register("eth0", mac, 1500);
    const uint8_t ip[4] = {10, 1, 2, 3};
    const uint8_t mask[4] = {255, 255, 255, 0};
    const uint8_t gw[4] = {10, 1, 2, 1};
    assert(idx == 0 && xa_netif_set_ipv4(0, ip, mask, gw));
    assert(xa_netif_set_up(0, true));

    xa_net_route_t def = {{0,0,0,0}, {0,0,0,0}, {10,1,2,1}, 0, 0, 100};
    xa_net_route_t local = {{10,1,2,0}, {255,255,255,0}, {0,0,0,0}, 24, 0, 20};
    assert(xa_net_route_add(&def));
    assert(xa_net_route_add(&local));
    const uint8_t remote[4] = {8, 8, 8, 8};
    const uint8_t near[4] = {10, 1, 2, 99};
    uint8_t next_hop[4];
    xa_net_route_t selected;
    assert(xa_net_route_lookup(remote, &selected, next_hop));
    assert(selected.prefix_length == 0 && next_hop[0] == 10 && next_hop[3] == 1);
    assert(xa_net_route_lookup(near, &selected, next_hop));
    assert(selected.prefix_length == 24 && next_hop[0] == 10 && next_hop[3] == 99);
    assert(xa_net_route_count() == 2);
    assert(xa_net_route_remove(local.destination, local.netmask, 0));
    assert(xa_net_route_count() == 1);
    assert(xa_netif_set_up(0, false));
    assert(!xa_net_route_lookup(remote, &selected, next_hop));
}

static void test_arp_cache_expiry_and_validation(void) {
    xa_net_state_init();
    const uint8_t ip[4] = {192, 0, 2, 2};
    const uint8_t mac[6] = {2, 0, 0, 0, 0, 2};
    const uint8_t bad_mac[6] = {1, 0, 0, 0, 0, 2};
    uint8_t output[6];
    assert(!xa_net_arp_update(ip, bad_mac, 100, 1000));
    assert(xa_net_arp_update(ip, mac, 100, 1000));
    assert(xa_net_arp_count(500) == 1);
    assert(xa_net_arp_lookup(ip, 500, output));
    for (size_t i = 0; i < 6; ++i) assert(output[i] == mac[i]);
    assert(!xa_net_arp_lookup(ip, 1100, output));
    assert(xa_net_arp_count(1100) == 0);
}

int main(void) {
    xa_net_state_init();
    test_interfaces();
    xa_net_state_init();
    test_routes_longest_prefix_and_metrics();
    test_arp_cache_expiry_and_validation();
    puts("net_state_test: PASS");
    return 0;
}
