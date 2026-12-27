/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See coop_direct.h. */
#include "coop_direct.h"

#include <stdlib.h>
#include <string.h>

#include "mp_log.h"
#include "mp_protocol.h"
#include "openrac/host_env.h"
#include "openrac/net_frame.h"
#include "openrac/net_p2p.h"

/* A direct way heard from so recently carries the pads alone; an older one has the link's beside it. */
#define FRESH_MS 300
/* After a socket could not be had, the next try. */
#define RETRY_MS 5000

static struct {
    openrac_p2p* p2p;
    uint32_t room;
    int own;
    int64_t failed;
    uint32_t offered; /* the offer's revision that the seats of `told` have */
    unsigned told;
    int32_t told_session[COOP_SEATS];
    unsigned reached; /* the seats with a way, as the log last said */
    /* The last offer of each, kept until a socket is here to take it. */
    uint8_t their[COOP_SEATS][OPENRAC_P2P_OFFER_MOST];
    size_t their_size[COOP_SEATS];
    /* A test's bad network. */
    int loss, delay, jitter;
} d;

static int wanted(void) {
    const char* on = openrac_env_string("OPENRAC_RAC4_COOP_DIRECT");

    return on == NULL || strcmp(on, "off") != 0;
}

void coop_direct_close(void) {
    if (d.p2p != NULL) {
        openrac_p2p_close(d.p2p);
        rac4_mp_log("coop direct: closed");
    }

    d.p2p = NULL;
    d.told = 0;
    d.reached = 0;
}

int coop_direct_message(int from, const uint8_t* body, size_t size) {
    if (size < 2 || body[0] != COOP_DIRECT_OFFER) {
        return 0;
    }
    if (from < 0 || from >= COOP_SEATS || size - 1 > OPENRAC_P2P_OFFER_MOST) {
        return 1;
    }

    memcpy(d.their[from], body + 1, size - 1);
    d.their_size[from] = size - 1;

    if (d.p2p != NULL && from != d.own) {
        openrac_p2p_take_offer(d.p2p, from, body + 1, size - 1, openrac_net_ms());
    }

    return 1;
}

/* Tells the seats in `seats` where this player may be reached. */
static void tell(unsigned seats, const int32_t session[COOP_SEATS], coop_direct_say say) {
    uint8_t message[1 + OPENRAC_P2P_OFFER_MOST];
    const size_t size = 1 + openrac_p2p_offer(d.p2p, message + 1);

    message[0] = COOP_DIRECT_OFFER;

    for (int seat = 0; seat < COOP_SEATS; seat++) {
        if ((seats & 1u << seat) && say(seat, message, size)) {
            d.told |= 1u << seat;
            d.told_session[seat] = session[seat];
        }
    }
}

static int open_socket(uint32_t room, int own, int64_t now) {
    const char* port = openrac_env_string("OPENRAC_RAC4_COOP_PORT");

    if (d.failed != 0 && now - d.failed < RETRY_MS) {
        return 0;
    }

    d.p2p = openrac_p2p_open(room, own, openrac_env_string("OPENRAC_RAC4_COOP_STUN"), port ? atoi(port) : 0);
    d.failed = d.p2p == NULL ? now : 0;

    if (d.p2p == NULL) {
        rac4_mp_log("coop direct: no socket");
        return 0;
    }

    d.room = room;
    d.own = own;
    d.told = 0;
    d.reached = 0;
    d.offered = openrac_p2p_revision(d.p2p);
    openrac_p2p_impair(d.p2p, d.loss, d.delay, d.jitter);
    rac4_mp_log("coop direct: open on port %d", openrac_p2p_port(d.p2p));

    for (int seat = 0; seat < COOP_SEATS; seat++) {
        if (d.their_size[seat] != 0 && seat != own) {
            openrac_p2p_take_offer(d.p2p, seat, d.their[seat], d.their_size[seat], now);
        }
    }

    return 1;
}

