#include "xa_net.h"

#define ETHERTYPE_IPV4 0x0800u
#define ETHERTYPE_ARP  0x0806u
#define IPPROTO_ICMP 1u
#define IPPROTO_TCP  6u
#define IPPROTO_UDP  17u

static uint16_t read_be16(const uint8_t *p) {
    return (uint16_t)(((uint16_t)p[0] << 8) | p[1]);
}

static uint32_t read_be32(const uint8_t *p) {
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static void write_be16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)(value >> 8);
    p[1] = (uint8_t)value;
}


static uint32_t checksum_add(uint32_t sum, const uint8_t *bytes, size_t length) {
    while (length >= 2u) {
        sum += ((uint32_t)bytes[0] << 8) | bytes[1];
        bytes += 2;
        length -= 2u;
    }
    if (length != 0u) sum += (uint32_t)bytes[0] << 8;
    return sum;
}

static uint16_t checksum_finish(uint32_t sum) {
    while ((sum >> 16) != 0u) sum = (sum & 0xffffu) + (sum >> 16);
    return (uint16_t)~sum;
}

uint16_t xa_net_checksum(const void *data, size_t length) {
    if (data == NULL && length != 0u) return 0u;
    return checksum_finish(checksum_add(0u, (const uint8_t *)data, length));
}

static uint32_t ipv4_pseudo_sum(const xa_net_ipv4_view_t *ipv4,
                                uint8_t protocol, uint16_t length) {
    uint8_t pseudo[12];
    for (size_t i = 0; i < 4u; ++i) {
        pseudo[i] = ipv4->source[i];
        pseudo[4u + i] = ipv4->destination[i];
    }
    pseudo[8] = 0u;
    pseudo[9] = protocol;
    write_be16(&pseudo[10], length);
    return checksum_add(0u, pseudo, sizeof(pseudo));
}

xa_net_result_t xa_net_parse_ethernet(const void *frame, size_t length,
                                      xa_net_ethernet_view_t *view) {
    if (frame == NULL || view == NULL) return XA_NET_INVALID_ARGUMENT;
    if (length < XA_NET_ETH_HEADER_LEN) return XA_NET_TRUNCATED;
    const uint8_t *bytes = (const uint8_t *)frame;
    for (size_t i = 0; i < 6u; ++i) {
        view->destination[i] = bytes[i];
        view->source[i] = bytes[6u + i];
    }
    view->ether_type = read_be16(&bytes[12]);
    view->payload = &bytes[14];
    view->payload_length = length - XA_NET_ETH_HEADER_LEN;
    if (view->ether_type != ETHERTYPE_IPV4 && view->ether_type != ETHERTYPE_ARP) {
        return XA_NET_UNSUPPORTED;
    }
    return XA_NET_OK;
}

xa_net_result_t xa_net_parse_arp(const void *packet, size_t length,
                                 xa_net_arp_view_t *view) {
    if (packet == NULL || view == NULL) return XA_NET_INVALID_ARGUMENT;
    if (length < 28u) return XA_NET_TRUNCATED;
    const uint8_t *p = (const uint8_t *)packet;
    uint16_t hardware = read_be16(&p[0]);
    uint16_t protocol = read_be16(&p[2]);
    if (hardware != 1u || protocol != ETHERTYPE_IPV4 || p[4] != 6u || p[5] != 4u) {
        return XA_NET_UNSUPPORTED;
    }
    uint16_t operation = read_be16(&p[6]);
    if (operation != 1u && operation != 2u) return XA_NET_MALFORMED;
    view->hardware_type = hardware;
    view->protocol_type = protocol;
    view->operation = operation;
    for (size_t i = 0; i < 6u; ++i) {
        view->sender_hardware[i] = p[8u + i];
        view->target_hardware[i] = p[18u + i];
    }
    for (size_t i = 0; i < 4u; ++i) {
        view->sender_protocol[i] = p[14u + i];
        view->target_protocol[i] = p[24u + i];
    }
    return XA_NET_OK;
}

