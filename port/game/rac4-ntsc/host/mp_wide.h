/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Rooms of more than ten players, up to 24. The game's tables have ten rows, one for each slot or
 * each console. It keeps those; rows 10 to 23 are the port's, in tables of its own. hostgen writes
 * each access of the game's C to such a table through rac4_mp_wide_address, and each count to ten
 * players through rac4_mp_wide_bound (mp/wide.json, port/tools/hostgen/wide_c.py). In a room of ten
 * or fewer both answer what they were given. */
#ifndef OPENRAC_RAC4_MP_WIDE_H
#define OPENRAC_RAC4_MP_WIDE_H

#include <stddef.h>
#include <stdint.h>

#include "mp_protocol.h"
#include "openrac/guest.h"

/* The rows the port adds. */
#define MP_WIDE_ROWS (MP_ROOM_MAX - MP_DISC_SLOTS)

/* The tables: name, address or offset, bytes a row. The first list's are the settings object's, in
 * the order RELAY_WIDE_SETTINGS has them, then the bytes no console sends. mp/wide.json has the names
 * in this order. */
#define MP_WIDE_SETTINGS(X)                                                                        \
    X(GS_NAMES, SETTINGS_NAMES, 16)                                                                \
    X(GS_CLANS, SETTINGS_CLANS, 8)                                                                 \
    X(GS_SKINS, SETTINGS_SKINS, 1)                                                                 \
    X(GS_TEAMS, SETTINGS_TEAMS, 1)                                                                 \
    X(GS_CLIENTS, SETTINGS_CLIENTS, 1)                                                             \
    X(GS_STATES, SETTINGS_STATES, 1)                                                               \
    X(GS_RANKS, SETTINGS_RANKS, 4)                                                                 \
    X(GS_RANKS_AFTER, SETTINGS_RANKS_AFTER, 4)                                                     \
    X(GS_ACCOUNTS, SETTINGS_ACCOUNTS, 4)                                                           \
    X(GS_FLAGS, SETTINGS_FLAGS, 1)                                                                 \
    X(GS_CHANCES, SETTINGS_CHANCES, 1)

/* The network state's: by slot, but for the three by place in the list of consoles. */
#define MP_WIDE_NET(X)                                                                             \
    X(NET_KEPT_PLACES, 0x001721A0u, 8)                                                             \
    X(NET_PLACE_PARTIES, 0x001721F0u, 4)                                                           \
    X(NET_CONSOLES, 0x00172388u, 4) /* by place */                                                 \
    X(NET_REQUEST_CLIENTS, 0x001727A4u, 4)                                                         \
    X(NET_REQUEST_STATES, 0x001727CCu, 4)                                                          \
    X(NET_LAST_HEARD, 0x00172800u, 4) /* by place */                                               \
    X(NET_LAST_STATE, 0x0017292Cu, 4) /* by place */                                               \
    X(NET_SAVED, 0x00172959u, 1)                                                                   \
    X(NET_SAVED_NAMES, 0x00172963u, 16)                                                            \
    X(NET_SAVED_TEAMS, 0x00172A03u, 1)                                                             \
    X(NET_SAVED_ACCOUNTS, 0x00172A10u, 4)                                                          \
    X(NET_RECORDS, 0x01F31380u, 0xAD0) /* the players' network records */                          \
    X(NET_ALONE, 0x002121A0u, 0xC0)    /* their data in a match without a network */               \
    X(HERO_LIST, 0x003367B8u, 4)                                                                   \
    X(CAMERA_MODES, 0x00171DE0u, 1)        /* a player's camera mode, in the options */            \
    X(CHOSEN_MODES, 0x001711D0u, 4)        /* and the one he has chosen */

