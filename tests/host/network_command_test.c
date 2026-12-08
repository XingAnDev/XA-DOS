#include "xa.h"
#include "xa_dhcp.h"
#include "xa_dns.h"
#include "xa_http.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"
#include "xa_shell_cmd.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static char output[2048];
static size_t output_length;
static bool mock_dma_quarantined;
static bool mock_net_start_result = true;
static char captured_download_url[600];
static char captured_download_name[48];
static unsigned download_calls;

void terminal_write(const char *text) {
    if (text == NULL) return;
    while (*text != '\0' && output_length + 1u < sizeof(output))
        output[output_length++] = *text++;
    output[output_length] = '\0';
}
void terminal_write_u64(uint64_t value) { (void)value; }
void terminal_putc(char c) {
    if (output_length + 1u < sizeof(output)) {
        output[output_length++] = c;
        output[output_length] = '\0';
    }
}
void terminal_newline(void) { terminal_putc('\n'); }

void xa_net_show_interfaces(void) {}
void xa_net_show_routes(void) {}
bool xa_net_start(void) { return mock_net_start_result; }
void xa_net_stop(void) {}
bool xa_rtl8139_is_dma_quarantined(void) { return mock_dma_quarantined; }
bool xa_net_ping_ipv4(const uint8_t ip[4], uint32_t timeout, uint32_t *elapsed) {
    (void)ip; (void)timeout; (void)elapsed; return false;
}
bool xa_net_udp_exchange(uint8_t index, const uint8_t src[4], const uint8_t dst[4],
                         const uint8_t mac[6], uint16_t sp, uint16_t dp,
                         const void *payload, size_t payload_len,
                         uint8_t *response, size_t capacity, size_t *response_len,
                         uint8_t response_src[4], uint32_t timeout) {
    (void)index; (void)src; (void)dst; (void)mac; (void)sp; (void)dp;
    (void)payload; (void)payload_len; (void)response; (void)capacity;
    (void)response_len; (void)response_src; (void)timeout; return false;
}
bool xa_dhcp_configure(uint8_t index, uint32_t timeout) {
    (void)index; (void)timeout; return false;
}
bool xa_dhcp_get_dns(uint8_t out[4]) { (void)out; return false; }
bool xa_dns_lookup(const char *name, const uint8_t server[4], uint8_t out[4], uint32_t timeout) {
    (void)name; (void)server; (void)out; (void)timeout; return false;
}

static void reset_output(void) { output_length = 0u; output[0] = '\0'; }

int main(void) {
    xa_net_state_init();
    const uint8_t mac[6] = {0x02u, 0x58u, 0x41u, 0x00u, 0x00u, 0x10u};
    int registered = xa_netif_register("eth0", mac, 1500u);
    assert(registered == 0);
    assert(xa_netif_set_up(0u, true));

    char static_config[] = "eth0 inet 192.168.10.20 netmask 255.255.255.0 gateway 192.168.10.1";
    assert(xa_shell_network_command("ifconfig", static_config));
    xa_netif_t iface;
    assert(xa_netif_get(0u, &iface) && iface.has_ipv4);
    assert(memcmp(iface.ipv4, "\xC0\xA8\x0A\x14", 4u) == 0);
    assert(xa_net_route_count() == 2u);

    const uint8_t remote[4] = {8u, 8u, 8u, 8u};
    xa_net_route_t selected;
    uint8_t next_hop[4];
    assert(xa_net_route_lookup(remote, &selected, next_hop));
    assert(selected.prefix_length == 0u);
    assert(memcmp(next_hop, "\xC0\xA8\x0A\x01", 4u) == 0);

    reset_output();
    char bad_config[] = "eth0 inet 10.0.0.2 netmask 255.0.255.0";
    assert(xa_shell_network_command("ifconfig", bad_config));
    assert(strstr(output, "INVALID STATIC IPV4 CONFIGURATION") != NULL);
    assert(xa_netif_get(0u, &iface));
    assert(memcmp(iface.ipv4, "\xC0\xA8\x0A\x14", 4u) == 0);
    assert(xa_net_route_count() == 2u);

    reset_output();
    char route_add[] = "add 10.20.0.0/16 192.168.10.1 eth0";
    assert(xa_shell_network_command("route", route_add));
    assert(strstr(output, "ROUTE ADDED") != NULL);
    const uint8_t other[4] = {10u, 20u, 9u, 8u};
    assert(xa_net_route_lookup(other, &selected, next_hop));
    assert(selected.prefix_length == 16u);

    reset_output();
    char net_start_upper[] = "START";
    mock_net_start_result = true;
    assert(xa_shell_network_command("net", net_start_upper));
    assert(strstr(output, "NETWORK DRIVER STARTED") != NULL);
    assert(strstr(output, "USAGE:") == NULL);

    reset_output();
    char net_start_with_index[] = "START 1";
    assert(xa_shell_network_command("net", net_start_with_index));
    assert(strstr(output, "USAGE: NET START | NET STOP") != NULL);

    reset_output();
    char net_stop_upper[] = "STOP";
    assert(xa_shell_network_command("net", net_stop_upper));
    assert(strstr(output, "PCI BUS MASTERING DISABLED") != NULL);
    assert(strstr(output, "USAGE:") == NULL);

    reset_output();
    mock_dma_quarantined = true;
    mock_net_start_result = false;
    char net_start_quarantined[] = "START";
    assert(xa_shell_network_command("net", net_start_quarantined));
    assert(strstr(output, "REBOOT REQUIRED") != NULL);
    assert(strstr(output, "USAGE:") == NULL);

    char download_args[] = "HTTP://Example.COM/Dir/MixedCase.BIN SaveAs.BIN";
    assert(xa_shell_network_command("download", download_args));
    assert(download_calls == 1u);
    assert(strcmp(captured_download_url, "HTTP://Example.COM/Dir/MixedCase.BIN") == 0);
    assert(strcmp(captured_download_name, "SaveAs.BIN") == 0);

    char http_args[] = "GET http://Example.COM/Path/CaseSensitive?q=MiXeD Output.BIN";
    assert(xa_shell_network_command("http", http_args));
    assert(download_calls == 2u);
    assert(strcmp(captured_download_url, "http://Example.COM/Path/CaseSensitive?q=MiXeD") == 0);
    assert(strcmp(captured_download_name, "Output.BIN") == 0);

    puts("case-insensitive network commands, case-preserved HTTP URLs, ifconfig, route, and DMA-stop reporting tests: PASS");
    return 0;
}

const char *xa_net_driver_name(void) { return "TEST NIC"; }

bool xa_net_driver_is_dma_quarantined(void) { return mock_dma_quarantined; }

bool xa_net_driver_link_up(void) { return true; }

const char *xa_e1000_last_error(void) { return "test stub"; }

bool xa_http_download(const char *url, const char *filename) {
    size_t i = 0u;
    if (url == NULL || filename == NULL) return false;
    while (url[i] != '\0' && i + 1u < sizeof(captured_download_url)) {
        captured_download_url[i] = url[i];
        ++i;
    }
    captured_download_url[i] = '\0';
    i = 0u;
    while (filename[i] != '\0' && i + 1u < sizeof(captured_download_name)) {
        captured_download_name[i] = filename[i];
        ++i;
    }
    captured_download_name[i] = '\0';
    ++download_calls;
    return true;
}
