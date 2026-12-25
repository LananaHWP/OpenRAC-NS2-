/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/* Deadlocked's menus for the mouse and the keyboard (menu_font.c, key_caps.c): its fonts for the
 * record of printed texts, the row a menu has selected, and the keys shown for the pad's buttons. */
#pragma once

#include "../../common/lib/menu_texts.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The button icons' glyph codes: Cross, Circle, Triangle, Square, L1, R1, L2, R2 and the sticks. */
#define RAC4_FIRST_ICON 0x10
#define RAC4_LAST_ICON 0x19
#define RAC4_ICONS (RAC4_LAST_ICON - RAC4_FIRST_ICON + 1)

/* How this game's font reads a text. */
extern const openrac_menu_font rac4_menu_font;

/* The size, in pixels, of the screen the recorded places are on. */
void openrac_rac4_menu_screen(float* width, float* height);

/* The selected row of the first player's menu, left, top, right and bottom in those pixels: where it
 * is going while it moves. 0 when no menu shows one. */
int openrac_rac4_menu_bar(float bar[4]);

/* The keys drawn in place of the button icons in texts, by glyph code from RAC4_FIRST_ICON: one or
 * two lines of capitals ("W", "NUM\n4"); an empty one, or null `labels`, leaves the game's icon. */
void openrac_rac4_key_icons(const char* const labels[RAC4_ICONS]);

/* ui2d.c: draws the key of the icon at the cell (u, v) of the font's icon picture over `rect`, as
 * strong as `alpha` (0x80 full). 0 when there is none, and the game's icon is drawn. */
int rac4_key_cap(int u, int v, const float rect[4], uint32_t alpha);

#ifdef __cplusplus
}
#endif
