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

/* A socket for seat `own` of the room `room` (packets of another room are dropped), or for a player
 * who joins by a code, OPENRAC_P2P_NO_SEAT. `stun` lists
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

/* ---- Joining by a code, with no server ----
 *
 * A player who hosts opens his socket with a seat, a player who joins with OPENRAC_P2P_NO_SEAT. Both
 * open the same door, a key made from a secret that a code carries from one to the other. The joiner
 * knocks at the places the code names: each knock carries his offer, sealed with the door's key. The host
 * gives him a seat, and the seat carries the host's offer back the same way; from then on the two are
 * peers as above. The secret also makes the room's number. */
#define OPENRAC_P2P_NO_SEAT (-1)
#define OPENRAC_P2P_DOOR_SECRET_MOST 32

/* The door's key and the room's number, from the code's secret. */
uint32_t openrac_p2p_door_room(const uint8_t* secret, size_t size);
void openrac_p2p_door(openrac_p2p* p, const uint8_t* secret, size_t size);
/* The joiner: knocks at `address` (network order) and `port` from now on, until he has a seat. A
 * broadcast address finds a host on this network. Four places at the most. */
void openrac_p2p_knock(openrac_p2p* p, uint32_t address, uint16_t port);
/* His seat once the host gave him one; OPENRAC_P2P_NO_SEAT before. */
int openrac_p2p_seat(const openrac_p2p* p);
/* The seat of the host that gave it; OPENRAC_P2P_NO_SEAT before. A host's own seat need not be 0. */
int openrac_p2p_seat_giver(const openrac_p2p* p);
/* The host: a knock that waits for a seat, its number (the same for the same joiner); 0 for none. */
uint32_t openrac_p2p_knocked(const openrac_p2p* p);
/* Gives the knock `knock` the seat `seat` (his offer is taken as that seat's), or refuses it with -1. */
int openrac_p2p_admit(openrac_p2p* p, uint32_t knock, int seat, int64_t now);
/* The host: sends to `address` and `port` for a while, so that his own router lets a joiner who
 * cannot reach him otherwise in (the joiner's reply code names that place). */
void openrac_p2p_knock_back(openrac_p2p* p, uint32_t address, uint16_t port, int64_t now);
/* The outside place a STUN server saw, network order; 0 while not known. */
int openrac_p2p_outside_place(const openrac_p2p* p, uint32_t* address, uint16_t* port);
/* Random bytes fit for a secret. Returns 0 when there are none. */
int openrac_p2p_random(void* out, size_t size);
/* The LAN address this socket is reached at, network order; 0 for none. */
uint32_t openrac_p2p_lan(const openrac_p2p* p);

/* For tests: a bad network on what this socket sends. `loss` of every 1000 datagrams are dropped, and
 * each one that goes waits `delay` ms and up to `jitter` ms more (so some overtake others). 0, 0, 0
 * for none. */
void openrac_p2p_impair(openrac_p2p* p, int loss, int delay, int jitter);
/* A relay (openrac/net_relay.h) at `name`, "host" or "host:port", for the peers no direct way
 * reaches: each offer names a place through it as well, and a direct way that answers is always
 * preferred. 0 when the name is not known. A host (seat 0 at the open) answers for the room. */
int openrac_p2p_use_relay(openrac_p2p* p, const char* name);
/* This socket answers for the room's host at the relay from now on (one who took the host's place). */
void openrac_p2p_relay_host(openrac_p2p* p, int on);
/* A joiner also knocks at every address of the network of `lan` (network order; the 254 of its last
 * number), a few at a time, for a host on it that hears no broadcast. */
void openrac_p2p_knock_network(openrac_p2p* p, uint32_t lan, uint16_t port);
/* A joiner also knocks at the room's host through the relay. */
void openrac_p2p_knock_relay(openrac_p2p* p);
/* Whether `seat` is reached through the relay now. */
int openrac_p2p_relayed(const openrac_p2p* p, int seat);

/* For tests: this socket acts as behind a port-restricted router, which lets in only datagrams from
 * places it has sent to; 2 for a strict one (two such meet only through a relay: it lets in the relay
 * alone). 0 for none. */
void openrac_p2p_behind_router(openrac_p2p* p, int on);

#ifdef __cplusplus
}
#endif

#endif