xa_net_result_t xa_net_parse_ipv4(const void *packet, size_t length,
                                  xa_net_ipv4_view_t *view) {
    if (packet == NULL || view == NULL) return XA_NET_INVALID_ARGUMENT;
    if (length < XA_NET_IPV4_MIN_HEADER_LEN) return XA_NET_TRUNCATED;
    const uint8_t *p = (const uint8_t *)packet;
    if ((p[0] >> 4) != 4u) return XA_NET_UNSUPPORTED;
    uint8_t ihl_words = (uint8_t)(p[0] & 0x0fu);
    if (ihl_words < 5u) return XA_NET_MALFORMED;
    size_t header_length = (size_t)ihl_words * 4u;
    if (header_length > length) return XA_NET_TRUNCATED;
    uint16_t total_length = read_be16(&p[2]);
    if (total_length < header_length) return XA_NET_MALFORMED;
    if ((size_t)total_length > length) return XA_NET_TRUNCATED;
    if (xa_net_checksum(p, header_length) != 0u) return XA_NET_BAD_CHECKSUM;
    uint16_t fragment = read_be16(&p[6]);
    if ((fragment & 0x8000u) != 0u) return XA_NET_MALFORMED; /* reserved flag */
    if ((fragment & 0x1fffu) != 0u) return XA_NET_UNSUPPORTED; /* no reassembly */

    for (size_t i = 0; i < 4u; ++i) {
        view->source[i] = p[12u + i];
        view->destination[i] = p[16u + i];
    }
    view->protocol = p[9];
    view->ttl = p[8];
    view->header_length = (uint8_t)header_length;
    view->total_length = total_length;
    view->identification = read_be16(&p[4]);
    view->more_fragments = (fragment & 0x2000u) != 0u;
    view->payload = &p[header_length];
    view->payload_length = (size_t)total_length - header_length;
    if (view->ttl == 0u) return XA_NET_MALFORMED;
    return XA_NET_OK;
}

xa_net_result_t xa_net_parse_icmpv4(const xa_net_ipv4_view_t *ipv4,
                                    xa_net_icmp_view_t *view) {
    if (ipv4 == NULL || view == NULL) return XA_NET_INVALID_ARGUMENT;
    if (ipv4->protocol != IPPROTO_ICMP || ipv4->more_fragments) return XA_NET_UNSUPPORTED;
    if (ipv4->payload == NULL || ipv4->payload_length < XA_NET_ICMP_HEADER_LEN) {
        return XA_NET_TRUNCATED;
    }
    if (xa_net_checksum(ipv4->payload, ipv4->payload_length) != 0u) return XA_NET_BAD_CHECKSUM;
    const uint8_t *p = ipv4->payload;
    view->type = p[0];
    view->code = p[1];
    view->identifier = read_be16(&p[4]);
    view->sequence = read_be16(&p[6]);
    view->payload = &p[8];
    view->payload_length = ipv4->payload_length - 8u;
    return XA_NET_OK;
}

xa_net_result_t xa_net_parse_udp(const xa_net_ipv4_view_t *ipv4,
                                 xa_net_udp_view_t *view) {
    if (ipv4 == NULL || view == NULL) return XA_NET_INVALID_ARGUMENT;
    if (ipv4->protocol != IPPROTO_UDP || ipv4->more_fragments) return XA_NET_UNSUPPORTED;
    if (ipv4->payload == NULL || ipv4->payload_length < XA_NET_UDP_HEADER_LEN) return XA_NET_TRUNCATED;
    const uint8_t *p = ipv4->payload;
    uint16_t length = read_be16(&p[4]);
    if (length < XA_NET_UDP_HEADER_LEN) return XA_NET_MALFORMED;
    if ((size_t)length != ipv4->payload_length) return XA_NET_MALFORMED;
    uint16_t checksum = read_be16(&p[6]);
    if (checksum != 0u) {
        uint32_t sum = ipv4_pseudo_sum(ipv4, IPPROTO_UDP, length);
        sum = checksum_add(sum, p, length);
        if (checksum_finish(sum) != 0u) return XA_NET_BAD_CHECKSUM;
    }
    view->source_port = read_be16(&p[0]);
    view->destination_port = read_be16(&p[2]);
    view->length = length;
    view->payload = &p[8];
    view->payload_length = (size_t)length - 8u;
    return XA_NET_OK;
}

