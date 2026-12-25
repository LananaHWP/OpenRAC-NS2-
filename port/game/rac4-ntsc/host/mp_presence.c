/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * What the player does online, for the launcher's Discord presence (openrac_game_presence): the
 * stage, and the room's map, mode and players once there is one. */
#include <stdio.h>

#include "mp_front.h"
#include "mp_front_live.h"
#include "mp_match.h"
#include "mp_net.h"

/* The rules of the match, as the host sent them (channel 23). */
#define RULES 0x001737E8u

static const char* mode_name(int mode) {
    switch (mode) {
        case MODE_CONQUEST:
            return "conquest";
        case MODE_CAPTURE_THE_FLAG:
            return "ctf";
        case MODE_DEATHMATCH:
            return rac4_front_teams(mode, G(RULES)) ? "team-deathmatch" : "deathmatch";
        case MODE_KING_OF_THE_HILL:
            return "king-of-the-hill";
        case MODE_JUGGERNAUT:
            return "juggernaut";
        default:
            return NULL;
    }
}

static const char* stage_name(const struct mp_client* c) {
    switch (rac4_mp_match_phase()) {
        case MATCH_NONE:
            return c->phase == MP_READY ? "lobby" : "menus";
        case MATCH_STARTING:
        case MATCH_PLAYING:
            return "match";
        default:
            /* Back from a match, until its results were seen. */
            return rac4_mp_match_played(0) ? "results" : "staging";
    }
}

int rac4_mp_presence(char* out, int size) {
    const struct mp_client* c = rac4_mp_client();

    if (!c || c->phase == MP_CLOSED) {
        snprintf(out, (size_t)size, "%s", rac4_front_is_open() ? "multiplayer stage=menus" : "");
        return 1;
    }

    int at = snprintf(out, (size_t)size, "multiplayer stage=%s", stage_name(c));

    const gaddr settings = GREF(gaddr, NET_SETTINGS);

    if (!c->room.in || !settings || at >= size) {
        return 1;
    }

    const char* mode = mode_name(GREF(uint8_t, settings + SETTINGS_MODE));
    const int level = GREF(int16_t, settings + SETTINGS_LEVEL);

    if (rac4_front_map_of(level) >= 0) {
        at += snprintf(out + at, (size_t)(size - at), " map=%d", level);
    }

    if (mode && at < size) {
        at += snprintf(out + at, (size_t)(size - at), " mode=%s", mode);
    }

    if (at < size) {
        snprintf(
            out + at, (size_t)(size - at), " players=%d max=%d", c->room.count, c->room.capacity
        );
    }

    return 1;
}
