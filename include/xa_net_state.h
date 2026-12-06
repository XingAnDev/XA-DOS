#ifndef XA_NET_STATE_H
#define XA_NET_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define XA_NETIF_MAX 4u
#define XA_NET_ROUTE_MAX 16u
#define XA_NET_ARP_MAX 16u
#define XA_NETIF_NAME_MAX 8u

typedef struct {
    bool used;
    bool up;
    bool has_ipv4;
    char name[XA_NETIF_NAME_MAX];
    uint8_t mac[6];
    uint8_t ipv4[4];
    uint8_t netmask[4];
    uint8_t gateway[4];
    uint16_t mtu;
    uint64_t rx_packets;
    uint64_t tx_packets;
    uint64_t rx_dropped;
    uint64_t tx_dropped;
} xa_netif_t;

typedef struct {
    uint8_t destination[4];
    uint8_t netmask[4];
    uint8_t gateway[4]; /* 0.0.0.0 means directly connected */
    uint8_t prefix_length;
    uint8_t interface_index;
    uint16_t metric;
} xa_net_route_t;

void xa_net_state_init(void);
int xa_netif_register(const char *name, const uint8_t mac[6], uint16_t mtu);
bool xa_netif_set_up(uint8_t index, bool up);
bool xa_netif_set_ipv4(uint8_t index, const uint8_t address[4],
                       const uint8_t netmask[4], const uint8_t gateway[4]);
bool xa_netif_clear_ipv4(uint8_t index);
void xa_netif_account_rx(uint8_t index);
void xa_netif_account_tx(uint8_t index);
bool xa_netif_get(uint8_t index, xa_netif_t *out);
bool xa_netif_get_by_name(const char *name, uint8_t *index_out, xa_netif_t *out);
size_t xa_netif_count(void);

bool xa_net_route_add(const xa_net_route_t *route);
bool xa_net_route_remove(const uint8_t destination[4], const uint8_t netmask[4],
                         uint8_t interface_index);
bool xa_net_route_lookup(const uint8_t destination[4], xa_net_route_t *out,
                         uint8_t *next_hop);
size_t xa_net_route_count(void);
bool xa_net_route_get(size_t index, xa_net_route_t *out);

bool xa_net_arp_update(const uint8_t ipv4[4], const uint8_t mac[6],
                       uint64_t now_ms, uint64_t lifetime_ms);
bool xa_net_arp_lookup(const uint8_t ipv4[4], uint64_t now_ms, uint8_t mac_out[6]);
void xa_net_arp_expire(uint64_t now_ms);
size_t xa_net_arp_count(uint64_t now_ms);

#endif