xa_net_result_t xa_net_parse_tcp(const xa_net_ipv4_view_t *ipv4,
                                 xa_net_tcp_view_t *view) {
    if (ipv4 == NULL || view == NULL) return XA_NET_INVALID_ARGUMENT;
    if (ipv4->protocol != IPPROTO_TCP || ipv4->more_fragments) return XA_NET_UNSUPPORTED;
    if (ipv4->payload == NULL || ipv4->payload_length < XA_NET_TCP_MIN_HEADER_LEN) return XA_NET_TRUNCATED;
    const uint8_t *p = ipv4->payload;
    size_t header_length = (size_t)(p[12] >> 4) * 4u;
    if (header_length < XA_NET_TCP_MIN_HEADER_LEN) return XA_NET_MALFORMED;
    if (header_length > ipv4->payload_length || ipv4->payload_length > 65535u) return XA_NET_TRUNCATED;
    uint32_t sum = ipv4_pseudo_sum(ipv4, IPPROTO_TCP, (uint16_t)ipv4->payload_length);
    sum = checksum_add(sum, p, ipv4->payload_length);
    if (checksum_finish(sum) != 0u) return XA_NET_BAD_CHECKSUM;
    view->source_port = read_be16(&p[0]);
    view->destination_port = read_be16(&p[2]);
    view->sequence = read_be32(&p[4]);
    view->acknowledgement = read_be32(&p[8]);
    view->flags = p[13];
    view->window = read_be16(&p[14]);
    view->payload = &p[header_length];
    view->payload_length = ipv4->payload_length - header_length;
    return XA_NET_OK;
}

xa_net_result_t xa_net_build_ethernet(uint8_t *buffer, size_t capacity,
                                      const uint8_t destination[6],
                                      const uint8_t source[6], uint16_t ether_type,
                                      const void *payload, size_t payload_length,
                                      size_t *written) {
    if (buffer == NULL || destination == NULL || source == NULL || written == NULL ||
        (payload == NULL && payload_length != 0u)) return XA_NET_INVALID_ARGUMENT;
    if (payload_length > capacity || capacity - payload_length < XA_NET_ETH_HEADER_LEN) return XA_NET_NO_SPACE;
    for (size_t i = 0; i < 6u; ++i) {
        buffer[i] = destination[i];
        buffer[6u + i] = source[i];
    }
    write_be16(&buffer[12], ether_type);
    for (size_t i = 0; i < payload_length; ++i) buffer[14u + i] = ((const uint8_t *)payload)[i];
    *written = 14u + payload_length;
    return XA_NET_OK;
}

xa_net_result_t xa_net_build_ipv4(uint8_t *buffer, size_t capacity,
                                  const uint8_t source[4],
                                  const uint8_t destination[4], uint8_t protocol,
                                  uint8_t ttl, uint16_t identification,
                                  const void *payload, size_t payload_length,
                                  size_t *written) {
    if (buffer == NULL || source == NULL || destination == NULL || written == NULL ||
        (payload == NULL && payload_length != 0u)) return XA_NET_INVALID_ARGUMENT;
    if (ttl == 0u || payload_length > 65535u - XA_NET_IPV4_MIN_HEADER_LEN) return XA_NET_MALFORMED;
    size_t total = XA_NET_IPV4_MIN_HEADER_LEN + payload_length;
    if (capacity < total) return XA_NET_NO_SPACE;
    for (size_t i = 0; i < XA_NET_IPV4_MIN_HEADER_LEN; ++i) buffer[i] = 0u;
    buffer[0] = 0x45u;
    write_be16(&buffer[2], (uint16_t)total);
    write_be16(&buffer[4], identification);
    write_be16(&buffer[6], 0x4000u); /* don't fragment */
    buffer[8] = ttl;
    buffer[9] = protocol;
    for (size_t i = 0; i < 4u; ++i) {
        buffer[12u + i] = source[i];
        buffer[16u + i] = destination[i];
    }
    write_be16(&buffer[10], xa_net_checksum(buffer, XA_NET_IPV4_MIN_HEADER_LEN));
    for (size_t i = 0; i < payload_length; ++i) buffer[20u + i] = ((const uint8_t *)payload)[i];
    *written = total;
    return XA_NET_OK;
}

