#ifndef XA_DNS_H
#define XA_DNS_H

#include <stdbool.h>
#include <stdint.h>

bool xa_dns_lookup(const char *name,const uint8_t server[4],uint8_t address[4],uint32_t timeout_ms);

#endif
