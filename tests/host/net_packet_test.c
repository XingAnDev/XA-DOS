#include "xa_net.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

static void test_icmp_ipv4_ethernet_round_trip(void) {
    const uint8_t src_ip[4] = {192, 0, 2, 10};
    const uint8_t dst_ip[4] = {198, 51, 100, 20};
    const uint8_t src_mac[6] = {2, 0, 0, 0, 0, 1};
    const uint8_t dst_mac[6] = {2, 0, 0, 0, 0, 2};
    const uint8_t payload[] = {0x58, 0x41, 0x2d, 0x44, 0x4f, 0x53};
    uint8_t icmp[64], ipv4[96], frame[128];
    size_t icmp_size = 0, ipv4_size = 0, frame_size = 0;

    assert(xa_net_build_icmp_echo(icmp, sizeof(icmp), false, 0x1234, 7,
                                  payload, sizeof(payload), &icmp_size) == XA_NET_OK);
    assert(xa_net_build_ipv4(ipv4, sizeof(ipv4), src_ip, dst_ip, 1, 64, 0x4567,
                             icmp, icmp_size, &ipv4_size) == XA_NET_OK);
    assert(xa_net_build_ethernet(frame, sizeof(frame), dst_mac, src_mac, 0x0800,
                                 ipv4, ipv4_size, &frame_size) == XA_NET_OK);

    xa_net_ethernet_view_t eth;
    assert(xa_net_parse_ethernet(frame, frame_size, &eth) == XA_NET_OK);
    assert(eth.ether_type == 0x0800 && eth.payload_length == ipv4_size);
    xa_net_ipv4_view_t ip;
    assert(xa_net_parse_ipv4(eth.payload, eth.payload_length, &ip) == XA_NET_OK);
    assert(ip.ttl == 64 && ip.protocol == 1 && ip.identification == 0x4567);
    assert(ip.source[0] == 192 && ip.destination[0] == 198);
    xa_net_icmp_view_t parsed_icmp;
    assert(xa_net_parse_icmpv4(&ip, &parsed_icmp) == XA_NET_OK);
    assert(parsed_icmp.type == 8 && parsed_icmp.code == 0);
    assert(parsed_icmp.identifier == 0x1234 && parsed_icmp.sequence == 7);
    assert(parsed_icmp.payload_length == sizeof(payload));
    for (size_t i = 0; i < sizeof(payload); ++i) assert(parsed_icmp.payload[i] == payload[i]);

    frame[14u + 20u + 8u] ^= 0x80u;
    assert(xa_net_parse_ipv4(&frame[14], ipv4_size, &ip) == XA_NET_OK);
    assert(xa_net_parse_icmpv4(&ip, &parsed_icmp) == XA_NET_BAD_CHECKSUM);
}

static void test_bounds_and_malformed_packets(void) {
    uint8_t short_frame[13] = {0};
    xa_net_ethernet_view_t eth;
    assert(xa_net_parse_ethernet(short_frame, sizeof(short_frame), &eth) == XA_NET_TRUNCATED);

    uint8_t short_ip[20] = {0x45};
    short_ip[2] = 0;
    short_ip[3] = 40;
    xa_net_ipv4_view_t ip;
    assert(xa_net_parse_ipv4(short_ip, sizeof(short_ip), &ip) == XA_NET_TRUNCATED);

    uint8_t out[8];
    const uint8_t one_byte = 1;
    size_t written = 99;
    assert(xa_net_build_icmp_echo(out, sizeof(out), false, 1, 1, &one_byte, 1, &written) == XA_NET_NO_SPACE);
    assert(written == 99);
    assert(xa_net_build_ipv4(out, sizeof(out), (const uint8_t[4]){1,2,3,4},
                             (const uint8_t[4]){5,6,7,8}, 1, 64, 1,
                             NULL, 0, &written) == XA_NET_NO_SPACE);
}

static void test_arp_parser(void) {
    uint8_t arp[28] = {0};
    arp[1] = 1;       /* Ethernet */
    arp[2] = 0x08; arp[3] = 0x00;
    arp[4] = 6; arp[5] = 4;
    arp[7] = 1;       /* request */
    arp[8] = 2; arp[13] = 1;
    arp[14] = 192; arp[17] = 1;
    arp[24] = 192; arp[27] = 2;
    xa_net_arp_view_t view;
    assert(xa_net_parse_arp(arp, sizeof(arp), &view) == XA_NET_OK);
    assert(view.operation == 1 && view.sender_protocol[0] == 192 && view.target_protocol[3] == 2);
    assert(xa_net_parse_arp(arp, 27, &view) == XA_NET_TRUNCATED);
    arp[5] = 16;
    assert(xa_net_parse_arp(arp, sizeof(arp), &view) == XA_NET_UNSUPPORTED);
}

static void test_checksum_vector(void) {
    static const uint8_t input[] = "123456789";
    assert(xa_net_checksum(input, sizeof(input) - 1u) == 0xf62au);
}


static void test_tcp_builder_parser(void) {
    const uint8_t source[4] = {192u, 0u, 2u, 10u};
    const uint8_t destination[4] = {198u, 51u, 100u, 20u};
    const uint8_t payload[] = "GET / HTTP/1.0\r\n\r\n";
    uint8_t tcp[256], ipv4[320];
    size_t tcp_length = 0u, ipv4_length = 0u;
    assert(xa_net_build_tcp(tcp, sizeof(tcp), source, destination,
                            49152u, 80u, 0x10203040u, 0x50607080u,
                            XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH,
                            8192u, payload, sizeof(payload) - 1u,
                            &tcp_length) == XA_NET_OK);
    assert(xa_net_build_ipv4(ipv4, sizeof(ipv4), source, destination, 6u, 64u,
                             1u, tcp, tcp_length, &ipv4_length) == XA_NET_OK);
    xa_net_ipv4_view_t ip;
    xa_net_tcp_view_t parsed;
    assert(xa_net_parse_ipv4(ipv4, ipv4_length, &ip) == XA_NET_OK);
    assert(xa_net_parse_tcp(&ip, &parsed) == XA_NET_OK);
    assert(parsed.source_port == 49152u && parsed.destination_port == 80u);
    assert(parsed.sequence == 0x10203040u && parsed.acknowledgement == 0x50607080u);
    assert(parsed.flags == (XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH));
    assert(parsed.window == 8192u && parsed.payload_length == sizeof(payload) - 1u);
    for (size_t i = 0u; i < parsed.payload_length; ++i) assert(parsed.payload[i] == payload[i]);
    ipv4[20u + 16u] ^= 0x01u;
    assert(xa_net_parse_tcp(&ip, &parsed) == XA_NET_BAD_CHECKSUM);
    assert(xa_net_build_tcp(tcp, 19u, source, destination, 1u, 2u,
                            0u, 0u, XA_NET_TCP_FLAG_SYN, 1u,
                            NULL, 0u, &tcp_length) == XA_NET_NO_SPACE);
}

int main(void) {
    test_icmp_ipv4_ethernet_round_trip();
    test_bounds_and_malformed_packets();
    test_arp_parser();
    test_checksum_vector();
    test_tcp_builder_parser();
    puts("net_packet_test: PASS");
    return 0;
}
