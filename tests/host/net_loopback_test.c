#include "xa.h"
#include "xa_net_stack.h"
#include "xa_net_state.h"
#include "xa_rtl8139.h"
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static uint64_t fake_ms;
static bool driver_started;

uint64_t timer_get_ms(void) { return fake_ms++; }
void timer_wait_ms(uint32_t milliseconds) { fake_ms += milliseconds; }
void terminal_write(const char *text) { (void)text; }
void terminal_write_u64(uint64_t value) { (void)value; }
void terminal_putc(char value) { (void)value; }
void terminal_newline(void) {}

bool xa_rtl8139_start(void) { driver_started = true; return false; }
void xa_rtl8139_stop(void) { driver_started = false; }
bool xa_rtl8139_is_up(void) { return driver_started; }
bool xa_rtl8139_get_mac(uint8_t mac[6]) { (void)mac; return false; }
bool xa_rtl8139_send(const void *frame, size_t length) { (void)frame; (void)length; return false; }
bool xa_rtl8139_receive(void *frame, size_t capacity, size_t *length_out) {
    (void)frame; (void)capacity; (void)length_out; return false;
}

int main(void) {
    xa_net_init();
    uint8_t loopback[4] = {127u, 0u, 0u, 1u};
    uint32_t elapsed = 0u;
    assert(xa_net_ping_ipv4(loopback, 100u, &elapsed));
    assert(!driver_started); /* Loopback does not start or require a physical NIC. */

    uint8_t index = 0u;
    xa_netif_t iface;
    assert(xa_netif_get_by_name("lo", &index, &iface));
    assert(iface.up && iface.has_ipv4);
    assert(iface.rx_packets == 2u && iface.tx_packets == 2u);

    assert(!xa_net_ping_ipv4((const uint8_t[]){192u, 0u, 2u, 1u}, 10u, &elapsed));
    puts("IPv4/ICMP loopback ping and no-autostart network policy tests: PASS");
    return 0;
}

bool xa_e1000_start(void) { return false; }

void xa_e1000_stop(void) { }

bool xa_e1000_is_up(void) { return false; }

bool xa_e1000_is_dma_quarantined(void) { return false; }

bool xa_e1000_get_mac(uint8_t mac[6]) { (void)mac; return false; }

bool xa_e1000_get_link(void) { return false; }

bool xa_e1000_send(const void *frame, size_t length) { (void)frame; (void)length; return false; }

bool xa_e1000_receive(void *frame, size_t capacity, size_t *length_out) { (void)frame; (void)capacity; (void)length_out; return false; }

bool xa_rtl8139_is_dma_quarantined(void) { return false; }

const char *xa_e1000_last_error(void) { return "test stub"; }
