/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Asks the home router (UPnP Internet Gateway Device) to let a UDP port in from outside, so that a
 * player who hosts can be reached without forwarding a port by hand. All of it runs on a thread of its
 * own: finding the router (SSDP), reading its description, AddPortMapping and GetExternalIPAddress; and
 * at the end DeletePortMapping. A router without UPnP, or with it switched off, just fails. IPv4 only. */
#ifndef OPENRAC_NET_UPNP_H
#define OPENRAC_NET_UPNP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct openrac_upnp openrac_upnp;

enum {
    OPENRAC_UPNP_FAILED = -1,
    OPENRAC_UPNP_WORKING = 0,
    OPENRAC_UPNP_MAPPED = 1
};

/* Starts asking for UDP `port` outside to reach `port` at `lan` (this computer, network order). `what`
 * names the mapping in the router's list. NULL when no thread could be had. */
openrac_upnp* openrac_upnp_map(uint16_t port, uint32_t lan, const char* what);
/* Where it stands; once MAPPED, the router's outside address (network order) and port. */
int openrac_upnp_state(openrac_upnp* u, uint32_t* address, uint16_t* port);
/* Takes the mapping away again (on the thread) and lets it go. */
void openrac_upnp_close(openrac_upnp* u);

#ifdef __cplusplus
}
#endif

#endif