/* The match's: its scores, in the order RELAY_WIDE_MATCH has them. */
#define MP_WIDE_MATCH(X)                                                                           \
    X(SCORE_WEAPONS_A, MATCH_STATE + 0x0A8u, 18)                                                   \
    X(SCORE_WEAPONS_B, MATCH_STATE + 0x15Cu, 18)                                                   \
    X(SCORE_WEAPONS_C, MATCH_STATE + 0x210u, 18)                                                   \
    X(SCORE_WEAPONS_D, MATCH_STATE + 0x2C4u, 18)                                                   \
    X(SCORE_POINTS, MATCH_STATE + 0x378u, 4)                                                       \
    X(SCORE_HALF_0, MATCH_STATE + 0x3A0u, 2)                                                       \
    X(SCORE_HALF_1, MATCH_STATE + 0x3B4u, 2)                                                       \
    X(SCORE_HALF_2, MATCH_STATE + 0x3C8u, 2)                                                       \
    X(SCORE_HALF_3, MATCH_STATE + 0x3DCu, 2)                                                       \
    X(SCORE_HALF_4, MATCH_STATE + 0x3F0u, 2)                                                       \
    X(SCORE_HALF_5, MATCH_STATE + 0x404u, 2)                                                       \
    X(SCORE_KILLS, MATCH_STATE + 0x418u, 2)                                                        \
    X(SCORE_DEATHS, MATCH_STATE + 0x42Cu, 2)                                                       \
    X(SCORE_SUICIDES, MATCH_STATE + 0x440u, 2)                                                     \
    X(SCORE_HALF_9, MATCH_STATE + 0x454u, 2)                                                       \
    X(SCORE_HALF_10, MATCH_STATE + 0x468u, 2)                                                      \
    X(SCORE_HALF_11, MATCH_STATE + 0x47Cu, 2)                                                      \
    X(SCORE_BYTE_0, MATCH_STATE + 0x490u, 1)                                                       \
    X(SCORE_BYTE_1, MATCH_STATE + 0x49Au, 1)                                                       \
    X(SCORE_BYTE_2, MATCH_STATE + 0x4A4u, 1)                                                       \
    X(SCORE_BYTE_3, MATCH_STATE + 0x4AEu, 1)                                                       \
    X(SCORE_CAPTURES, MATCH_STATE + 0x4B8u, 1)                                                     \
    X(SCORE_BYTE_5, MATCH_STATE + 0x4C2u, 1)                                                       \
    X(SCORE_HILL, MATCH_STATE + 0x4CCu, 4)                                                         \
    X(SCORE_REAL, MATCH_STATE + 0x51Cu, 4)                                                         \
    X(SCORE_LAST_0, MATCH_STATE + 0x544u, 2)                                                       \
    X(SCORE_LAST_1, MATCH_STATE + 0x558u, 2)                                                       \
    X(SCORE_LAST_2, MATCH_STATE + 0x56Cu, 2)

/* The match's rows that each console works out for itself. Without teams everybody is a team. */
#define MP_WIDE_MATCH_MORE(X)                                                                      \
    X(SCORE_HILL_ALL, MATCH_STATE + 0x4F4u, 4)                                                     \
    X(SCORE_TEAM_POINTS, MATCH_STATE + 0x580u, 2)                                                  \
    X(SCORE_TEAM_NODES, MATCH_STATE + 0x5F0u, 1)                                                   \
    X(SCORE_TEAM_FLAGS, MATCH_STATE + 0x64Cu, 1)