xa_net_result_t xa_net_build_icmp_echo(uint8_t *buffer, size_t capacity,
                                       bool reply, uint16_t identifier,
                                       uint16_t sequence, const void *payload,
                                       size_t payload_length, size_t *written) {
    if (buffer == NULL || written == NULL || (payload == NULL && payload_length != 0u)) {
        return XA_NET_INVALID_ARGUMENT;
    }
    if (payload_length > SIZE_MAX - XA_NET_ICMP_HEADER_LEN) return XA_NET_MALFORMED;
    size_t total = XA_NET_ICMP_HEADER_LEN + payload_length;
    if (capacity < total) return XA_NET_NO_SPACE;
    buffer[0] = reply ? 0u : 8u;
    buffer[1] = 0u;
    buffer[2] = 0u;
    buffer[3] = 0u;
    write_be16(&buffer[4], identifier);
    write_be16(&buffer[6], sequence);
    for (size_t i = 0; i < payload_length; ++i) buffer[8u + i] = ((const uint8_t *)payload)[i];
    write_be16(&buffer[2], xa_net_checksum(buffer, total));
    *written = total;
    return XA_NET_OK;
}


xa_net_result_t xa_net_build_tcp(uint8_t *buffer, size_t capacity,
                                 const uint8_t source_ip[4],
                                 const uint8_t destination_ip[4],
                                 uint16_t source_port, uint16_t destination_port,
                                 uint32_t sequence, uint32_t acknowledgement,
                                 uint8_t flags, uint16_t window,
                                 const void *payload, size_t payload_length,
                                 size_t *written) {
    if (buffer == NULL || source_ip == NULL || destination_ip == NULL ||
        written == NULL || (payload == NULL && payload_length != 0u))
        return XA_NET_INVALID_ARGUMENT;
    if (payload_length > 65535u - XA_NET_TCP_MIN_HEADER_LEN ||
        capacity < XA_NET_TCP_MIN_HEADER_LEN ||
        payload_length > capacity - XA_NET_TCP_MIN_HEADER_LEN)
        return XA_NET_NO_SPACE;
    if ((flags & 0xC0u) != 0u) return XA_NET_MALFORMED;

    for (size_t i = 0; i < XA_NET_TCP_MIN_HEADER_LEN; ++i) buffer[i] = 0u;
    write_be16(&buffer[0], source_port);
    write_be16(&buffer[2], destination_port);
    buffer[4] = (uint8_t)(sequence >> 24);
    buffer[5] = (uint8_t)(sequence >> 16);
    buffer[6] = (uint8_t)(sequence >> 8);
    buffer[7] = (uint8_t)sequence;
    buffer[8] = (uint8_t)(acknowledgement >> 24);
    buffer[9] = (uint8_t)(acknowledgement >> 16);
    buffer[10] = (uint8_t)(acknowledgement >> 8);
    buffer[11] = (uint8_t)acknowledgement;
    buffer[12] = 0x50u; /* Data offset: five 32-bit words, no options. */
    buffer[13] = flags;
    write_be16(&buffer[14], window);
    for (size_t i = 0; i < payload_length; ++i)
        buffer[XA_NET_TCP_MIN_HEADER_LEN + i] = ((const uint8_t *)payload)[i];

    uint8_t pseudo[12];
    for (size_t i = 0; i < 4u; ++i) {
        pseudo[i] = source_ip[i];
        pseudo[4u + i] = destination_ip[i];
    }
    pseudo[8] = 0u;
    pseudo[9] = IPPROTO_TCP;
    write_be16(&pseudo[10], (uint16_t)(XA_NET_TCP_MIN_HEADER_LEN + payload_length));
    uint32_t sum = checksum_add(0u, pseudo, sizeof(pseudo));
    sum = checksum_add(sum, buffer, XA_NET_TCP_MIN_HEADER_LEN + payload_length);
    write_be16(&buffer[16], checksum_finish(sum));
    *written = XA_NET_TCP_MIN_HEADER_LEN + payload_length;
    return XA_NET_OK;
}
