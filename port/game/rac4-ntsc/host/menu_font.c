/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Deadlocked's fonts and its menus' selected row for the mouse (menu_font.h), as Up Your Arsenal's
 * (rac3-pal/host/menu_font.c). That game's rows are found by the box behind the selected one; this
 * one keeps the box itself: four selection frames a player and four over all players, each moving
 * from where it was to the row chosen (0x0049BFC0 sets one, 0x0049BAB0 draws it).
 */
#include "menu_font.h"

#include "draw_state.h"

/* The font in use: its glyphs, two words each. */
#define FONT_GLYPHS 0x0021DE8Cu
/* The selection frames: whether the shared ones are up, theirs, and the first player's. */
#define SHARED_UP 0x00306F28u
#define SHARED_FRAMES 0x00306F2Cu
#define PLAYER_FRAMES 0x003070D8u
#define FRAMES 4
#define FRAME_BYTES 0x34u
/* A frame: the way left to go (x, y, width, height), where it started, and how strongly it shows.
 * The places are middles, in parts of the player's view. */
#define FRAME_WAY 0x04u
#define FRAME_START 0x14u
#define FRAME_WANTED 0x24u
#define FRAME_SHOWN 0x28u

static int is_glyph(int u, int v, uint32_t code) {
    const gaddr glyphs = RAC4_WORD(gaddr, FONT_GLYPHS);

    /* No font yet. */
    if (glyphs == 0 || glyphs >= GUEST_RAM_SIZE - 0x1000u) {
        return 0;
    }

    return (int)((GREF(uint32_t, glyphs + 8u * code) >> 16) & 0x1FFu) == u
           && (int)(GREF(uint32_t, glyphs + 8u * code + 4u) & 0x1FFu) == v;
}

const openrac_menu_font rac4_menu_font = {.is_glyph = is_glyph, .two_bytes = 0x80};

void openrac_rac4_menu_screen(float* width, float* height) {
    int w, h;

    rac4_screen_size(&w, &h);
    *width = (float)w;
    *height = (float)h;
}

int openrac_rac4_menu_bar(float bar[4]) {
    const int shared = RAC4_WORD(int32_t, SHARED_UP) != 0;
    const gaddr frames = OPENRAC_DATA(shared ? SHARED_FRAMES : PLAYER_FRAMES);
    float screen[2];

    openrac_rac4_menu_screen(&screen[0], &screen[1]);

    /* The first frame that shows: a page has more than one only for its other columns. */
    for (gaddr i = 0; i < FRAMES; ++i) {
        const gaddr frame = frames + i * FRAME_BYTES;
        float to[4];

        if (GREF(uint8_t, frame + FRAME_WANTED) == 0 || GREF(float, frame + FRAME_SHOWN) <= 0.0f) {
            continue;
        }

        for (gaddr k = 0; k < 4; ++k) {
            to[k] = GREF(float, frame + FRAME_START + 4u * k) + GREF(float, frame + FRAME_WAY + 4u * k);
        }

        /* Middle and size to the four sides. */
        for (int k = 0; k < 2; ++k) {
            bar[k] = (to[k] - 0.5f * to[k + 2]) * screen[k];
            bar[k + 2] = (to[k] + 0.5f * to[k + 2]) * screen[k];
        }

        return bar[2] > bar[0] && bar[3] > bar[1];
    }

    return 0;
}
