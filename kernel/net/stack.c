#include "xa.h"
#include "xa_net.h"
#include "xa_net_state.h"
#include "xa_net_stack.h"
#include "xa_rtl8139.h"
#include "xa_e1000.h"

#define NET_FRAME_MAX 1518u
#define NET_ARP_LIFETIME_MS 60000u
#define NET_POLL_DELAY_MS 1u

static uint8_t loop_frame[NET_FRAME_MAX];
static size_t loop_frame_length;
static bool loop_frame_pending;
static uint8_t loop_mac[6] = {0x02u,0x58u,0x41u,0x00u,0x00u,0x01u};
static uint8_t eth_index = 0xFFu;
enum net_driver_kind { NET_DRIVER_NONE = 0, NET_DRIVER_RTL8139, NET_DRIVER_E1000 };
static enum net_driver_kind active_driver = NET_DRIVER_NONE;

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static bool ip_equal(const uint8_t a[4], const uint8_t b[4]) {
    return a[0]==b[0] && a[1]==b[1] && a[2]==b[2] && a[3]==b[3];
}
static bool bytes_zero(const uint8_t *p, size_t n) { uint8_t v=0u; for (size_t i=0;i<n;++i) v|=p[i]; return v==0u; }
static void print_ipv4(const uint8_t ip[4]) {
    for (size_t i=0;i<4u;++i) { terminal_write_u64(ip[i]); if (i != 3u) terminal_putc('.'); }
}
static void print_mac(const uint8_t mac[6]) {
    static const char h[]="0123456789ABCDEF";
    for (size_t i=0;i<6u;++i) { if (i) terminal_putc(':'); terminal_putc(h[mac[i]>>4]); terminal_putc(h[mac[i]&15u]); }
}
static bool interface_is_loopback(uint8_t index) {
    xa_netif_t iface;
    return xa_netif_get(index, &iface) && iface.name[0]=='l' && iface.name[1]=='o' && iface.name[2]=='\0';
}
static bool net_send(uint8_t index, const uint8_t *frame, size_t length) {
    if (frame == NULL || length < XA_NET_ETH_HEADER_LEN || length > NET_FRAME_MAX) return false;
    if (interface_is_loopback(index)) {
        if (loop_frame_pending) return false;
        for (size_t i=0;i<length;++i) loop_frame[i]=frame[i];
        loop_frame_length=length; loop_frame_pending=true;
        xa_netif_account_tx(index);
        return true;
    }
    xa_netif_t iface;
    bool sent = xa_netif_get(index, &iface) && iface.up &&
        ((active_driver == NET_DRIVER_E1000 && xa_e1000_send(frame, length)) ||
         (active_driver == NET_DRIVER_RTL8139 && xa_rtl8139_send(frame, length)));
    if (sent) xa_netif_account_tx(index);
    return sent;
}
static bool net_receive(uint8_t *frame, size_t capacity, size_t *length, uint8_t *index_out) {
    if (frame==NULL || length==NULL) return false;
    if (loop_frame_pending && capacity >= loop_frame_length) {
        for (size_t i=0;i<loop_frame_length;++i) frame[i]=loop_frame[i];
        *length=loop_frame_length; loop_frame_pending=false;
        if (index_out!=NULL) { uint8_t lo=0u; (void)xa_netif_get_by_name("lo",&lo,NULL); *index_out=lo; xa_netif_account_rx(lo); }
        return true;
    }
    bool received = false;
    if (eth_index != 0xFFu) {
        if (active_driver == NET_DRIVER_E1000 && xa_e1000_is_up())
            received = xa_e1000_receive(frame, capacity, length);
        else if (active_driver == NET_DRIVER_RTL8139 && xa_rtl8139_is_up())
            received = xa_rtl8139_receive(frame, capacity, length);
    }
    if (received) {
        xa_netif_account_rx(eth_index);
        if (index_out != NULL) *index_out = eth_index;
        return true;
    }
    return false;
}
static bool get_interface_mac_ip(uint8_t index, uint8_t mac[6], uint8_t ip[4], bool *has_ip) {
    xa_netif_t iface;
    if (!xa_netif_get(index,&iface)) return false;
    for(size_t i=0;i<6u;++i) mac[i]=iface.mac[i];
    for(size_t i=0;i<4u;++i) ip[i]=iface.ipv4[i];
    if(has_ip!=NULL) *has_ip=iface.has_ipv4;
    return iface.up;
}
static bool send_arp(uint8_t index, uint16_t operation,
                     const uint8_t target_mac[6], const uint8_t target_ip[4]) {
    uint8_t frame[42];
    uint8_t source_mac[6], source_ip[4]; bool has_ip=false;
    if(!get_interface_mac_ip(index,source_mac,source_ip,&has_ip)) return false;
    if(!has_ip && operation==1u && !interface_is_loopback(index)) return false;
    for(size_t i=0;i<6u;++i) frame[i]=operation==1u?0xFFu:target_mac[i];
    for(size_t i=0;i<6u;++i) frame[6u+i]=source_mac[i];
    put16(frame+12u,0x0806u);
    put16(frame+14u,1u); put16(frame+16u,0x0800u); frame[18]=6u; frame[19]=4u; put16(frame+20u,operation);
    for(size_t i=0;i<6u;++i) frame[22u+i]=source_mac[i];
    for(size_t i=0;i<4u;++i) frame[28u+i]=source_ip[i];
    if(operation==1u) for(size_t i=0;i<6u;++i) frame[32u+i]=0u;
    else for(size_t i=0;i<6u;++i) frame[32u+i]=target_mac[i];
    for(size_t i=0;i<4u;++i) frame[38u+i]=target_ip[i];
    return net_send(index,frame,sizeof(frame));
}
static bool send_ipv4_frame(uint8_t index, const uint8_t destination_mac[6],
                            const uint8_t source_ip[4], const uint8_t destination_ip[4],
                            uint8_t protocol, const void *payload, size_t payload_length) {
    uint8_t ipv4[1500], frame[NET_FRAME_MAX]; size_t ip_len=0u, frame_len=0u;
    uint8_t source_mac[6], current_ip[4];
    if(!get_interface_mac_ip(index,source_mac,current_ip,NULL)) return false;
    if(xa_net_build_ipv4(ipv4,sizeof(ipv4),source_ip,destination_ip,protocol,64u,
                         (uint16_t)timer_get_ms(),payload,payload_length,&ip_len)!=XA_NET_OK) return false;
    if(xa_net_build_ethernet(frame,sizeof(frame),destination_mac,source_mac,0x0800u,
                             ipv4,ip_len,&frame_len)!=XA_NET_OK) return false;
    return net_send(index,frame,frame_len);
}
static bool address_is_local(uint8_t index, const uint8_t address[4]) {
    xa_netif_t iface;
    return xa_netif_get(index,&iface) && iface.has_ipv4 && ip_equal(iface.ipv4,address);
}
static void handle_arp(uint8_t index, const xa_net_ethernet_view_t *eth) {
    xa_net_arp_view_t arp;
    if(xa_net_parse_arp(eth->payload,eth->payload_length,&arp)!=XA_NET_OK ||
       arp.hardware_type!=1u || arp.protocol_type!=0x0800u ||
       (arp.operation!=1u && arp.operation!=2u)) return;
    if(!bytes_zero(arp.sender_protocol,4u)) {
        (void)xa_net_arp_update(arp.sender_protocol,arp.sender_hardware,
                                timer_get_ms(),NET_ARP_LIFETIME_MS);
    }
    if(arp.operation==1u && address_is_local(index,arp.target_protocol)) {
        (void)send_arp(index,2u,arp.sender_hardware,arp.sender_protocol);
    }
}
static bool build_udp_payload(const uint8_t *payload,size_t length,uint16_t source_port,
                              uint16_t destination_port,uint8_t *udp,size_t capacity,size_t *written) {
    if(payload==NULL||udp==NULL||written==NULL||length>1472u||capacity<8u+length) return false;
    put16(udp,source_port); put16(udp+2u,destination_port); put16(udp+4u,(uint16_t)(8u+length)); put16(udp+6u,0u);
    for(size_t i=0;i<length;++i) udp[8u+i]=payload[i]; *written=8u+length; return true;
}
static void handle_ipv4(uint8_t index, const xa_net_ethernet_view_t *eth) {
    xa_net_ipv4_view_t ip;
    if(xa_net_parse_ipv4(eth->payload,eth->payload_length,&ip)!=XA_NET_OK) return;
    if(ip.protocol==1u) {
        xa_net_icmp_view_t icmp;
        if(xa_net_parse_icmpv4(&ip,&icmp)!=XA_NET_OK) return;
        if(icmp.type==8u && icmp.code==0u && address_is_local(index,ip.destination)) {
            uint8_t reply[1500], mac[6]; size_t reply_len=0u;
            xa_netif_t iface; if(!xa_netif_get(index,&iface)) return;
            for(size_t i=0;i<6u;++i) mac[i]=eth->source[i];
            if(xa_net_build_icmp_echo(reply,sizeof(reply),true,icmp.identifier,icmp.sequence,
                                      icmp.payload,icmp.payload_length,&reply_len)==XA_NET_OK)
                (void)send_ipv4_frame(index,mac,ip.destination,ip.source,1u,reply,reply_len);
        }
    }
}
static void handle_frame(uint8_t index,const uint8_t *frame,size_t length) {
    xa_net_ethernet_view_t eth;
    if(xa_net_parse_ethernet(frame,length,&eth)!=XA_NET_OK) return;
    if(eth.ether_type==0x0806u) handle_arp(index,&eth);
    else if(eth.ether_type==0x0800u) handle_ipv4(index,&eth);
}

