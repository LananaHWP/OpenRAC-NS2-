/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Direct links between the players of a room, beside the server's. Each player has one UDP socket. It
 * learns its outside address from STUN servers, tells the others where it may be reached (its offer,
 * which the caller carries over the room), and every pair sends probes to all of each other's places at
 * once until one gets through both ways: most home routers then let the pair talk without the server.
 * Where none does, the caller goes on over the server, which is always there; so does a link that falls
 * silent. Probes go on slowly all the while, so a pair that could not meet may still do so later.
 *
 * Every packet is sealed (ChaCha20-Poly1305) with a key of its sender's, which only the room has seen:
 * nobody else can speak for a player, and a packet that comes twice is dropped. IPv4 only.
 *
 * One thread. The STUN servers' names are looked up on a thread of their own. */
#ifndef OPENRAC_NET_P2P_H
#define OPENRAC_NET_P2P_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRAC_P2P_PEERS 8
#define OPENRAC_P2P_OFFER_MOST 160
/* The largest message that goes direct; a longer one takes the server. */
#define OPENRAC_P2P_BODY_MOST 1100
/* The STUN servers when the caller names none. */
#define OPENRAC_P2P_STUN_DEFAULT "stun.cloudflare.com:3478,stun.l.google.com:19302"

typedef struct openrac_p2p openrac_p2p;

/* A socket for seat `own` of the room `room` (packets of another room are dropped). `stun` lists
 * "host:port" separated by commas; NULL for the default, "" or "off" for none. `port` 0 takes any.
 * NULL when no socket could be had. */
openrac_p2p* openrac_p2p_open(uint32_t room, int own, const char* stun, int port);
void openrac_p2p_close(openrac_p2p* p);

/* Reads what came, answers it, and sends what is due. Often: each frame, and while waiting. */
void openrac_p2p_tick(openrac_p2p* p, int64_t now);
/* Waits until a packet is here, `ms` at the most. */
void openrac_p2p_wait(openrac_p2p* p, int ms);

/* Changes whenever the offer does (an outside address was learned): then it goes to all again. */
uint32_t openrac_p2p_revision(const openrac_p2p* p);
/* This player's offer, its size. */
size_t openrac_p2p_offer(const openrac_p2p* p, uint8_t out[OPENRAC_P2P_OFFER_MOST]);
/* Another's offer. Returns 0 for one that is broken, of another room, or claims another seat. */
int openrac_p2p_take_offer(
    openrac_p2p* p, int seat, const uint8_t* offer, size_t size, int64_t now
);
/* The player of `seat` is gone: nothing more of his is taken. */
void openrac_p2p_forget(openrac_p2p* p, int seat);

/* Whether `seat` can be reached directly at this time. */
int openrac_p2p_direct(const openrac_p2p* p, int seat, int64_t now);
/* Milliseconds since `seat` was last heard directly, -1 for never. */
int openrac_p2p_heard_ms(const openrac_p2p* p, int seat, int64_t now);
/* The time there and back, in milliseconds, -1 while not known. */
int openrac_p2p_rtt(const openrac_p2p* p, int seat);
/* Sends a message to `seat` directly. Returns 0 when there is no such way. */
int openrac_p2p_send(openrac_p2p* p, int seat, const uint8_t* body, size_t size, int64_t now);
/* How many messages came directly and were not taken yet. */
int openrac_p2p_pending(const openrac_p2p* p);
/* The next message that came directly: its size, with the sender's seat; 0 for none. */
size_t openrac_p2p_receive(openrac_p2p* p, int* seat, uint8_t* out, size_t room);

/* This socket's outside address as a STUN server saw it, "a.b.c.d:port"; "" while not known. */
void openrac_p2p_outside(const openrac_p2p* p, char out[24]);
/* The socket's port here. */
int openrac_p2p_port(const openrac_p2p* p);

/* For tests: a bad network on what this socket sends. `loss` of every 1000 datagrams are dropped, and
 * each one that goes waits `delay` ms and up to `jitter` ms more (so some overtake others). 0, 0, 0
 * for none. */
void openrac_p2p_impair(openrac_p2p* p, int loss, int delay, int jitter);

#ifdef __cplusplus
}
#endif

#endif
