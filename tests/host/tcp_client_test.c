#include "xa.h"
#include "xa_e1000.h"
#include "xa_net.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"
#include "xa_rtl8139.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#define QUEUE_COUNT 8u
#define FRAME_CAPACITY 1518u

static uint64_t fake_ms;
static bool driver_up;
static uint8_t queue[QUEUE_COUNT][FRAME_CAPACITY];
static size_t queue_lengths[QUEUE_COUNT];
static size_t queue_head;
static size_t queue_tail;
static const uint8_t local_mac[6] = {0x02u,0x58u,0x41u,0x00u,0x00u,0x10u};
static const uint8_t gateway_mac[6] = {0x02u,0xAAu,0xBBu,0xCCu,0xDDu,0xEEu};
static const uint8_t local_ip[4] = {192u,168u,3u,100u};
static const uint8_t gateway_ip[4] = {192u,168u,3u,1u};
static const uint8_t remote_ip[4] = {198u,51u,100u,20u};
static const uint8_t http_response[] =
    "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nConnection: close\r\n\r\nhello";
static uint32_t remote_sequence = 7000u;
static bool response_queued;

uint64_t timer_get_ms(void) { return fake_ms++; }
void timer_wait_ms(uint32_t ms) { fake_ms += ms; }
void terminal_write(const char *text) { (void)text; }
void terminal_write_u64(uint64_t value) { (void)value; }
void terminal_putc(char c) { (void)c; }
void terminal_newline(void) {}

static bool enqueue(const uint8_t *frame, size_t length) {
    size_t next = (queue_tail + 1u) % QUEUE_COUNT;
    if (next == queue_head || length > FRAME_CAPACITY) return false;
    for (size_t i = 0u; i < length; ++i) queue[queue_tail][i] = frame[i];
    queue_lengths[queue_tail] = length;
    queue_tail = next;
    return true;
}

static bool enqueue_arp_reply(void) {
    uint8_t frame[42] = {0};
    for (size_t i = 0u; i < 6u; ++i) {
        frame[i] = local_mac[i];
        frame[6u + i] = gateway_mac[i];
        frame[22u + i] = gateway_mac[i];
        frame[32u + i] = local_mac[i];
    }
    frame[12] = 0x08u; frame[13] = 0x06u;
    frame[14] = 0u; frame[15] = 1u;
    frame[16] = 0x08u; frame[17] = 0u;
    frame[18] = 6u; frame[19] = 4u;
    frame[20] = 0u; frame[21] = 2u;
    for (size_t i = 0u; i < 4u; ++i) {
        frame[28u + i] = gateway_ip[i];
        frame[38u + i] = local_ip[i];
    }
    return enqueue(frame, sizeof(frame));
}

static bool enqueue_tcp_reply(uint16_t local_port, uint16_t remote_port,
                              uint32_t sequence, uint32_t acknowledgement,
                              uint8_t flags, const void *payload, size_t payload_length) {
    uint8_t tcp[1400], ip[1450], frame[FRAME_CAPACITY];
    size_t tcp_length = 0u, ip_length = 0u, frame_length = 0u;
    if (xa_net_build_tcp(tcp, sizeof(tcp), remote_ip, local_ip,
                         remote_port, local_port, sequence, acknowledgement,
                         flags, 8192u, payload, payload_length,
                         &tcp_length) != XA_NET_OK) return false;
    if (xa_net_build_ipv4(ip, sizeof(ip), remote_ip, local_ip, 6u, 64u,
                          0x1234u, tcp, tcp_length, &ip_length) != XA_NET_OK) return false;
    if (xa_net_build_ethernet(frame, sizeof(frame), local_mac, gateway_mac,
                              0x0800u, ip, ip_length, &frame_length) != XA_NET_OK) return false;
    return enqueue(frame, frame_length);
}

bool xa_e1000_start(void) { driver_up = true; return true; }
void xa_e1000_stop(void) { driver_up = false; }
bool xa_e1000_is_up(void) { return driver_up; }
bool xa_e1000_is_dma_quarantined(void) { return false; }
const char *xa_e1000_last_error(void) { return "test"; }
bool xa_e1000_get_mac(uint8_t mac[6]) {
    for (size_t i = 0u; i < 6u; ++i) mac[i] = local_mac[i];
    return true;
}
bool xa_e1000_get_link(void) { return driver_up; }