void xa_net_init(void) {
    xa_net_state_init(); loop_frame_pending=false; eth_index=0xFFu;
    int lo=xa_netif_register("lo",loop_mac,1500u);
    if(lo>=0) {
        uint8_t ip[4]={127u,0u,0u,1u},mask[4]={255u,0u,0u,0u},gw[4]={0u,0u,0u,0u};
        (void)xa_netif_set_up((uint8_t)lo,true);
        (void)xa_netif_set_ipv4((uint8_t)lo,ip,mask,gw);
        xa_net_route_t route={{127u,0u,0u,0u},{255u,0u,0u,0u},{0u,0u,0u,0u},8u,(uint8_t)lo,0u};
        (void)xa_net_route_add(&route);
    }
}

static bool register_active_driver(enum net_driver_kind kind, const uint8_t mac[6]) {
    if (eth_index != 0xFFu) {
        xa_netif_t existing;
        if (!xa_netif_get(eth_index, &existing)) return false;
        for (size_t i = 0; i < 6u; ++i) if (existing.mac[i] != mac[i]) return false;
        active_driver = kind;
        return xa_netif_set_up(eth_index, true);
    }
    int index = xa_netif_register("eth0", mac, 1500u);
    if (index < 0) return false;
    eth_index = (uint8_t)index;
    active_driver = kind;
    return xa_netif_set_up(eth_index, true);
}

