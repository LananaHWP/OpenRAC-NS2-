/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See coop_online.h. */
#include "coop_online.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "mp_front_live.h"
#include "mp_log.h"
#include "mp_net.h"
#include "openrac/host_env.h"
#include "openrac/net_frame.h"
#include "openrac/net_p2p.h"
#include "skin_model.h"

/* The longest load of a level, in seconds: so long the server waits for an answer. */
#define LOAD_SECONDS 120
/* A message of the room's control channel that is a direct link's offer (openrac/net_p2p.h). Neither the
 * room (from COOP_ROOM_FIRST to SAY_START) nor the game (below COOP_ROOM_FIRST) has this byte. */
#define DIRECT_OFFER 0x70
/* A direct way heard from so recently carries the pads alone; an older one has the server's beside it. */
#define DIRECT_FRESH_MS 300
/* After a socket could not be had, the next try. */
#define DIRECT_RETRY_MS 5000

static struct {
    int ready; /* the room below is made */
    struct coop_room room;
    int unwanted; /* the player gave up the room that is on its way */
    int loading;  /* the server was told of a load */
    int back;
    enum rac4_coop_trouble trouble;
    int reason;

    /* The direct links of the room's players: the server carries the pads only where these do not. */
    struct {
        openrac_p2p* p2p;
        uint32_t room;
        int own;
        int64_t failed;
        uint32_t offered;                  /* the offer's revision that the seats of `told` have */
        unsigned told;
        int32_t told_session[COOP_ROOM_SEATS];
        unsigned reached;                  /* the seats with a way, as the log last said */
        uint8_t their[COOP_ROOM_SEATS][OPENRAC_P2P_OFFER_MOST]; /* the last offer of each, kept until */
        size_t their_size[COOP_ROOM_SEATS];                     /* a socket is here to take it */
    } direct;
} g;

static void trouble(enum rac4_coop_trouble what, int reason) {
    g.trouble = what;
    g.reason = reason;
}

/* ---- The direct links ---- */

static int direct_wanted(void) {
    const char* on = openrac_env_string("OPENRAC_RAC4_COOP_DIRECT");

    return on == NULL || strcmp(on, "off") != 0;
}

/* The room's number for the links, the same in every program of the room: FNV-1a of its code. */
static uint32_t direct_room(const char* code) {
    uint32_t hash = 2166136261u;

    for (; *code != '\0'; code++) {
        hash = (hash ^ (uint8_t)*code) * 16777619u;
    }

    return hash;
}

static void direct_close(void) {
    if (g.direct.p2p != NULL) {
        openrac_p2p_close(g.direct.p2p);
        rac4_mp_log("coop direct: closed");
    }

    g.direct.p2p = NULL;
    g.direct.told = 0;
    g.direct.reached = 0;
}

static void direct_take(int seat, const uint8_t* offer, size_t size) {
    if (seat < 0 || seat >= COOP_ROOM_SEATS || size > OPENRAC_P2P_OFFER_MOST) {
        return;
    }

    memcpy(g.direct.their[seat], offer, size);
    g.direct.their_size[seat] = size;

    if (g.direct.p2p != NULL) {
        openrac_p2p_take_offer(g.direct.p2p, seat, offer, size, openrac_net_ms());
    }
}

/* Tells the seats in `seats` where this player may be reached. */
static void direct_tell(unsigned seats) {
    struct mp_client* c = rac4_mp_client();
    uint8_t message[1 + OPENRAC_P2P_OFFER_MOST];
    const size_t size = 1 + openrac_p2p_offer(g.direct.p2p, message + 1);

    message[0] = DIRECT_OFFER;

    for (int seat = 0; seat < COOP_ROOM_SEATS; seat++) {
        if ((seats & 1u << seat) && mp_client_coop_send(c, seat, MP_COOP_CONTROL, message, size)) {
            g.direct.told |= 1u << seat;
            g.direct.told_session[seat] = g.room.seat[seat].session;
        }
    }
}

