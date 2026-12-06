#ifndef XA_NET_STACK_H
#define XA_NET_STACK_H

#include "xa_net_state.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void xa_net_init(void);
bool xa_net_start(void);
const char *xa_net_driver_name(void);
bool xa_net_driver_is_dma_quarantined(void);
bool xa_net_driver_link_up(void);
void xa_net_stop(void);
void xa_net_show_interfaces(void);
void xa_net_show_routes(void);
bool xa_net_ping_ipv4(const uint8_t destination[4], uint32_t timeout_ms,
                      uint32_t *elapsed_ms);
bool xa_net_tcp_exchange(const uint8_t destination_ip[4], uint16_t destination_port,
                         const void *request, size_t request_length,
                         uint8_t *response, size_t response_capacity,
                         size_t *response_length, uint32_t timeout_ms);
bool xa_net_udp_exchange(uint8_t interface_index,
                         const uint8_t source_ip[4],
                         const uint8_t destination_ip[4],
                         const uint8_t destination_mac[6],
                         uint16_t source_port, uint16_t destination_port,
                         const void *payload, size_t payload_length,
                         uint8_t *response, size_t response_capacity,
                         size_t *response_length, uint8_t response_source_ip[4],
                         uint32_t timeout_ms);
bool xa_net_resolve_ipv4(uint8_t interface_index, const uint8_t address[4],
                         uint8_t mac_out[6], uint32_t timeout_ms);
bool xa_net_is_interface_up(uint8_t index);

#endif