bool xa_net_start(void) {
    if (active_driver == NET_DRIVER_E1000 && xa_e1000_is_up()) return true;
    if (active_driver == NET_DRIVER_RTL8139 && xa_rtl8139_is_up()) return true;

    /* Prefer the exact Intel 82545EM device used by this VMware guest. */
    if (xa_e1000_start()) {
        uint8_t mac[6];
        if (xa_e1000_get_mac(mac) && register_active_driver(NET_DRIVER_E1000, mac)) return true;
        xa_e1000_stop();
        return false;
    }
    if (xa_e1000_is_dma_quarantined()) return false;

    if (xa_rtl8139_start()) {
        uint8_t mac[6];
        if (xa_rtl8139_get_mac(mac) && register_active_driver(NET_DRIVER_RTL8139, mac)) return true;
        xa_rtl8139_stop();
        return false;
    }
    return false;
}

const char *xa_net_driver_name(void) {
    if (active_driver == NET_DRIVER_E1000) return "INTEL E1000 82545EM";
    if (active_driver == NET_DRIVER_RTL8139) return "REALTEK RTL8139";
    return "NONE";
}

bool xa_net_driver_is_dma_quarantined(void) {
    return xa_e1000_is_dma_quarantined() || xa_rtl8139_is_dma_quarantined();
}

bool xa_net_driver_link_up(void) {
    if (active_driver == NET_DRIVER_E1000) return xa_e1000_get_link();
    if (active_driver == NET_DRIVER_RTL8139) return xa_rtl8139_is_up();
    return false;
}