void coop_direct_tick(
    uint32_t room, int own, unsigned here, const int32_t session[COOP_SEATS], coop_direct_say say
) {
    const int64_t now = openrac_net_ms();

    if (room == 0 || own < 0 || own >= COOP_SEATS || !wanted()) {
        coop_direct_close();
        memset(d.their_size, 0, sizeof d.their_size);
        return;
    }
    if (d.p2p != NULL && (d.room != room || d.own != own)) {
        coop_direct_close();
    }
    if (d.p2p == NULL && !open_socket(room, own, now)) {
        return;
    }

    openrac_p2p_tick(d.p2p, now);

    const unsigned others = here & ~(1u << own) & ((1u << COOP_SEATS) - 1u);
    unsigned untold = 0, reached = 0;

    for (int seat = 0; seat < COOP_SEATS; seat++) {
        const unsigned bit = 1u << seat;

        if (!(others & bit)) {
            /* Gone, or another's seat now: what the last one said goes. */
            if (d.told & bit) {
                openrac_p2p_forget(d.p2p, seat);
                d.their_size[seat] = 0;
            }

            d.told &= ~bit;
            continue;
        }
        if (!(d.told & bit) || d.told_session[seat] != session[seat]) {
            untold |= bit;
        }
        if (openrac_p2p_direct(d.p2p, seat, now)) {
            reached |= bit;
        }
    }

    if (openrac_p2p_revision(d.p2p) != d.offered) {
        char outside[24];

        d.offered = openrac_p2p_revision(d.p2p);
        untold = others;
        openrac_p2p_outside(d.p2p, outside);
        /* Only this computer's log: whether a STUN server answered through the router. */
        rac4_mp_log("coop direct: seen from outside as %s", outside[0] ? outside : "(unknown)");
    }
    if (untold != 0) {
        tell(untold, session, say);
    }
    if (reached != d.reached) {
        for (int seat = 0; seat < COOP_SEATS; seat++) {
            const unsigned bit = 1u << seat;

            if ((reached ^ d.reached) & bit) {
                rac4_mp_log(
                    "coop direct: seat %d %s (%d ms)", seat, reached & bit ? "direct" : "by the link",
                    openrac_p2p_rtt(d.p2p, seat)
                );
            }
        }

        d.reached = reached;
    }
}

int coop_direct_send(int to, unsigned here, const uint8_t* bytes, size_t size) {
    const int64_t now = openrac_net_ms();
    const unsigned others = d.p2p != NULL ? here & ~(1u << d.own) & ((1u << COOP_SEATS) - 1u) : 0;
    const unsigned wanted_seats = to == COOP_ALL ? others : to >= 0 && to < COOP_SEATS ? others & 1u << to : 0;
    unsigned fresh = 0;

    if (wanted_seats == 0) {
        return 0;
    }

    for (int seat = 0; seat < COOP_SEATS; seat++) {
        if ((wanted_seats & 1u << seat) && openrac_p2p_send(d.p2p, seat, bytes, size, now)) {
            const int quiet = openrac_p2p_heard_ms(d.p2p, seat, now);

            fresh |= quiet >= 0 && quiet < FRESH_MS ? 1u << seat : 0;
        }
    }

    return fresh == wanted_seats;
}

size_t coop_direct_receive(int* from, unsigned here, uint8_t bytes[COOP_STATE_MOST]) {
    size_t size;

    while (d.p2p != NULL && (size = openrac_p2p_receive(d.p2p, from, bytes, COOP_STATE_MOST)) != 0) {
        /* Only pads go this way, and only from a player who is linked. */
        if (size >= MP_COOP_INPUT_LEAST && size <= MP_COOP_INPUT_MOST && *from != d.own
            && *from >= 0 && *from < COOP_SEATS && (here & 1u << *from)) {
            return size;
        }
    }

    return 0;
}

int coop_direct_pending(void) {
    return openrac_p2p_pending(d.p2p);
}

int coop_direct_wait(int ms) {
    if (d.p2p == NULL) {
        return 0;
    }

    openrac_p2p_wait(d.p2p, ms);

    return 1;
}

unsigned coop_direct_reached(void) {
    return d.reached;
}

void coop_direct_impair(int loss, int delay, int jitter) {
    if (loss == d.loss && delay == d.delay && jitter == d.jitter) {
        return;
    }

    d.loss = loss;
    d.delay = delay;
    d.jitter = jitter;
    openrac_p2p_impair(d.p2p, loss, delay, jitter);
}