/* Each turn of the net: the links follow the room, its seats and this player's outside address. */
static void direct_tick(void) {
    const struct mp_client* c = rac4_mp_client();
    const int64_t now = openrac_net_ms();

    if (c == NULL || !g.room.in || g.room.own < 0 || g.room.own >= COOP_ROOM_SEATS
        || !direct_wanted()) {
        direct_close();
        memset(g.direct.their_size, 0, sizeof g.direct.their_size);
        return;
    }

    const uint32_t room = direct_room(c->room.code);

    if (g.direct.p2p != NULL && (g.direct.room != room || g.direct.own != g.room.own)) {
        direct_close();
    }
    if (g.direct.p2p == NULL) {
        const char* port = openrac_env_string("OPENRAC_RAC4_COOP_PORT");

        if (g.direct.failed != 0 && now - g.direct.failed < DIRECT_RETRY_MS) {
            return;
        }

        g.direct.p2p = openrac_p2p_open(
            room, g.room.own, openrac_env_string("OPENRAC_RAC4_COOP_STUN"), port ? atoi(port) : 0
        );
        g.direct.failed = g.direct.p2p == NULL ? now : 0;

        if (g.direct.p2p == NULL) {
            rac4_mp_log("coop direct: no socket");
            return;
        }

        g.direct.room = room;
        g.direct.own = g.room.own;
        g.direct.told = 0;
        g.direct.offered = openrac_p2p_revision(g.direct.p2p);
        rac4_mp_log("coop direct: open on port %d", openrac_p2p_port(g.direct.p2p));

        for (int seat = 0; seat < COOP_ROOM_SEATS; seat++) {
            if (g.direct.their_size[seat] != 0 && seat != g.room.own) {
                openrac_p2p_take_offer(
                    g.direct.p2p, seat, g.direct.their[seat], g.direct.their_size[seat], now
                );
            }
        }
    }

    openrac_p2p_tick(g.direct.p2p, now);

    const unsigned others = coop_room_here(&g.room) & ~(1u << g.room.own);
    unsigned untold = 0, reached = 0;

    for (int seat = 0; seat < COOP_ROOM_SEATS; seat++) {
        const unsigned bit = 1u << seat;

        if (!(others & bit)) {
            /* Gone, or another's seat now: what the last one said goes. */
            if (g.direct.told & bit) {
                openrac_p2p_forget(g.direct.p2p, seat);
                g.direct.their_size[seat] = 0;
            }

            g.direct.told &= ~bit;
            continue;
        }
        if (!(g.direct.told & bit) || g.direct.told_session[seat] != g.room.seat[seat].session) {
            untold |= bit;
        }
        if (openrac_p2p_direct(g.direct.p2p, seat, now)) {
            reached |= bit;
        }
    }

    if (openrac_p2p_revision(g.direct.p2p) != g.direct.offered) {
        g.direct.offered = openrac_p2p_revision(g.direct.p2p);
        untold = others;
    }
    if (untold != 0) {
        direct_tell(untold);
    }
    if (reached != g.direct.reached) {
        for (int seat = 0; seat < COOP_ROOM_SEATS; seat++) {
            const unsigned bit = 1u << seat;

            if ((reached ^ g.direct.reached) & bit) {
                rac4_mp_log(
                    "coop direct: seat %d %s (%d ms)", seat, reached & bit ? "direct" : "by the server",
                    openrac_p2p_rtt(g.direct.p2p, seat)
                );
            }
        }

        g.direct.reached = reached;
    }
}

/* Sends the pads straight to every other player there is a way to. Returns 1 when that reached all for
 * whom they are on a way heard from just now, so that the server need not carry them too. */
