#ifndef XA_NET_H
#define XA_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Bounded, allocation-free packet inspection/building primitives. */
#define XA_NET_ETH_ADDR_LEN 6u
#define XA_NET_IPV4_ADDR_LEN 4u
#define XA_NET_ETH_HEADER_LEN 14u
#define XA_NET_IPV4_MIN_HEADER_LEN 20u
#define XA_NET_ICMP_HEADER_LEN 8u
#define XA_NET_UDP_HEADER_LEN 8u
#define XA_NET_TCP_MIN_HEADER_LEN 20u
#define XA_NET_TCP_FLAG_FIN 0x01u
#define XA_NET_TCP_FLAG_SYN 0x02u
#define XA_NET_TCP_FLAG_RST 0x04u
#define XA_NET_TCP_FLAG_PSH 0x08u
#define XA_NET_TCP_FLAG_ACK 0x10u
#define XA_NET_MAX_FRAME_SIZE 1518u

typedef enum {
    XA_NET_OK = 0,
    XA_NET_INVALID_ARGUMENT,
    XA_NET_TRUNCATED,
    XA_NET_MALFORMED,
    XA_NET_BAD_CHECKSUM,
    XA_NET_UNSUPPORTED,
    XA_NET_NO_SPACE
} xa_net_result_t;

typedef struct {
    uint8_t destination[XA_NET_ETH_ADDR_LEN];
    uint8_t source[XA_NET_ETH_ADDR_LEN];
    uint16_t ether_type;
    const uint8_t *payload;
    size_t payload_length;
} xa_net_ethernet_view_t;

typedef struct {
    uint16_t hardware_type;
    uint16_t protocol_type;
    uint16_t operation;
    uint8_t sender_hardware[XA_NET_ETH_ADDR_LEN];
    uint8_t sender_protocol[XA_NET_IPV4_ADDR_LEN];
    uint8_t target_hardware[XA_NET_ETH_ADDR_LEN];
    uint8_t target_protocol[XA_NET_IPV4_ADDR_LEN];
} xa_net_arp_view_t;

typedef struct {
    uint8_t source[XA_NET_IPV4_ADDR_LEN];
    uint8_t destination[XA_NET_IPV4_ADDR_LEN];
    uint8_t protocol;
    uint8_t ttl;
    uint8_t header_length;
    uint16_t total_length;
    uint16_t identification;
    bool more_fragments;
    const uint8_t *payload;
    size_t payload_length;
} xa_net_ipv4_view_t;

typedef struct {
    uint8_t type;
    uint8_t code;
    uint16_t identifier;
    uint16_t sequence;
    const uint8_t *payload;
    size_t payload_length;
} xa_net_icmp_view_t;

typedef struct {
    uint16_t source_port;
    uint16_t destination_port;
    uint16_t length;
    const uint8_t *payload;
    size_t payload_length;
} xa_net_udp_view_t;

typedef struct {
    uint16_t source_port;
    uint16_t destination_port;
    uint32_t sequence;
    uint32_t acknowledgement;
    uint8_t flags;
    uint16_t window;
    const uint8_t *payload;
    size_t payload_length;
} xa_net_tcp_view_t;

uint16_t xa_net_checksum(const void *data, size_t length);
xa_net_result_t xa_net_parse_ethernet(const void *frame, size_t length,
                                      xa_net_ethernet_view_t *view);
xa_net_result_t xa_net_parse_arp(const void *packet, size_t length,
                                 xa_net_arp_view_t *view);
xa_net_result_t xa_net_parse_ipv4(const void *packet, size_t length,
                                  xa_net_ipv4_view_t *view);
xa_net_result_t xa_net_parse_icmpv4(const xa_net_ipv4_view_t *ipv4,
                                    xa_net_icmp_view_t *view);
xa_net_result_t xa_net_parse_udp(const xa_net_ipv4_view_t *ipv4,
                                 xa_net_udp_view_t *view);
xa_net_result_t xa_net_parse_tcp(const xa_net_ipv4_view_t *ipv4,
                                 xa_net_tcp_view_t *view);

xa_net_result_t xa_net_build_ethernet(uint8_t *buffer, size_t capacity,
                                      const uint8_t destination[6],
                                      const uint8_t source[6], uint16_t ether_type,
                                      const void *payload, size_t payload_length,
                                      size_t *written);
xa_net_result_t xa_net_build_ipv4(uint8_t *buffer, size_t capacity,
                                  const uint8_t source[4],
                                  const uint8_t destination[4], uint8_t protocol,
                                  uint8_t ttl, uint16_t identification,
                                  const void *payload, size_t payload_length,
                                  size_t *written);
xa_net_result_t xa_net_build_icmp_echo(uint8_t *buffer, size_t capacity,
                                       bool reply, uint16_t identifier,
                                       uint16_t sequence, const void *payload,
                                       size_t payload_length, size_t *written);
xa_net_result_t xa_net_build_tcp(uint8_t *buffer, size_t capacity,
                                 const uint8_t source_ip[4],
                                 const uint8_t destination_ip[4],
                                 uint16_t source_port, uint16_t destination_port,
                                 uint32_t sequence, uint32_t acknowledgement,
                                 uint8_t flags, uint16_t window,
                                 const void *payload, size_t payload_length,
                                 size_t *written);

#endif
