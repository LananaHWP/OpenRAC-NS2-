/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Deadlocked's HUD in a picture wider than the game's, as Up Your Arsenal's (rac3-pal/host/hud.c,
 * func_L01_00478B10 and draw_element): with "HUD: Edges" the draw of the interface's page is a
 * placement of the shared 2D layer (openrac_ui_place_begin). What the page draws left or right of
 * the middle third goes out to the picture's sides; nothing is written into the game's elements.
 *
 * One page holds everything, in 0x23 slots (+0x58): the HUD's parts and the pause menu's pages, the
 * map's marks, the message boxes and the results. Only the HUD's slots are placed. Where they lie,
 * in parts of the screen, is in the disc's own layouts (the file at the table of contents' 0x938):
 * the bolts at 0.94, the arena's counters at 0.77 to 0.98 and the meter at 0.92 go right, the
 * directional pad at 0.12 and the quick select at 0.02 to 0.27 go left, the weapon and the health
 * (0.32 to 0.68, two groups that touch) stay in the middle as one.
 */
#include "draw_state.h"
#include "openrac/game_host.h"
#include "openrac/ui.h"

#define PAGE_SLOTS 0x58u
#define SLOTS 0x23u

/* The slots of the HUD's parts (func_00505B70's first argument at each part's set-up). */
enum {
    SLOT_COUNTERS = 0x05, /* the bolts, and the arena's and the vehicles' counters */
    SLOT_DPAD = 0x06,
    SLOT_RADAR = 0x07,
    SLOT_WEAPON = 0x08, /* the weapon, its ammunition and the health */
    SLOT_METER = 0x0A,
    SLOT_QUICK_SELECT = 0x0B,
    SLOT_POPUPS = 0x16,
    SLOT_PROMPTS = 0x17
};

void func_005002A8__game(gaddr page);
void func_0050C2B0__game(gaddr element, float opacity);

/* The page being drawn, 0 for none. */
static gaddr s_page;

/* The slot of the page being drawn that holds `element`, -1 for a part of one. */
static int slot_of(gaddr element) {
    for (unsigned i = 0; s_page != 0 && i < SLOTS; ++i) {
        if (GREF(gaddr, s_page + PAGE_SLOTS + 4u * i) == element) {
            return (int)i;
        }
    }

    return -1;
}

/* 0x005002A8: draws the current page, `page` the address of its place in the manager. */
void func_005002A8(gaddr page) {
    s_page = GREF(gaddr, page);
    func_005002A8__game(page);
    s_page = 0;
}

/* 0x0050C2B0: draws an element of the interface, one of the page's slots or a group's part. */
void func_0050C2B0(gaddr element, float opacity) {
    switch (slot_of(element)) {
    case SLOT_COUNTERS:
    case SLOT_DPAD:
    case SLOT_RADAR:
    case SLOT_METER:
    case SLOT_QUICK_SELECT:
    case SLOT_POPUPS:
    case SLOT_PROMPTS:
        openrac_ui_place_begin(openrac_game_hud_side());
        func_0050C2B0__game(element, opacity);
        openrac_ui_place_end();
        break;

    case SLOT_WEAPON:
        /* The weapon's parts reach past the middle third by themselves. In a tall view of a split
         * screen the panel still goes up to the edge. */
        openrac_ui_place_begin(openrac_game_hud_side());
        openrac_ui_place_hold_across(1);
        func_0050C2B0__game(element, opacity);
        openrac_ui_place_hold_across(0);
        openrac_ui_place_end();
        break;

    default:
        func_0050C2B0__game(element, opacity);
        break;
    }
}