void xa_net_stop(void) {
    if (eth_index != 0xFFu) (void)xa_netif_set_up(eth_index, false);
    if (active_driver == NET_DRIVER_E1000) xa_e1000_stop();
    else if (active_driver == NET_DRIVER_RTL8139) xa_rtl8139_stop();
    else {
        /* A failed start may have left one backend quarantined. Retry its
         * verified Bus Master disable path without releasing uncertain DMA. */
        xa_e1000_stop();
        xa_rtl8139_stop();
    }
    active_driver = NET_DRIVER_NONE;
}
bool xa_net_is_interface_up(uint8_t index) { xa_netif_t i; return xa_netif_get(index,&i)&&i.up; }

void xa_net_show_interfaces(void) {
    terminal_write("NETWORK INTERFACES\n------------------\n");
    size_t count=xa_netif_count();
    for(uint8_t i=0;i<XA_NETIF_MAX;++i) {
        xa_netif_t iface; if(!xa_netif_get(i,&iface)) continue;
        terminal_write(iface.name); terminal_write(iface.up?"  UP\n":"  DOWN\n");
        terminal_write("  MAC: "); print_mac(iface.mac); terminal_newline();
        terminal_write("  MTU: "); terminal_write_u64(iface.mtu); terminal_newline();
        terminal_write("  IPv4: "); if(iface.has_ipv4) print_ipv4(iface.ipv4); else terminal_write("(NOT CONFIGURED)"); terminal_newline();
        terminal_write("  RX: "); terminal_write_u64(iface.rx_packets); terminal_write("  TX: "); terminal_write_u64(iface.tx_packets); terminal_newline();
    }
    if(count==0u) terminal_write("NO INTERFACES\n");
    terminal_write("PHYSICAL DRIVER: "); terminal_write(xa_net_driver_name()); terminal_newline();
    if (active_driver != NET_DRIVER_NONE) terminal_write(xa_net_driver_link_up() ? "  LINK: UP\n" : "  LINK: DOWN\n");
    else terminal_write("  STATE: NOT ACTIVE (USE NET START)\n");
}
void xa_net_show_routes(void) {
    terminal_write("IPV4 ROUTING TABLE\n------------------\n");
    size_t count=xa_net_route_count();
    for(size_t i=0;i<count;++i) {
        xa_net_route_t r; if(!xa_net_route_get(i,&r)) continue;
        xa_netif_t iface; (void)xa_netif_get(r.interface_index,&iface);
        print_ipv4(r.destination); terminal_putc('/'); terminal_write_u64(r.prefix_length);
        terminal_write("  VIA "); print_ipv4(r.gateway); terminal_write("  DEV "); terminal_write(iface.name); terminal_newline();
    }
    if(count==0u) terminal_write("NO ROUTES\n");
}

bool xa_net_resolve_ipv4(uint8_t index,const uint8_t address[4],uint8_t mac_out[6],uint32_t timeout_ms) {
    if(address==NULL||mac_out==NULL||!xa_net_is_interface_up(index)) return false;
    xa_netif_t iface; if(!xa_netif_get(index,&iface)) return false;
    if(ip_equal(address,iface.ipv4) || (interface_is_loopback(index)&&address[0]==127u)) {
        for(size_t i=0;i<6u;++i) mac_out[i]=iface.mac[i]; return true;
    }
    uint8_t next_hop[4]; xa_net_route_t route;
    if(!xa_net_route_lookup(address,&route,next_hop)||route.interface_index!=index) return false;
    if(xa_net_arp_lookup(next_hop,timer_get_ms(),mac_out)) return true;
    uint8_t zero_mac[6]={0u,0u,0u,0u,0u,0u};
    if(!send_arp(index,1u,zero_mac,next_hop)) return false;
    uint64_t start=timer_get_ms();
    for(uint32_t elapsed=0;elapsed<timeout_ms;) {
        uint8_t frame[NET_FRAME_MAX]; size_t len=0u; uint8_t rx_index=0u;
        if(net_receive(frame,sizeof(frame),&len,&rx_index)) handle_frame(rx_index,frame,len);
        if(xa_net_arp_lookup(next_hop,timer_get_ms(),mac_out)) return true;
        timer_wait_ms(NET_POLL_DELAY_MS); ++elapsed;
        if(timer_get_ms()-start>=timeout_ms) break;
    }
    return false;
}

