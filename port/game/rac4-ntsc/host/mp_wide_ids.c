/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The fifth bit of a player's number in rooms of more than 16 (mp_ids.h), where the game packs one
 * into four: the ids it makes, its events' sender, its shots and its pushes. In a smaller room each
 * of these is the game's own function. */
#include <string.h>

#include "mp_ids.h"
#include "mp_net.h"
#include "mp_wide.h"
#include "openrac/game_host.h"
#include "rac4_game.h"

/* Kind in bits 0..3, size in 4..9, sender in 10..13. Bit 14 also counts one tick. */
#define EVENT_HIGH 0x4000u

int func_0015C6E8(int type);
int func_0015C6E8__game(int type);
int func_00511318(int category, int creator, int index);
int func_00511318__game(int category, int creator, int index);
gaddr func_0053C920(gaddr id, int kind, int due, int now);
gaddr func_0053C920__game(gaddr id, int kind, int due, int now);
int func_L00_00703320(int connection, int channel, int client, gaddr data);
int func_L00_00703320__game(int connection, int channel, int client, gaddr data);
int func_L00_007034B8(int connection, int channel, int client, gaddr data);
int func_L00_007034B8__game(int connection, int channel, int client, gaddr data);
void func_L00_006EA9C8(gaddr hero, gaddr place, int a, signed char kick, int b);
void func_L00_006EA9C8__game(gaddr hero, gaddr place, int a, signed char kick, int b);
void func_005198B8(gaddr hero, gaddr place, int a);
void func_005198B8__game(gaddr hero, gaddr place, int a);
void func_00522928(gaddr hero, uint8_t weapon, int target, int16_t aim, uint8_t local, gaddr shot);
void func_L00_006BD738(gaddr hero, gaddr push);

/* Who the push that is sent next is for, and its kick. */
static struct {
    int slot, kick;
} push = {-1, 0};

static int wide(void) {
    return mp_wide_slots() > MP_NARROW;
}

/* 0x0015C6E8: the id of a player's or a shot's object. */
int func_0015C6E8(int type) {
    const uint32_t id = (uint32_t)func_0015C6E8__game(type);

    return wide() ? (int)mp_uid_make(id, GREF(int32_t, NET_CONSOLE), mp_wide_slots()) : (int)id;
}

/* 0x00511318, guber_make_id: its count of uses is one bit shorter. */
int func_00511318(int category, int creator, int index) {
    const uint32_t id = (uint32_t)func_00511318__game(category, creator, index);

    return wide() ? (int)mp_uid_make(id, creator, mp_wide_slots()) : (int)id;
}

/* 0x0053C920: a new event of this console's. */
gaddr func_0053C920(gaddr id, int kind, int due, int now) {
    const gaddr event = func_0053C920__game(id, kind, due, now);

    if (wide()) {
        mp_event_sender(G(event), GREF(int32_t, NET_CONSOLE));
    }

    return event;
}

void mp_event_sender(uint8_t* event, int client) {
    /* 0053CB70 encodes a duration starting at bit 14. 006EBFE8 expires the event at
     * origin + duration. Offset the origin by the tick gained or lost, including on
     * a relay restamp. The separate send deadline at +0x4C stays as it was. */
    uint32_t origin;
    memcpy(&origin, event + 4, sizeof origin);
    origin += (event[1] >> 6 & 1u) - ((unsigned)client >> 4 & 1u);
    memcpy(event + 4, &origin, sizeof origin);
    event[1] =
        (uint8_t)((event[1] & 0x83) | (client & 15) << 2 | (client & 16 ? EVENT_HIGH >> 8 : 0));
}

/* ---- Shots and pushes ---- */

/* 0x00703320: somebody fires. */
int func_L00_00703320(int connection, int channel, int client, gaddr data) {
    const int slot = GREF(uint8_t, data + 2) & 31;

    if (!wide() || slot < MP_NARROW) {
        return func_L00_00703320__game(connection, channel, client, data);
    }

    if (mp_hero_live(slot)) {
        func_00522928(
            mp_hero(slot),
            GREF(uint8_t, data + 3),
            GREF(int32_t, data + 8),
            GREF(int16_t, data),
            0,
            data
        );
    }

    return 0x28;
}

/* 0x007034B8: somebody is pushed. */
int func_L00_007034B8(int connection, int channel, int client, gaddr data) {
    const int slot = wide() ? mp_push_slot(G(data), mp_wide_slots()) : 0;

    if (slot < MP_NARROW) {
        return func_L00_007034B8__game(connection, channel, client, data);
    }

    if (mp_hero_live(slot)) {
        func_L00_006BD738(mp_hero(slot), data);
    }

    return 0x10;
}

/* 0x006EA9C8 and 0x005198B8 write a push and send it. The whole slot goes with it (mp_dme.c). */
void func_L00_006EA9C8(gaddr hero, gaddr place, int a, signed char kick, int b) {
    push.slot = GREF(uint8_t, hero + HERO_SLOT);
    push.kick = kick;
    func_L00_006EA9C8__game(hero, place, a, kick, b);
    push.slot = -1;
}

void func_005198B8(gaddr hero, gaddr place, int a) {
    push.slot = GREF(uint8_t, hero + HERO_SLOT);
    push.kick = -1;
    func_005198B8__game(hero, place, a);
    push.slot = -1;
}

void mp_push_whole(uint8_t body[16]) {
    if (wide() && push.slot >= 0) {
        mp_push_write(body, push.slot, push.kick, mp_wide_slots());
    }
}
