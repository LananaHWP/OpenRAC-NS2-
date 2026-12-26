/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The direct links of a campaign online (openrac/net_p2p.h) under its link (coop_link.h): the pads go
 * straight from player to player wherever their routers let a pair meet, and the link's own way (the
 * server's room) carries them where they do not, or when a direct way has been quiet for a moment. The
 * offers that tell the players where each may be reached travel on the link's control channel.
 *
 * OPENRAC_RAC4_COOP_DIRECT=off leaves it all to the link; OPENRAC_RAC4_COOP_STUN and _PORT choose the
 * STUN servers and the port. One per program: this player's. Game thread only. */
#ifndef OPENRAC_RAC4_COOP_DIRECT_H
#define OPENRAC_RAC4_COOP_DIRECT_H

#include <stddef.h>
#include <stdint.h>

#include "coop_link.h"
#include "coop_step.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The first byte of an offer on the control channel. Neither the room's messages (0x40 to 0x42) nor
 * the game's (below 0x40) have it. */
#define COOP_DIRECT_OFFER 0x70

/* Sends `bytes` to `seat` on the control channel; returns 0 when it could not. */
typedef int (*coop_direct_say)(int seat, const uint8_t* bytes, size_t size);

/* Each turn of the net. `room` is the same number in every program of the room, `own` this seat,
 * `here` the seats whose players are linked (this one's with them), `session` a number for each seat's
 * player: a new one is told again. With `room` 0 the links close. */
void coop_direct_tick(
    uint32_t room, int own, unsigned here, const int32_t session[COOP_SEATS], coop_direct_say say
);
void coop_direct_close(void);

/* A message of the control channel. Returns 1 when it was an offer, which it took. */
int coop_direct_message(int from, const uint8_t* body, size_t size);

/* Sends pads straight to `to` (COOP_ALL for every other in `here`) wherever there is a way. Returns 1
 * when that reached all of them on ways heard from just now, so the link need not carry them too. */
int coop_direct_send(int to, unsigned here, const uint8_t* bytes, size_t size);
/* The next pads that came directly from a seat of `here`, their size; 0 for none. */
size_t coop_direct_receive(int* from, unsigned here, uint8_t bytes[COOP_STATE_MOST]);
int coop_direct_pending(void);
/* Waits up to `ms` for a direct packet. Returns 0 at once when there are no direct links. */
int coop_direct_wait(int ms);

/* The seats there is a direct way to, a bit each. */
unsigned coop_direct_reached(void);
/* For tests: a bad network on the direct links, kept for sockets opened later too (openrac_p2p_impair:
 * `loss` of 1000 dropped, `delay` and up to `jitter` more ms). */
void coop_direct_impair(int loss, int delay, int jitter);

#ifdef __cplusplus
}
#endif

#endif
