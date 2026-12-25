/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See mp_probe.h. The variable is one of
 *
 *   host ADDRESS NAME PLAYERS MAP MODE    makes a room and starts once PLAYERS are in it and ready
 *   join ADDRESS NAME                     enters the first room listed
 *
 * It writes to stderr each change of the link and the match, and twice a second in a match where this
 * console sees every player: "mp-probe see t=MS slot=N client=N state=N x y z". */
#include <stdio.h>
#include <string.h>

#include "mp_layout.h"
#include "mp_match.h"
#include "mp_net.h"
#include "mp_probe.h"
#include "mp_results.h"
#include "openrac/game_host.h"
#include "openrac/host_env.h"
#include "rac4_game.h"

#define LOOK_MS 50  /* game_checks/rac4/online.py measures from these */
#define ASK_MS 2500 /* between two lists, or two tries */

static struct {
    int asked, playing; /* the variable was read, and is set */
    int host, players, map, mode;
    char address[262], name[17];
    int opened, ready, phase, match, count;
    int64_t next, look;
} probe;

static int accept_all(void* user, const char* key, const char* policy) {
    (void)user, (void)key, (void)policy;
    return 1;
}

static int read_variable(void) {
    const char* text = openrac_env_string("OPENRAC_RAC4_MP_PLAY");
    char role[8] = "";

    if (!text) {
        return 0;
    }

    probe.players = 2;
    probe.map = 44;
    probe.mode = MODE_DEATHMATCH;

    const int n = sscanf(
        text,
        "%7s %261s %16s %d %d %d",
        role,
        probe.address,
        probe.name,
        &probe.players,
        &probe.map,
        &probe.mode
    );

    probe.host = strcmp(role, "host") == 0;
    rac4_mp_rules(accept_all, NULL);

    return n >= 3;
}

static void make_room(void) {
    const struct mp_match_player player = {.skin = 0, .team = -1};
    struct mp_advert game = {
        .mode = probe.mode,
        .level = probe.map,
        .players = 1,
        .capacity = MP_ROOM_LIMIT,
        .name = "Probe",
    };

    rac4_mp_match_rules(probe.mode, game.rules);
    fprintf(stderr, "mp-probe create %d\n", rac4_mp_match_create(&game, &player));
}

static void enter_room(struct mp_client* c) {
    const struct mp_match_player player = {.skin = 1, .team = -1};

    if (c->game_count) {
        fprintf(stderr, "mp-probe join %s\n", c->games[0].code);
        rac4_mp_match_join(c->games[0].code, &player);
    } else {
        mp_client_list(c);
    }
}

/* This console's own slot, whose team and skin the host gave. */
static void get_ready(const struct mp_client* c) {
    const gaddr s = RAC4_HERE(gaddr, NET_SETTINGS);

    for (int i = 0; s && i < MP_DISC_SLOTS; i++) {
        if (GREF(uint8_t, s + SETTINGS_CLIENTS + (gaddr)i) == mp_client_index(c)) {
            probe.ready |= rac4_mp_match_change(
                i,
                GREF(uint8_t, s + SETTINGS_TEAMS + (gaddr)i),
                GREF(uint8_t, s + SETTINGS_SKINS + (gaddr)i),
                1
            );
        }
    }
}

static void look(const struct mp_client* c) {
    const int64_t now = mp_client_time(c);

    if (!rac4_in_level() || now < probe.look) {
        return;
    }

    probe.look = now + LOOK_MS;

    for (int i = 0; i < MP_DISC_SLOTS; i++) {
        const gaddr hero = RAC4_HERE(gaddr, HERO_POINTERS + 4u * (unsigned)i);

        if (hero && c->slot_client[i] != 0xFF) {
            const float* place = &GREF(float, hero + 0xA0);

            fprintf(
                stderr,
                "mp-probe see t=%lld slot=%d client=%d state=%d %.2f %.2f %.2f\n",
                (long long)now,
                i,
                c->slot_client[i],
                GREF(int32_t, hero + HERO_STATE),
                place[0],
                place[1],
                place[2]
            );
        }
    }
}

static void tell_results(void) {
    struct mp_results r;

    if (!rac4_mp_match_played(1)) {
        return;
    }

    const int count = rac4_mp_results(&r);

    fprintf(stderr, "mp-probe results players=%d winner=%d\n", count, r.winning_slot);

    for (int i = 0; i < count; i++) {
        const struct mp_result_player* p = &r.player[i];

        fprintf(
            stderr,
            "mp-probe result slot=%d %s kills=%d deaths=%d\n",
            p->slot,
            p->name,
            p->kills,
            p->deaths
        );
    }
}

void rac4_mp_probe(void) {
    const int64_t now = openrac_net_ms();

    if (!probe.asked) {
        probe.asked = 1;
        probe.playing = read_variable();
    }

    if (!probe.playing) {
        return;
    }

    struct mp_client* c = rac4_mp_client();
    const int phase = c ? (int)c->phase : -1, match = (int)rac4_mp_match_phase();
    const int count = c ? c->room.count : 0;

    if (phase != probe.phase || match != probe.match || count != probe.count) {
        fprintf(
            stderr,
            "mp-probe link=%d ended=%d match=%d trouble=%d reason=%d members=%d me=%d host=%d\n",
            phase,
            rac4_mp_ended(),
            match,
            rac4_mp_match_trouble(),
            rac4_mp_match_reason(),
            count,
            c ? mp_client_index(c) : -1,
            c ? mp_client_host(c) : -1
        );
        probe.ready &= match == MATCH_STAGING;
        probe.phase = phase;
        probe.match = match;
        probe.count = count;
    }

    if (match == MATCH_PLAYING && c) {
        look(c);
    }

    tell_results();

    if (now < probe.next) {
        return;
    }

    probe.next = now + ASK_MS;

    if (!probe.opened) {
        probe.opened = rac4_mp_open(probe.address, probe.name, 1);
        fprintf(stderr, "mp-probe open %s: %d\n", probe.address, probe.opened);
    } else if (phase == MP_READY && match == MATCH_NONE) {
        probe.ready = 0;

        if (probe.host) {
            make_room();
        } else {
            enter_room(c);
        }
    } else if (match == MATCH_STAGING && !probe.ready) {
        get_ready(c);
    } else if (match == MATCH_STAGING && probe.host && count >= probe.players) {
        fprintf(stderr, "mp-probe start %d\n", rac4_mp_match_start());
    }
}