bool xa_net_ping_ipv4(const uint8_t destination[4],uint32_t timeout_ms,uint32_t *elapsed_ms) {
    if(destination==NULL||timeout_ms==0u) return false;
    xa_net_route_t route; uint8_t next_hop[4];
    if(!xa_net_route_lookup(destination,&route,next_hop)) return false;
    uint8_t mac[6]; if(!xa_net_resolve_ipv4(route.interface_index,destination,mac,timeout_ms/2u+1u)) return false;
    xa_netif_t iface; if(!xa_netif_get(route.interface_index,&iface)) return false;
    uint8_t payload[32]; for(size_t i=0;i<sizeof(payload);++i) payload[i]=(uint8_t)(0xA0u+i);
    uint8_t icmp[64],frame[NET_FRAME_MAX]; size_t icmp_len=0u;
    uint16_t ident=(uint16_t)(timer_get_ms() ^ 0x5841u), sequence=1u;
    if(xa_net_build_icmp_echo(icmp,sizeof(icmp),false,ident,sequence,payload,sizeof(payload),&icmp_len)!=XA_NET_OK) return false;
    if(send_ipv4_frame(route.interface_index,mac,iface.ipv4,destination,1u,icmp,icmp_len)==false) return false;
    uint64_t started=timer_get_ms();
    for(uint32_t elapsed=0;elapsed<timeout_ms;) {
        size_t length=0u; uint8_t rx_index=0u;
        if(net_receive(frame,sizeof(frame),&length,&rx_index)) {
            xa_net_ethernet_view_t eth;
            if(xa_net_parse_ethernet(frame,length,&eth)==XA_NET_OK&&eth.ether_type==0x0800u) {
                xa_net_ipv4_view_t ip; xa_net_icmp_view_t response;
                if(xa_net_parse_ipv4(eth.payload,eth.payload_length,&ip)==XA_NET_OK&&ip.protocol==1u&&
                   xa_net_parse_icmpv4(&ip,&response)==XA_NET_OK&&response.type==0u&&response.code==0u&&
                   response.identifier==ident&&response.sequence==sequence&&ip_equal(ip.source,destination)) {
                    if(elapsed_ms!=NULL) *elapsed_ms=(uint32_t)(timer_get_ms()-started);
                    return true;
                }
                handle_frame(rx_index,frame,length);
            } else handle_frame(rx_index,frame,length);
        }
        timer_wait_ms(1u); ++elapsed;
    }
    return false;
}



#define TCP_DEFAULT_WINDOW 8192u
#define TCP_CLIENT_MSS 1200u
#define TCP_HANDSHAKE_TIMEOUT_MS 1200u
#define TCP_RETRANSMIT_MS 1000u
#define TCP_IDLE_CLOSE_MS 1000u
#define TCP_EPHEMERAL_FIRST 49152u
#define TCP_EPHEMERAL_COUNT 16384u

static uint16_t next_tcp_port = TCP_EPHEMERAL_FIRST;

static uint32_t tcp_next_isn(void) {
    static uint32_t counter = 0x58414438u;
    counter += 0x9E3779B9u;
    uint32_t value = counter ^ (uint32_t)timer_get_ms();
    return value != 0u ? value : counter;
}

static bool tcp_send_segment(uint8_t interface_index,
                             const uint8_t destination_mac[6],
                             const uint8_t source_ip[4],
                             const uint8_t destination_ip[4],
                             uint16_t source_port, uint16_t destination_port,
                             uint32_t sequence, uint32_t acknowledgement,
                             uint8_t flags, const void *payload,
                             size_t payload_length) {
    uint8_t tcp[XA_NET_TCP_MIN_HEADER_LEN + TCP_CLIENT_MSS];
    size_t tcp_length = 0u;
    if (payload_length > TCP_CLIENT_MSS ||
        xa_net_build_tcp(tcp, sizeof(tcp), source_ip, destination_ip,
                         source_port, destination_port, sequence,
                         acknowledgement, flags, TCP_DEFAULT_WINDOW,
                         payload, payload_length, &tcp_length) != XA_NET_OK)
        return false;
    return send_ipv4_frame(interface_index, destination_mac, source_ip,
                           destination_ip, 6u, tcp, tcp_length);
}

