/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * ONLINE in the title's COOPERATIVE PLAY, under New Game and Load.
 *
 * The title's rows are 12 bytes each: whether it can be chosen, its text and what choosing it calls.
 * COOPERATIVE PLAY (0x004A2020) opens the page of New Game and Load (0x004A2158) once a second
 * controller is there. Here it opens always, as online nobody else sits at this console, and the
 * two rows ask for the controller. ONLINE goes where MULTIPLAYER goes (0x004A20C8), and tells the
 * menus there (0x00707C28) to begin with their page of the network, whose place the port's screens
 * take (mp_front.c). */
#include <string.h>

#include "draw_state.h"
#include "mp_front.h"
#include "mp_front_live.h"
#include "mpui/words.h"
#include "openrac/guest.h"

/* The page of New Game and Load, its two rows, and whether it was opened for two players. */
#define TITLE_PAGE 0x21
#define TITLE_ROWS 0x003D90F8u
#define FOR_TWO 0x0021F66Cu
/* A box of rows: whether it is open, the row its cursor is on, and what runs once it stands. */
#define BOXES 0x00307254u
#define BOX_BYTES 0x200u
#define BOX_OPEN 0x24u
#define BOX_CURSOR 0x2Cu
#define BOX_THEN 0x40u
/* What the multiplayer menus begin with: 0 their first page, 2 the network's. */
#define MENUS_BEGIN 0x0021DE80u
#define BEGIN_NETWORK 2

#define SOUND_CHOSEN 0xB

enum {
    ROW_ONLINE = 2,
    ROWS = 3
};

typedef struct {
    uint32_t on, text, chosen;
} Row;

#define TEXT_BYTES 32

int func_004A1DE0(void);
int func_00157F98(void);
int func_004E21D8(unsigned sound, int a, int b);
int func_004E0858(void);
void func_0049B1A0(int slot, int page);
void func_004A0040(int box, int count, gaddr rows);
void func_004A20C8(void);
void func_0049F2F0(int box, int then);
void func_004A2020__game(void);
int func_004A2158__game(int box);
void func_004A22E8__game(void);
void func_004A2308__game(void);

static gaddr g_rows; /* three rows and the last one's text, in game memory */

static int for_two(void) {
    return RAC4_WORD(int32_t, FOR_TWO) == 1;
}

/* Whether the second controller is missing; the game's own message says so. */
static int asks_for_controller(void) {
    if (!for_two() || func_004A1DE0() != 0) {
        return 0;
    }

    func_004A2020__game();

    return 1;
}

/* 0x004A2020, COOPERATIVE PLAY chosen. */
void func_004A2020(void) {
    if (func_004A1DE0() != 0) {
        func_004A2020__game();
        return;
    }

    func_004E21D8(SOUND_CHOSEN, 0, 0);
    func_004E0858();

    while (func_00157F98() != 0) {
    }

    RAC4_WORD(int32_t, FOR_TWO) = 1;
    func_0049B1A0(0, TITLE_PAGE);
}

/* 0x004A2158, the page of New Game and Load. */
int func_004A2158(int box) {
    const int out = func_004A2158__game(box);

    if (!for_two()) {
        return out;
    }
    if (g_rows == 0) {
        g_rows = openrac_guest_static(ROWS * sizeof(Row) + TEXT_BYTES);
    }

    Row* const rows = (Row*)G(g_rows);
    const gaddr text = g_rows + ROWS * (gaddr)sizeof(Row);

    memcpy(rows, G(OPENRAC_DATA(TITLE_ROWS)), ROW_ONLINE * sizeof(Row));
    rows[ROW_ONLINE] = rows[ROW_ONLINE - 1];
    rows[ROW_ONLINE].on = 1;
    rows[ROW_ONLINE].text = text;
    /* The same in the font's letters: no language writes it with an accent. */
    rac4_front_copy((char*)G(text), TEXT_BYTES, openrac_say("ONLINE"));
    func_004A0040(box, ROWS, g_rows);

    /* It opened with room for two rows: once more, for three. */
    const gaddr at = OPENRAC_DATA(BOXES) + (gaddr)box * BOX_BYTES;

    GREF(uint8_t, at + BOX_OPEN) = 0;
    func_0049F2F0(box, GREF(int32_t, at + BOX_THEN));

    return out;
}

/* 0x004A22E8, New Game chosen. */
void func_004A22E8(void) {
    if (!asks_for_controller()) {
        func_004A22E8__game();
    }
}

/* 0x004A2308, Load chosen, and ONLINE, which has its call. */
void func_004A2308(void) {
    if (for_two() && RAC4_WORD(int32_t, BOXES + BOX_CURSOR) == ROW_ONLINE) {
        rac4_front_want_coop();
        func_004A20C8();
        RAC4_WORD(int32_t, MENUS_BEGIN) = BEGIN_NETWORK;
    } else if (!asks_for_controller()) {
        func_004A2308__game();
    }
}
