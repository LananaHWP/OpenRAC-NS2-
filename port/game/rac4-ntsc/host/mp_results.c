/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See mp_results.h. The fields are those that match_finish writes and level 0's results screens
 * (0x0073DA30, 0x0073CD78) read. */
#include <stdlib.h>
#include <string.h>

#include "mp_results.h"
#include "openrac/guest.h"
#include "openrac/ps2float.h"

#define RESULTS 0x001E0D78u
#define RESULT_FILLED (RESULTS + 0x00u)
#define RESULT_MODE (RESULTS + 0x08u)
#define RESULT_TIME (RESULTS + 0x10u) /* ms */
#define RESULT_TEAMS (RESULTS + 0x18u)
#define RESULT_TEAM_WON (RESULTS + 0x1Cu)
#define RESULT_PLAYER_WON (RESULTS + 0x20u)
/* Ten of 0x64 bytes: the slots in the team, how many (+0x50), its own score (+0x60). */
#define RESULT_TEAM_LISTS (RESULTS + 0x28u)
#define TEAM_BYTES 0x64u
#define RESULT_NAMES (RESULTS + 0x410u)
#define RESULT_LOCAL (RESULTS + 0x4B0u)
#define RESULT_TEAM_OF (RESULTS + 0x500u)
#define RESULT_KILLS (RESULTS + 0x6A4u)
#define RESULT_DEATHS (RESULTS + 0x6B8u)
#define RESULT_SUICIDES (RESULTS + 0x6CCu)
#define RESULT_CAPTURES (RESULTS + 0x744u)
#define RESULT_HILL (RESULTS + 0x758u) /* seconds, a float */
#define RESULT_SCORES (RESULTS + 0x7C0u)
#define RESULT_ACCOUNTS (RESULTS + 0x810u)
#define RESULT_TEAM_FLAGS (RESULTS + 0x838u)

static int better(const void* a, const void* b) {
    const struct mp_result_player *x = a, *y = b;

    if (x->score != y->score) {
        return x->score < y->score ? 1 : -1;
    }

    return x->deaths != y->deaths ? x->deaths - y->deaths : x->slot - y->slot;
}

int rac4_mp_results(struct mp_results* out) {
    float hill[MP_DISC_SLOTS] = {0};

    memset(out, 0, sizeof *out);

    if (!GREF(int32_t, RESULT_FILLED)) {
        return 0;
    }

    out->mode = GREF(int32_t, RESULT_MODE);
    out->teams = GREF(int32_t, RESULT_TEAMS) != 0 || out->mode == MODE_CONQUEST
                 || out->mode == MODE_CAPTURE_THE_FLAG;
    out->seconds = GREF(int32_t, RESULT_TIME) / 1000;
    out->winning_team = GREF(int32_t, RESULT_TEAM_WON);
    out->winning_slot = GREF(int32_t, RESULT_PLAYER_WON);

    for (int t = 0; t < MP_DISC_SLOTS; t++) {
        out->team_score[t] = -1;
    }

    for (gaddr i = 0; i < MP_DISC_SLOTS; i++) {
        struct mp_result_player* p = &out->player[out->count];

        if (!GREF(uint8_t, RESULT_NAMES + 16 * i)) {
            continue;
        }

        memcpy(p->name, G(RESULT_NAMES + 16 * i), sizeof p->name - 1);
        p->slot = (int)i;
        p->team = GREF(int32_t, RESULT_TEAM_OF + 4 * i);
        p->local = GREF(int32_t, RESULT_LOCAL + 4 * i) != 0;
        p->account = GREF(int32_t, RESULT_ACCOUNTS + 4 * i);
        p->score = GREF(int32_t, RESULT_SCORES + 4 * i);
        p->kills = GREF(int16_t, RESULT_KILLS + 2 * i);
        p->deaths = GREF(int16_t, RESULT_DEATHS + 2 * i);
        p->suicides = GREF(int16_t, RESULT_SUICIDES + 2 * i);
        p->captures = GREF(uint8_t, RESULT_CAPTURES + i);
        p->seconds = openrac_ps2_ftoi(GREF(float, RESULT_HILL + 4 * i));
        p->won = out->teams ? p->team == out->winning_team : p->slot == out->winning_slot;
        out->count++;

        if (!out->teams || p->team < 0 || p->team >= MP_DISC_SLOTS) {
            continue;
        }

        int* score = &out->team_score[p->team];
        const int first = *score < 0;

        /* As the disc's own screen adds them up. */
        switch (out->mode) {
            case MODE_CONQUEST:
                *score = GREF(int32_t, RESULT_TEAM_LISTS + TEAM_BYTES * (gaddr)p->team + 0x60u);
                break;
            case MODE_CAPTURE_THE_FLAG:
                *score = GREF(int32_t, RESULT_TEAM_FLAGS + 4 * (gaddr)p->team);
                break;
            case MODE_KING_OF_THE_HILL:
                hill[p->team] = openrac_ps2_add(hill[p->team], GREF(float, RESULT_HILL + 4 * i));
                *score = openrac_ps2_ftoi(hill[p->team]);
                break;
            default:
                *score = (first ? 0 : *score) + p->kills - p->suicides;
                break;
        }
    }

    qsort(out->player, (size_t)out->count, sizeof out->player[0], better);

    return out->count;
}