static bool tcp_frame_matches(const uint8_t *frame, size_t frame_length,
                              const uint8_t remote_ip[4], const uint8_t local_ip[4],
                              uint16_t remote_port, uint16_t local_port,
                              xa_net_tcp_view_t *tcp_out) {
    xa_net_ethernet_view_t eth;
    xa_net_ipv4_view_t ip;
    xa_net_tcp_view_t tcp;
    if (xa_net_parse_ethernet(frame, frame_length, &eth) != XA_NET_OK ||
        eth.ether_type != 0x0800u ||
        xa_net_parse_ipv4(eth.payload, eth.payload_length, &ip) != XA_NET_OK ||
        ip.protocol != 6u || !ip_equal(ip.source, remote_ip) ||
        !ip_equal(ip.destination, local_ip) ||
        xa_net_parse_tcp(&ip, &tcp) != XA_NET_OK ||
        tcp.source_port != remote_port || tcp.destination_port != local_port)
        return false;
    if (tcp_out != NULL) *tcp_out = tcp;
    return true;
}

static void tcp_process_unmatched_frame(uint8_t rx_index,
                                        const uint8_t *frame, size_t length) {
    handle_frame(rx_index, frame, length);
}

bool xa_net_tcp_exchange(const uint8_t destination_ip[4], uint16_t destination_port,
                         const void *request, size_t request_length,
                         uint8_t *response, size_t response_capacity,
                         size_t *response_length, uint32_t timeout_ms) {
    if (destination_ip == NULL || request == NULL || request_length == 0u ||
        request_length > TCP_CLIENT_MSS || response == NULL ||
        response_capacity == 0u || response_length == NULL ||
        destination_port == 0u || timeout_ms < 100u ||
        destination_ip[0] == 0u || destination_ip[0] >= 224u ||
        (!xa_net_is_interface_up(0u) && !xa_net_is_interface_up(1u) &&
         !xa_net_is_interface_up(2u) && !xa_net_is_interface_up(3u)))
        return false;

    xa_net_route_t route;
    uint8_t next_hop[4], destination_mac[6];
    if (!xa_net_route_lookup(destination_ip, &route, next_hop) ||
        !xa_net_resolve_ipv4(route.interface_index, destination_ip,
                             destination_mac, timeout_ms / 3u + 500u))
        return false;
    xa_netif_t iface;
    if (!xa_netif_get(route.interface_index, &iface) || !iface.up || !iface.has_ipv4)
        return false;

    uint16_t local_port = next_tcp_port;
    if (next_tcp_port == UINT16_MAX) next_tcp_port = TCP_EPHEMERAL_FIRST;
    else ++next_tcp_port;
    uint32_t initial_sequence = tcp_next_isn();
    uint32_t send_next = initial_sequence;
    uint32_t receive_next = 0u;
    uint8_t frame[NET_FRAME_MAX];
    bool established = false;

    /* SYN/SYN-ACK/ACK. Retransmit SYN with the same sequence number. */
    for (unsigned attempt = 0u; attempt < 3u && !established; ++attempt) {
        if (!tcp_send_segment(route.interface_index, destination_mac,
                              iface.ipv4, destination_ip, local_port,
                              destination_port, initial_sequence, 0u,
                              XA_NET_TCP_FLAG_SYN, NULL, 0u))
            return false;
        uint64_t attempt_start = timer_get_ms();
        while (timer_get_ms() - attempt_start < TCP_HANDSHAKE_TIMEOUT_MS) {
            size_t frame_length = 0u;
            uint8_t rx_index = 0u;
            if (net_receive(frame, sizeof(frame), &frame_length, &rx_index)) {
                xa_net_tcp_view_t tcp;
                if (tcp_frame_matches(frame, frame_length, destination_ip,
                                      iface.ipv4, destination_port, local_port, &tcp)) {
                    /* A reset is accepted only when it acknowledges this SYN.
                       Ignore unrelated/stale packets that happen to match the tuple. */
                    if ((tcp.flags & XA_NET_TCP_FLAG_RST) != 0u &&
                        (tcp.flags & XA_NET_TCP_FLAG_ACK) != 0u &&
                        tcp.acknowledgement == initial_sequence + 1u)
                        return false;
                    if ((tcp.flags & (XA_NET_TCP_FLAG_SYN | XA_NET_TCP_FLAG_ACK)) ==
                            (XA_NET_TCP_FLAG_SYN | XA_NET_TCP_FLAG_ACK) &&
                        tcp.acknowledgement == initial_sequence + 1u && tcp.window != 0u) {
                        receive_next = tcp.sequence + 1u;
                        send_next = initial_sequence + 1u;
                        if (!tcp_send_segment(route.interface_index, destination_mac,
                                              iface.ipv4, destination_ip, local_port,
                                              destination_port, send_next, receive_next,
                                              XA_NET_TCP_FLAG_ACK, NULL, 0u))
                            return false;
                        established = true;
                        break;
                    }
                } else {
                    tcp_process_unmatched_frame(rx_index, frame, frame_length);
                }
            }
            timer_wait_ms(1u);
        }
    }
    if (!established) return false;

    /* One bounded request segment; this client does not implement TCP options,
       window scaling, fragmentation reassembly, or concurrent sockets. */
    if (!tcp_send_segment(route.interface_index, destination_mac,
                          iface.ipv4, destination_ip, local_port,
                          destination_port, send_next, receive_next,
                          XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH,
                          request, request_length))
        return false;
    send_next += (uint32_t)request_length;

    uint64_t overall_start = timer_get_ms();
    uint64_t last_activity = overall_start;
    uint64_t last_request_tx = overall_start;
    unsigned request_retries = 0u;
    bool peer_finished = false;
    bool request_acked = false;
    *response_length = 0u;

    while (timer_get_ms() - overall_start < timeout_ms) {
        size_t frame_length = 0u;
        uint8_t rx_index = 0u;
        if (net_receive(frame, sizeof(frame), &frame_length, &rx_index)) {
            xa_net_tcp_view_t tcp;
            if (tcp_frame_matches(frame, frame_length, destination_ip,
                                  iface.ipv4, destination_port, local_port, &tcp)) {
                /* This implementation has one outstanding request segment.
                   Do not accept payload or resets from a segment that does not
                   acknowledge exactly the bytes we have sent. */
                if ((tcp.flags & XA_NET_TCP_FLAG_ACK) == 0u ||
                    tcp.acknowledgement != send_next)
                    continue;
                last_activity = timer_get_ms();
                if ((tcp.flags & XA_NET_TCP_FLAG_RST) != 0u) return false;
                request_acked = true;

                bool need_ack = false;
                if (tcp.payload_length != 0u) {
                    if (tcp.sequence == receive_next) {
                        if (tcp.payload_length > response_capacity - *response_length)
                            return false;
                        for (size_t i = 0u; i < tcp.payload_length; ++i)
                            response[*response_length + i] = tcp.payload[i];
                        *response_length += tcp.payload_length;
                        receive_next += (uint32_t)tcp.payload_length;
                    }
                    /* ACK duplicates and out-of-order data without accepting it. */
                    need_ack = true;
                }
                if ((tcp.flags & XA_NET_TCP_FLAG_FIN) != 0u) {
                    uint32_t fin_sequence = tcp.sequence + (uint32_t)tcp.payload_length;
                    if (fin_sequence == receive_next) {
                        ++receive_next;
                        peer_finished = true;
                    }
                    need_ack = true;
                }
                if (need_ack && !tcp_send_segment(route.interface_index, destination_mac,
                                                  iface.ipv4, destination_ip, local_port,
                                                  destination_port, send_next, receive_next,
                                                  XA_NET_TCP_FLAG_ACK, NULL, 0u))
                    return false;
                if (peer_finished) break;
            } else {
                tcp_process_unmatched_frame(rx_index, frame, frame_length);
            }
        } else {
            uint64_t now = timer_get_ms();
            if (!request_acked && request_retries < 2u &&
                now - last_request_tx >= TCP_RETRANSMIT_MS) {
                if (!tcp_send_segment(route.interface_index, destination_mac,
                                      iface.ipv4, destination_ip, local_port,
                                      destination_port, send_next - (uint32_t)request_length,
                                      receive_next,
                                      XA_NET_TCP_FLAG_ACK | XA_NET_TCP_FLAG_PSH,
                                      request, request_length))
                    return false;
                last_request_tx = now;
                ++request_retries;
            }
            if (*response_length != 0u && now - last_activity >= TCP_IDLE_CLOSE_MS)
                break;
            timer_wait_ms(1u);
        }
    }

    if (*response_length == 0u) return false;

    /* Best-effort orderly close after peer FIN or an idle close-delimited body. */
    if (!tcp_send_segment(route.interface_index, destination_mac,
                          iface.ipv4, destination_ip, local_port,
                          destination_port, send_next, receive_next,
                          XA_NET_TCP_FLAG_FIN | XA_NET_TCP_FLAG_ACK,
                          NULL, 0u))
        return false;
    ++send_next;
    uint64_t close_start = timer_get_ms();
    while (timer_get_ms() - close_start < 500u) {
        size_t frame_length = 0u;
        uint8_t rx_index = 0u;
        if (net_receive(frame, sizeof(frame), &frame_length, &rx_index)) {
            xa_net_tcp_view_t tcp;
            if (tcp_frame_matches(frame, frame_length, destination_ip,
                                  iface.ipv4, destination_port, local_port, &tcp)) {
                if ((tcp.flags & XA_NET_TCP_FLAG_ACK) != 0u &&
                    tcp.acknowledgement == send_next)
                    break;
            } else {
                tcp_process_unmatched_frame(rx_index, frame, frame_length);
            }
        }
        timer_wait_ms(1u);
    }
    return true;
}