/* What a map leaves for the results screens. */
#define MP_WIDE_RESULTS(X)                                                                         \
    X(RESULT_TEAMS, MATCH_RESULTS + 0x028u, 100)                                                   \
    X(RESULT_NAMES, MATCH_RESULTS + 0x410u, 16)                                                    \
    X(RESULT_LOCAL, MATCH_RESULTS + 0x4B0u, 4)                                                     \
    X(RESULT_LEFT, MATCH_RESULTS + 0x4D8u, 4)                                                      \
    X(RESULT_TEAM_OF, MATCH_RESULTS + 0x500u, 4)                                                   \
    X(RESULT_WEAPONS_A, MATCH_RESULTS + 0x528u, 18)                                                \
    X(RESULT_WEAPONS_B, MATCH_RESULTS + 0x5DCu, 18)                                                \
    X(RESULT_HALF_2, MATCH_RESULTS + 0x690u, 2)                                                    \
    X(RESULT_KILLS, MATCH_RESULTS + 0x6A4u, 2)                                                     \
    X(RESULT_DEATHS, MATCH_RESULTS + 0x6B8u, 2)                                                    \
    X(RESULT_SUICIDES, MATCH_RESULTS + 0x6CCu, 2)                                                  \
    X(RESULT_HALF_9, MATCH_RESULTS + 0x6E0u, 2)                                                    \
    X(RESULT_HALF_10, MATCH_RESULTS + 0x6F4u, 2)                                                   \
    X(RESULT_HALF_11, MATCH_RESULTS + 0x708u, 2)                                                   \
    X(RESULT_BYTE_0, MATCH_RESULTS + 0x71Cu, 1)                                                    \
    X(RESULT_BYTE_1, MATCH_RESULTS + 0x726u, 1)                                                    \
    X(RESULT_BYTE_2, MATCH_RESULTS + 0x730u, 1)                                                    \
    X(RESULT_BYTE_3, MATCH_RESULTS + 0x73Au, 1)                                                    \
    X(RESULT_CAPTURES, MATCH_RESULTS + 0x744u, 1)                                                  \
    X(RESULT_BYTE_5, MATCH_RESULTS + 0x74Eu, 1)                                                    \
    X(RESULT_HILL, MATCH_RESULTS + 0x758u, 4)                                                      \
    X(RESULT_REAL, MATCH_RESULTS + 0x780u, 4)                                                      \
    X(RESULT_SCORES, MATCH_RESULTS + 0x7C0u, 4)                                                    \
    X(RESULT_ACCOUNTS, MATCH_RESULTS + 0x810u, 4)                                                  \
    X(RESULT_TEAM_FLAGS, MATCH_RESULTS + 0x838u, 4)                                                \
    X(RESULT_LAST_0, MATCH_RESULTS + 0x860u, 2)                                                    \
    X(RESULT_LAST_1, MATCH_RESULTS + 0x874u, 2)

#define MATCH_STATE 0x00354630u   /* the match's own record, in the map's data */
#define MATCH_RESULTS 0x001E0D78u /* what the results screens show */

enum mp_wide_table {
#define X(name, at, bytes) WIDE_##name,
    MP_WIDE_SETTINGS(X) MP_WIDE_NET(X) MP_WIDE_MATCH(X) MP_WIDE_MATCH_MORE(X) MP_WIDE_RESULTS(X)
#undef X
        WIDE_TABLES,
    /* No tables: a player's number cut to four bits. SEEN has the value it is cut from, the next one
     * gives the whole number for the cut one (mp_ids.h). */
    WIDE_SEEN = WIDE_TABLES,
    WIDE_WHOLE,       /* a byte */
    WIDE_CREATOR,     /* the top of an id */
    WIDE_EVENT_SENDER, /* bits 10 to 14 of an event's head */
    WIDE_MEMBERS       /* a player's place in a team's list, which holds twenty (RESULT_TEAMS) */
};

/* What a match on the network has for rows: 10, or the room's size past that. It holds until the
 * match is left, also when the link breaks and the game goes on alone. */
int mp_wide_slots(void);
/* `capacity` 0: no room. */
void mp_wide_open(int capacity);
/* The same for the results of the match played last: they outlive the room. */
int mp_wide_result_slots(void);
void mp_wide_played(void);

/* The address of row `row`, the game's or the port's, of any width. */
gaddr mp_wide_at(enum mp_wide_table table, int row);

/* The rows 10 to 23 of the settings, MP_SETTINGS_WIDE bytes as RELAY_WIDE_SETTINGS has them. */
uint8_t* mp_wide_settings(void);
void mp_wide_settings_clear(uint8_t rows[MP_SETTINGS_WIDE]);

/* The rows past ten of a match's scores, as RELAY_WIDE_MATCH has them after its width. Returns the
 * bytes written, or whether they could be read. */
size_t mp_wide_match_write(uint8_t* out, size_t capacity, int slots);
int mp_wide_match_read(const uint8_t* in, size_t size, int slots);
int mp_wide_match_valid(const uint8_t* in, size_t size, int slots);

/* What the game's C calls. */
uint32_t rac4_mp_wide_address(uint32_t address, int table);
/* The options of each slot are words by option (three tables), camera mode and slot: the offset in one
 * of the tables of `slot` times 4 and `row` times 40. */
uint32_t rac4_mp_wide_rowoff(uint32_t slot, uint32_t row);
int rac4_mp_wide_bound(int count);

#endif