static int direct_send(int to, const uint8_t* bytes, size_t size) {
    const int64_t now = openrac_net_ms();
    const unsigned others = coop_room_here(&g.room) & ~(1u << g.room.own);
    const unsigned wanted = to == COOP_ALL ? others : others & (to >= 0 ? 1u << to : 0);
    unsigned fresh = 0;

    if (g.direct.p2p == NULL || wanted == 0) {
        return 0;
    }

    for (int seat = 0; seat < COOP_ROOM_SEATS; seat++) {
        if ((wanted & 1u << seat) && openrac_p2p_send(g.direct.p2p, seat, bytes, size, now)) {
            const int quiet = openrac_p2p_heard_ms(g.direct.p2p, seat, now);

            fresh |= quiet >= 0 && quiet < DIRECT_FRESH_MS ? 1u << seat : 0;
        }
    }

    return fresh == wanted;
}

/* The next pads that came directly, their size; 0 for none. */
static size_t direct_receive(int* from, int* channel, uint8_t bytes[COOP_STATE_MOST]) {
    size_t size;

    while (g.direct.p2p != NULL
           && (size = openrac_p2p_receive(g.direct.p2p, from, bytes, COOP_STATE_MOST)) != 0) {
        /* Only the pads go this way, and only from a player who is in the room. */
        if (size >= MP_COOP_INPUT_LEAST && size <= MP_COOP_INPUT_MOST && *from != g.room.own
            && (coop_room_here(&g.room) & 1u << *from)) {
            *channel = COOP_INPUT;
            return size;
        }
    }

    return 0;
}

static int direct_pending(void) {
    return openrac_p2p_pending(g.direct.p2p);
}

/* ---- The client's word ---- */

static void message(int client, int channel, const uint8_t* body, size_t size) {
    if (channel == MP_COOP_CONTROL && size > 1 && body[0] == DIRECT_OFFER) {
        if (client != g.room.own) {
            direct_take(client, body + 1, size - 1);
        }
        return;
    }

    coop_room_message(&g.room, client, channel, body, size, openrac_net_ms());
}

static void refused(int reason) {
    const struct mp_client* c = rac4_mp_client();

    if (c != NULL && !c->room.in) {
        trouble(RAC4_COOP_REFUSED, reason);
    }
}

static void left(int kicked) {
    if (kicked && g.room.in) {
        trouble(RAC4_COOP_KICKED, 0);
    }
}

struct coop_room* rac4_coop_room(void) {
    if (!g.ready) {
        g.ready = 1;
        coop_room_init(&g.room);
    }

    return &g.room;
}

const char* rac4_coop_name(int seat) {
    static char names[COOP_ROOM_SEATS][MP_NAME];
    const struct mp_client* c = rac4_mp_client();
    const struct mp_member* member =
        c != NULL && g.room.in && seat >= 0 && seat < COOP_ROOM_SEATS ? mp_client_member_at(c, seat)
                                                                      : NULL;

    if (member == NULL) {
        return "";
    }

    rac4_front_bare_name(names[seat], sizeof names[seat], member->name);

    return names[seat];
}

void rac4_coop_online_open(void) {
    static const struct rac4_mp_campaign HANDLER = {message, refused, left};

    coop_room_use(rac4_coop_room(), NULL);
    g.unwanted = 0;
    trouble(RAC4_COOP_FINE, 0);
    rac4_mp_campaign(&HANDLER);
}

enum rac4_coop_trouble rac4_coop_take_trouble(int* reason) {
    const enum rac4_coop_trouble what = g.trouble;

    *reason = g.reason;
    trouble(RAC4_COOP_FINE, 0);

    return what;
}

/* ---- Into the campaign and out of it ---- */

static void loading(int seconds) {
    struct mp_client* c = rac4_mp_client();

    g.loading = seconds != 0;

    if (c != NULL) {
        mp_client_loading(c, seconds);
    }
}

static void start(const struct rac4_coop_plan* plan) {
    /* The models of the menus are the menus' program's. */
    rac4_skin_close();

    if (rac4_coop_start(plan)) {
        rac4_front_close();
        /* The menus open them again after it. */
        rac4_front_want_coop();
        return;
    }

    coop_room_ended(&g.room);
    trouble(RAC4_COOP_NO_START, 0);
}