bool xa_e1000_send(const void *frame_data, size_t length) {
    const uint8_t *frame = (const uint8_t *)frame_data;
    xa_net_ethernet_view_t eth;
    if (xa_net_parse_ethernet(frame, length, &eth) != XA_NET_OK) return true;
    if (eth.ether_type == 0x0806u) {
        if (eth.payload_length >= 28u && eth.payload[6] == 0u && eth.payload[7] == 1u)
            (void)enqueue_arp_reply();
        return true;
    }
    if (eth.ether_type != 0x0800u) return true;
    xa_net_ipv4_view_t ip;
    if (xa_net_parse_ipv4(eth.payload, eth.payload_length, &ip) != XA_NET_OK || ip.protocol != 6u)
        return true;
    xa_net_tcp_view_t tcp;
    if (xa_net_parse_tcp(&ip, &tcp) != XA_NET_OK) return true;
    if ((tcp.flags & XA_NET_TCP_FLAG_SYN) != 0u &&
        (tcp.flags & XA_NET_TCP_FLAG_ACK) == 0u) {
        (void)enqueue_tcp_reply(tcp.source_port, tcp.destination_port,
                                remote_sequence, tcp.sequence + 1u,
                                XA_NET_TCP_FLAG_SYN | XA_NET_TCP_FLAG_ACK,
                                NULL, 0u);
        return true;
    }
    if (tcp.payload_length != 0u && !response_queued) {
        response_queued = true;
        /* A tuple-matching payload with an invalid ACK must be ignored. */
        static const uint8_t stale_payload[] = {'B', 'A', 'D'};
        (void)enqueue_tcp_reply(tcp.source_port, tcp.destination_port,
                                remote_sequence + 1u,
                                tcp.sequence + (uint32_t)tcp.payload_length + 1u,
                                XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH,
                                stale_payload, sizeof(stale_payload));
        size_t first = 23u;
        if (first > sizeof(http_response) - 1u) first = sizeof(http_response) - 1u;
        (void)enqueue_tcp_reply(tcp.source_port, tcp.destination_port,
                                remote_sequence + 1u,
                                tcp.sequence + (uint32_t)tcp.payload_length,
                                XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH,
                                http_response, first);
        (void)enqueue_tcp_reply(tcp.source_port, tcp.destination_port,
                                remote_sequence + 1u + (uint32_t)first,
                                tcp.sequence + (uint32_t)tcp.payload_length,
                                XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH | XA_NET_TCP_FLAG_FIN,
                                http_response + first, sizeof(http_response) - 1u - first);
        return true;
    }
    if ((tcp.flags & XA_NET_TCP_FLAG_FIN) != 0u) {
        (void)enqueue_tcp_reply(tcp.source_port, tcp.destination_port,
                                remote_sequence + (uint32_t)sizeof(http_response),
                                tcp.sequence + 1u, XA_NET_TCP_FLAG_ACK, NULL, 0u);
    }
    return true;
}

bool xa_e1000_receive(void *frame, size_t capacity, size_t *length_out) {
    if (queue_head == queue_tail || frame == NULL || length_out == NULL) return false;
    size_t length = queue_lengths[queue_head];
    if (length > capacity) return false;
    for (size_t i = 0u; i < length; ++i) ((uint8_t *)frame)[i] = queue[queue_head][i];
    *length_out = length;
    queue_head = (queue_head + 1u) % QUEUE_COUNT;
    return true;
}

bool xa_rtl8139_start(void) { return false; }
void xa_rtl8139_stop(void) {}
bool xa_rtl8139_is_up(void) { return false; }
bool xa_rtl8139_is_dma_quarantined(void) { return false; }
bool xa_rtl8139_get_mac(uint8_t mac[6]) { (void)mac; return false; }
bool xa_rtl8139_send(const void *frame, size_t length) { (void)frame; (void)length; return false; }
bool xa_rtl8139_receive(void *frame, size_t capacity, size_t *length) {
    (void)frame; (void)capacity; (void)length; return false;
}

int main(void) {
    xa_net_init();
    assert(xa_net_start());
    uint8_t index = 0u;
    assert(xa_netif_get_by_name("eth0", &index, NULL));
    const uint8_t mask[4] = {255u,255u,255u,0u};
    assert(xa_netif_set_ipv4(index, local_ip, mask, gateway_ip));
    xa_net_route_t connected = {{192u,168u,3u,0u},{255u,255u,255u,0u},{0u,0u,0u,0u},24u,index,0u};
    xa_net_route_t fallback = {{0u,0u,0u,0u},{0u,0u,0u,0u},{192u,168u,3u,1u},0u,index,100u};
    assert(xa_net_route_add(&connected));
    assert(xa_net_route_add(&fallback));

    static const char request[] = "GET / HTTP/1.0\r\nHost: example.test\r\nConnection: close\r\n\r\n";
    uint8_t response[512];
    size_t response_length = 0u;
    assert(xa_net_tcp_exchange(remote_ip, 80u, request, sizeof(request) - 1u,
                               response, sizeof(response), &response_length, 5000u));
    assert(response_length == sizeof(http_response) - 1u);
    for (size_t i = 0u; i < response_length; ++i) assert(response[i] == http_response[i]);
    assert(response_queued);
    puts("TCP SYN/SYN-ACK, invalid-ACK rejection, request ACK, segmented data, FIN and close tests: PASS");
    return 0;
}