bool xa_net_udp_exchange(uint8_t index,const uint8_t source_ip[4],const uint8_t destination_ip[4],
                         const uint8_t destination_mac[6],uint16_t source_port,uint16_t destination_port,
                         const void *payload,size_t payload_length,uint8_t *response,size_t response_capacity,
                         size_t *response_length,uint8_t response_source_ip[4],uint32_t timeout_ms) {
    if(source_ip==NULL||destination_ip==NULL||destination_mac==NULL||payload==NULL||
       response==NULL||response_length==NULL||timeout_ms==0u||!xa_net_is_interface_up(index)) return false;
    uint8_t udp[1500],frame[NET_FRAME_MAX]; size_t udp_len=0u;
    if(!build_udp_payload((const uint8_t *)payload,payload_length,source_port,destination_port,udp,sizeof(udp),&udp_len)) return false;
    if(!send_ipv4_frame(index,destination_mac,source_ip,destination_ip,17u,udp,udp_len)) return false;
    uint64_t started=timer_get_ms();
    while(timer_get_ms()-started<timeout_ms) {
        size_t frame_len=0u; uint8_t rx_index=0u;
        if(net_receive(frame,sizeof(frame),&frame_len,&rx_index)) {
            xa_net_ethernet_view_t eth;
            if(xa_net_parse_ethernet(frame,frame_len,&eth)==XA_NET_OK && eth.ether_type==0x0800u) {
                xa_net_ipv4_view_t ip; xa_net_udp_view_t u;
                if(xa_net_parse_ipv4(eth.payload,eth.payload_length,&ip)==XA_NET_OK&&ip.protocol==17u&&
                   xa_net_parse_udp(&ip,&u)==XA_NET_OK) {
                    bool dhcp_broadcast = bytes_zero(source_ip, 4u) &&
                        destination_ip[0] == 255u && destination_ip[1] == 255u &&
                        destination_ip[2] == 255u && destination_ip[3] == 255u;
                    bool source_matches = ip_equal(ip.source, destination_ip) ||
                        (dhcp_broadcast && ip.source[0] != 0u && ip.source[0] < 224u);
                    bool destination_matches = ip_equal(ip.destination, source_ip) ||
                        (dhcp_broadcast && (ip.destination[0] == 255u || bytes_zero(ip.destination, 4u)));
                    if(u.destination_port==source_port&&u.source_port==destination_port&&
                       source_matches&&destination_matches) {
                    if(u.payload_length>response_capacity) return false;
                    for(size_t i=0;i<u.payload_length;++i) response[i]=u.payload[i];
                    *response_length=u.payload_length;
                    if(response_source_ip!=NULL) for(size_t i=0;i<4u;++i) response_source_ip[i]=ip.source[i];
                    return true;
                    }
                }
            }
            handle_frame(rx_index,frame,frame_len);
        }
        timer_wait_ms(1u);
    }
    return false;
}