static void follow_end(void) {
    const int end = rac4_coop_take_end();

    if (end == RAC4_COOP_GOES_ON) {
        return;
    }

    g.back = 1;

    if (g.loading) {
        loading(0);
    }
    if (end == RAC4_COOP_LEFT_BY_CHOICE) {
        rac4_coop_room_leave();
        return;
    }

    coop_room_ended(&g.room);
    trouble(end == RAC4_COOP_LINK_LOST ? RAC4_COOP_LINK_OVER : RAC4_COOP_UNLIKE, 0);
}

void rac4_coop_online_tick(void) {
    struct coop_room* const room = rac4_coop_room();
    struct rac4_coop_plan plan;

    coop_room_use(room, rac4_mp_client());
    coop_room_tick(room, openrac_net_ms());
    direct_tick();
    follow_end();

    if (g.unwanted && room->in) {
        rac4_coop_room_leave();
    } else if (g.unwanted && (room->client == NULL || !room->client->entering)) {
        g.unwanted = 0;
    }
    if (coop_room_take_start(room, &plan)) {
        start(&plan);
    }
}

void rac4_coop_room_leave(void) {
    struct mp_client* c = rac4_mp_client();

    g.unwanted = c != NULL && !c->room.in && c->entering;

    if (c != NULL && c->room.in && c->room.campaign) {
        mp_client_leave(c);
        coop_room_tick(&g.room, openrac_net_ms());
    }
}

int rac4_coop_take_return(void) {
    const int back = g.back;

    g.back = 0;

    return back;
}

/* ---- The campaign's link ---- */

/* The net's own turn, which hands the room's messages over too. */
static void pump(void) {
    rac4_mp_pump();
    coop_room_use(&g.room, rac4_mp_client());
    coop_room_tick(&g.room, openrac_net_ms());
    direct_tick();
}

static int link_send(int to, int channel, const uint8_t* bytes, size_t size) {
    struct mp_client* c = rac4_mp_client();

    if (c == NULL || !g.room.in) {
        return 0;
    }
    if (channel == COOP_INPUT && direct_send(to, bytes, size)) {
        return 1;
    }

    const int sent = mp_client_coop_send(c, to, channel, bytes, size);

    /* A tick's pads go at once, not with the next frame; so does what is said before a load. */
    if (sent && channel != COOP_STATE) {
        mp_client_pump(c);
    }

    return sent;
}

static size_t link_receive(int* from, int* channel, uint8_t bytes[COOP_STATE_MOST]) {
    /* What is here comes first: a turn of the net for each message would cost more than they do. */
    if (g.room.first == NULL && direct_pending() == 0) {
        pump();
    }

    const size_t direct = direct_receive(from, channel, bytes);

    return direct != 0 ? direct : coop_room_receive(&g.room, from, channel, bytes);
}

static void link_wait(int ms) {
    const int64_t until = openrac_net_ms() + ms;

    for (;;) {
        pump();

        if (g.room.first != NULL || direct_pending() != 0 || openrac_net_ms() >= until) {
            return;
        }
        /* A direct packet ends the wait at once. */
        if (g.direct.p2p != NULL) {
            openrac_p2p_wait(g.direct.p2p, 1);
            continue;
        }

#ifdef _WIN32
        Sleep(1);
#else
        nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
#endif
    }
}

static unsigned link_here(void) {
    return coop_room_here(&g.room);
}

static unsigned link_seated(void) {
    return coop_room_seated(&g.room);
}

static void link_loads(int on) {
    loading(on ? LOAD_SECONDS : 0);
}

const struct coop_link* coop_link_room(void) {
    static const struct coop_link LINK =
        {link_send, link_receive, link_wait, link_here, link_seated, link_loads};

    return g.room.in ? &LINK : NULL;
}
