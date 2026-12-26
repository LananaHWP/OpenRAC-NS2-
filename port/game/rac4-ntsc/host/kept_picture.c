/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The frame under Deadlocked's pause menu, as Up Your Arsenal's (rac3-pal/host/picture.c, whose two
 * functions these are, instruction for instruction). As the menu opens the game reads its frame
 * buffer back to main memory in tiles of 64 by 64, and every frame after writes them over the
 * buffer and draws the menu on top. It reads nothing of the tiles but to write them back, so the
 * window keeps its own frame instead, as sharp and as wide as it was.
 *
 * Some menus open after the game has faded the picture to black: Planet Select from the transporter of
 * DreadZone Station, and CHALLENGES in a level entered without a mission. The frame kept is black then,
 * on the console too, and the page stands on nothing. The port's addition: such a page stands on the
 * view as it was when the fade began, or, when the level has shown none, on the menus' picture. The game
 * holds its fade at black while the page is open and draws it between the two: that one is left out. */
#include "kept_picture.h"

#include <stddef.h>
#include <stdint.h>

#include "draw_state.h"
#include "menu_backdrop.h"
#include "openrac/frame.h"
#include "openrac/guest.h"
#include "rac4_game.h"

#define PAUSE_PICTURE 0x52340012u
#define BEFORE_FADE 0x52340015u
/* The frames drawn since the start, counted by the game. */
#define FRAME_COUNT 0x002211CCu
/* How strong a black cover hides the picture, of 0x80. */
#define HIDDEN 0x70u

/* The last frame with a black cover, how strong it was, and the program BEFORE_FADE was kept in. */
static uint32_t s_covered_at, s_cover;
static uint32_t s_kept_in;
static int s_kept;
/* The last frame that showed one of the port's two pictures under a page. */
static uint32_t s_shown_at;

/* What the menu open now stands on. */
static enum {
    ON_LAST_VIEW,
    ON_VIEW_BEFORE,
    ON_BACKDROP
} s_ground;

int rac4_picture_covered(uint32_t rgba) {
    const uint32_t now = RAC4_WORD(uint32_t, FRAME_COUNT);

    if ((rgba & 0xFFFFFFu) != 0 || rgba >> 24 == 0) {
        return 1;
    }

    /* The first frame of a fade: what it is about to cover. */
    if (now - s_covered_at > 1u) {
        openrac_frame_snapshot(BEFORE_FADE);
        s_kept_in = rac4_program_loads();
        s_kept = 1;
    }

    s_covered_at = now;
    s_cover = rgba >> 24;

    return s_shown_at != now || s_cover < HIDDEN;
}

void func_004E7D90(int to, int frame, int bytes);
void func_L00_006796D0(int from, int frame, int bytes);

/* 0x004E7D90: keeps the last frame drawn with the world in, unless a fade has hidden it. `to`: main memory, `frame`: the buffer
 * in the console's video memory, `bytes`: its size. */
void func_004E7D90(int to, int frame, int bytes) {
    (void)to, (void)frame, (void)bytes;

    /* The menu counts one frame of its own before it gets here. */
    if (RAC4_WORD(uint32_t, FRAME_COUNT) - s_covered_at <= 2u && s_cover >= HIDDEN) {
        s_ground = s_kept && s_kept_in == rac4_program_loads() ? ON_VIEW_BEFORE : ON_BACKDROP;
        return;
    }

    s_ground = ON_LAST_VIEW;
    openrac_frame_snapshot_world(PAUSE_PICTURE);
}

/* 0x006796D0 of level 0, each frame the menu is open: draws the kept frame over the whole window. */
void func_L00_006796D0(int from, int frame, int bytes) {
    (void)from, (void)frame, (void)bytes;

    if (s_ground != ON_LAST_VIEW) {
        s_shown_at = RAC4_WORD(uint32_t, FRAME_COUNT);
    }

    if (s_ground == ON_BACKDROP) {
        rac4_menu_backdrop_draw();
        return;
    }

    openrac_frame_picture(
        s_ground == ON_VIEW_BEFORE ? BEFORE_FADE : PAUSE_PICTURE,
        NULL,
        0x80808080u,
        OPENRAC_BLEND_OPAQUE | OPENRAC_PICTURE_WHOLE
    );
}
