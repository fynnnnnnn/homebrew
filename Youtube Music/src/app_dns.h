// SPDX-License-Identifier: GPL-3.0-or-later
// Our own DNS lookup, only for the names YT Music needs and only inside this process: the console's DNS setting
// (and with it the block of Sony's update servers) stays as it is.
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// 1 when name belongs to YouTube/Google and is therefore asked at the router
int app_dns_wants(const char *name);
// Asks the router for name (A records only). 0 = found, *address in network byte order.
// The router is the address in /data/ytmusic/dns.txt if there is one, otherwise the console's default gateway, and
// if that does not answer, the .1 of the home network.
int app_dns_lookup(const char *name, uint32_t *address);
// The same with a fixed server (for tests)
int app_dns_query(uint32_t server, int port, const char *name, uint32_t *address);
#ifdef __cplusplus
}
#endif
