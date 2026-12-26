/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Three and four heroes in the campaign (coop_heroes.h): where they come back, when the level is lost,
 * and how far apart they may go. */
#include <math.h>
#include <stdint.h>

#include "coop_heroes.h"
#include "rac4_game.h"

/* A fallen hero's state, and the ticks until he comes back, a short. */
#define STATE_FALLEN 0x99
#define HERO_WAIT 0x3B2u
/* Where he goes with no other place. */
#define HERO_ANIMATION 0x25D4u

/* The last eight places of each hero, with his angles, that a fallen one comes back to: 0x20 bytes a
 * place, then which was the last and how many. */
#define HISTORY 0x00242080u
#define HISTORY_BYTES 0x110u
#define HISTORY_LAST 0x100u
#define HISTORY_COUNT 0x104u

gaddr func_0046B4E0__game(gaddr hero);
void func_00534D70__game(gaddr hero);
void func_L01_00492D40__game(gaddr moby);
void func_L00_006EA978__game(int hero);

/* 0x0046B5B8: a hero's last place that is free and not where he stands now. Returns 0 for none. */
int func_0046B5B8(gaddr out, gaddr hero, gaddr history);
/* 0x0053F550: whether he sits in a vehicle that breaks up. */
int func_0053F550(gaddr hero);

/* The third's and the fourth's places are not kept yet: the rewards stand behind the second's. */
static gaddr history_of(int slot) {
    return slot < 2 ? OPENRAC_DATA(HISTORY) + HISTORY_BYTES * (gaddr)slot : 0;
}

/* 0x006EA978 of level 0: keeps the place where a hero stands. */
void func_L00_006EA978(int hero) {
    if (history_of(GREF(int32_t, (gaddr)hero + HERO_PLAYER)) != 0) {
        func_L00_006EA978__game(hero);
    }
}

/* How far apart two heroes are on the ground, squared. */
static float apart(gaddr a, gaddr b) {
    const float x = GREF(float, a + HERO_POSITION) - GREF(float, b + HERO_POSITION);
    const float y = GREF(float, a + HERO_POSITION + 4u) - GREF(float, b + HERO_POSITION + 4u);

    return x * x + y * y;
}

/* 0x0046B4E0: where a fallen hero comes back, a place of the other hero's; of several the nearest one
 * who is up and has a free place, then the next. */
gaddr func_0046B4E0(gaddr hero) {
    if (!rac4_coop_wide()) {
        return func_0046B4E0__game(hero);
    }

    const int heroes = rac4_coop_heroes(), own = GREF(int32_t, hero + HERO_PLAYER);
    int asked[COOP_HEROES_MOST] = {0};
    GFRAME(out, 16);

    for (int turn = 0; turn < heroes; turn++) {
        int nearest = -1;

        for (int slot = 0; slot < heroes; slot++) {
            const gaddr other = rac4_coop_hero(slot);

            if (slot != own && !asked[slot] && rac4_coop_up(other) && history_of(slot) != 0
                && (nearest < 0 || apart(hero, other) < apart(hero, rac4_coop_hero(nearest)))) {
                nearest = slot;
            }
        }

        if (nearest < 0) {
            break;
        }

        asked[nearest] = 1;

        if (func_0046B5B8(out, rac4_coop_hero(nearest), history_of(nearest))) {
            return GREF(gaddr, out);
        }
    }

    const gaddr history = history_of(own);

    /* His own places, and with none free the last one. */
    if (history == 0) {
        return 0;
    }

    if (func_0046B5B8(out, 0, history)) {
        return GREF(gaddr, out);
    }

    return GREF(int32_t, history + HISTORY_COUNT) > 0
               ? history + 0x20u * GREF(uint32_t, history + HISTORY_LAST)
               : 0;
}

/* 0x00534D70: a hero's states. Waiting to come back, he loses the level when another waits too: with
 * more than two, when all others do, and then once for each as with two. */
void func_00534D70(gaddr hero) {
    if (!rac4_coop_wide() || GREF(int32_t, hero + HERO_STATE) != STATE_FALLEN
        || GREF(int16_t, hero + HERO_WAIT) == 0) {
        func_00534D70__game(hero);
        return;
    }

    const int heroes = rac4_coop_heroes();
    struct coop_roster kept;
    int down = 0;

    rac4_coop_roster_take(&kept);

    for (int slot = 0; slot < heroes; slot++) {
        const gaddr other = rac4_coop_hero(slot);

        down += other != hero && GREF(int32_t, other + HERO_STATE) == STATE_FALLEN;
    }

    /* The game counts each of the list who is down: nobody, or one of the others. */
    for (int slot = 0, left = down == heroes - 1; slot < heroes; slot++) {
        const gaddr other = rac4_coop_hero(slot);

        if (other == hero || GREF(int32_t, other + HERO_STATE) != STATE_FALLEN) {
            continue;
        }
        if (left) {
            left = 0;
            continue;
        }

        rac4_coop_roster_set(slot, 0);
    }

    func_00534D70__game(hero);
    rac4_coop_roster_give(&kept);
}

/* Whether the tether holds hero `hero` (0x00492D40 of level 1): not a fallen one, one who hangs or
 * swings, or one in the states of a jump pad, a rail and their like. */
static int tied(gaddr hero) {
    static const uint8_t loose[] = {
        0x39, 0x68, 0x6A, 0x76, 0x7A, 0x7B, 0x7E, 0x7F, 0x94, 0x99, 0x27, 0x28, 0x29, 0x2A, 0x3E, 0x3F
    };
    const int state = GREF(int32_t, hero + HERO_STATE);

    for (unsigned i = 0; i < sizeof loose; i++) {
        if (state == loose[i]) {
            return 0;
        }
    }

    return GREF(float, hero + HERO_HEALTH) > 0.0f && GREF(int32_t, hero + HERO_ANIMATION) != 15
           && !func_0053F550(hero);
}

/* 0x00492D40 of level 1, in every co-op level: the tether between the two heroes. Of more it takes the
 * two who are farthest apart; who comes first in the list wins a tie. */
void func_L01_00492D40(gaddr moby) {
    if (!rac4_coop_wide()) {
        func_L01_00492D40__game(moby);
        return;
    }

    const int heroes = rac4_coop_heroes();
    struct coop_roster kept;
    int first = 0, second = 1;
    float most = -1.0f;

    for (int a = 0; a < heroes; a++) {
        for (int b = a + 1; b < heroes; b++) {
            const gaddr one = rac4_coop_hero(a), other = rac4_coop_hero(b);

            if (tied(one) && tied(other) && apart(one, other) > most) {
                most = apart(one, other);
                first = a;
                second = b;
            }
        }
    }

    /* The game's function has room for two heroes, by their place in the list. */
    rac4_coop_roster_take(&kept);

    for (int slot = 0; slot < COOP_HEROES_MOST; slot++) {
        rac4_coop_roster_set(slot, 0);
    }

    rac4_coop_roster_set(0, rac4_coop_hero(first));
    rac4_coop_roster_set(1, rac4_coop_hero(second));
    func_L01_00492D40__game(moby);
    rac4_coop_roster_give(&kept);
}
