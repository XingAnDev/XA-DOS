#ifndef XA_DHCP_H
#define XA_DHCP_H

#include <stdbool.h>
#include <stdint.h>

bool xa_dhcp_configure(uint8_t interface_index, uint32_t timeout_ms);
bool xa_dhcp_get_dns(uint8_t address[4]);

#endif
