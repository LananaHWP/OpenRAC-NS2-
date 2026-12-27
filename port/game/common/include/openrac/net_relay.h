/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * A relay for players whose routers let no direct way through: a UDP program anyone may run where a
 * port is open (a friend's computer, a small server). It forwards datagrams between the sockets of a
 * room and reads none of them: what players send each other is sealed end to end (net_p2p.h).
 *
 * Every datagram through it begins with a head:
 *
 *   u32 OPENRAC_RELAY_MAGIC, u32 room, u16 from, u16 to
 *
 * `from` and `to` are tags a socket picks for itself in its room; the host of a room takes
 * openrac_relay_host_tag(room), so a joiner who knows the room finds him. The relay keeps where each
 * (room, tag) was last heard from and sends a datagram on to the one its `to` names, head and all. A
 * `to` of 0 only says "here I am". Places not heard for a minute are forgotten. */
#ifndef OPENRAC_NET_RELAY_H
#define OPENRAC_NET_RELAY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRAC_RELAY_MAGIC 0x4F524C59u /* "ORLY" */
#define OPENRAC_RELAY_HEAD 12u
#define OPENRAC_RELAY_PORT 47341

typedef struct openrac_relay openrac_relay;

/* The host's tag in `room`: never 0. */
uint16_t openrac_relay_host_tag(uint32_t room);

/* Opens a relay on `port` (0 for any) of every address. NULL when the port cannot be had. */
openrac_relay* openrac_relay_open(int port);
/* Forwards what came, and forgets places gone quiet. Returns the datagrams it sent on. */
int openrac_relay_tick(openrac_relay* r, int64_t now);
/* Waits up to `ms` for a datagram. */
void openrac_relay_wait(openrac_relay* r, int ms);
int openrac_relay_port(const openrac_relay* r);
void openrac_relay_close(openrac_relay* r);

#ifdef __cplusplus
}
#endif

#endif
