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
 *
 * In a split screen each player's page is drawn in his view, and its parts go to the view's edges
 * (split_view, below).
 */
#include "draw_state.h"
#include "mp_chat.h"
#include "openrac/frame.h"
#include "openrac/game_host.h"
#include "openrac/ui.h"
#include "views.h"

/* The interface's pages, one a player and the one over them all, and whose is the current. */
#define INTERFACE_PAGES 0x0022203Cu
#define CURRENT_PLAYER 0x14u
#define EVERY_PLAYER 4
/* How the screen is split: 0 one view, 1 two, 2 three, 3 four. */
#define SPLIT_SCREEN 0x0021EDC8u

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
void func_0050C2B0__game(gaddr element, float opacity, int rect, int arg);

void func_L00_005940A0__game(void);
/* The view layout of player `player`, and a layout's place on the screen. */
int func_00448A68(int player);
gaddr func_00448A20(int layout);

/* The page being drawn, 0 for none. */
static gaddr s_page;
/* The split screen's own frame is being drawn. */
static int s_frame;

/* The slot of the page being drawn that holds `element`, -1 for a part of one. */
static int slot_of(gaddr element) {
    for (unsigned i = 0; s_page != 0 && i < SLOTS; ++i) {
        if (GREF(gaddr, s_page + PAGE_SLOTS + 4u * i) == element) {
            return (int)i;
        }
    }

    return -1;
}

/* The view of the player whose page is drawn in a split screen, as rac3_split_part gives the HUD's
 * (rac3-pal/host/mp_maps.c). The game lays the page out in its view's part of a 4:3 screen; in a wider
 * picture each view is as much wider as the picture is, about its middle, and the HUD's parts go out
 * to the view's own edges. 0 outside a split screen, and for the page over all views. */
static int split_view(openrac_ui_split_view* view) {
    const gaddr manager = RAC4_WORD(gaddr, INTERFACE_PAGES);
    const int player = manager != 0 ? GREF(int32_t, manager + CURRENT_PLAYER) : EVERY_PLAYER;

    const float wider = openrac_game_picture_wider();

    if (RAC4_WORD(int32_t, SPLIT_SCREEN) == 0 || player < 0 || player >= EVERY_PLAYER
        || wider <= 1.001f) {
        return 0;
    }

    /* The view's place, in parts of the screen: left, right, top, bottom. */
    const gaddr place = func_00448A20(func_00448A68(player));
    int width, height;

    rac4_screen_size(&width, &height);

    const float w = (float)width, h = (float)height;
    const float left = GREF(float, place) * w, right = GREF(float, place + 4u) * w;

    *view = (openrac_ui_split_view){
        .rect = {
            0.5f * w + (left - 0.5f * w) * wider,
            GREF(float, place + 8u) * h,
            0.5f * w + (right - 0.5f * w) * wider,
            GREF(float, place + 12u) * h
        },
        .canvas = {left, GREF(float, place + 8u) * h, right, GREF(float, place + 12u) * h},
        .scale = 1.0f,
        /* The player's setting, for a view's share of the picture. */
        .side = (float)openrac_game_hud_side() * (right - left) / w,
    };

    return 1;
}

/* 0x005002A8: draws the current page, `page` the address of its place in the manager. */
void func_005002A8(gaddr page) {
    openrac_ui_split_view view;
    const int split = split_view(&view);

    /* The page over a split screen's frame is no part of it. */
    if (s_frame) {
        openrac_frame_wide(0);
    }

    rac4_view_interface(1);

    if (split) {
        openrac_ui_view(&view);
    }

    s_page = GREF(gaddr, page);
    func_005002A8__game(page);
    s_page = 0;

    if (split) {
        openrac_ui_view(NULL);
    }

    /* What the view draws next stands over the world again. */
    rac4_view_interface(0);

    if (s_frame) {
        openrac_frame_wide(1);
    }
}

/* Level 0's 0x005940A0, the same in every level: the lines between the views of a split screen and
 * the panels beside them, over the whole of a wider window as the views are. */
void func_L00_005940A0(void) {
    s_frame = 1;
    openrac_frame_wide(1);
    func_L00_005940A0__game();
    openrac_frame_wide(0);
    s_frame = 0;
}

/* Whether the element in `slot` is of the HUD and the view shows a full page of the port's instead:
 * the online chat's composer, or the scores (mp_hud.c). Messages and menus stay. */
static int covered(int slot) {
    const gaddr manager = RAC4_WORD(gaddr, INTERFACE_PAGES);

    switch (slot) {
    case SLOT_COUNTERS:
    case SLOT_DPAD:
    case SLOT_RADAR:
    case SLOT_WEAPON:
    case SLOT_METER:
    case SLOT_QUICK_SELECT:
    case SLOT_POPUPS:
    case SLOT_PROMPTS:
        return manager != 0 && rac4_match_hud_covered(GREF(int32_t, manager + CURRENT_PLAYER));
    default:
        return 0;
    }
}

/* 0x0050C2B0: draws an element of the interface, one of the page's slots or a group's part. `rect` (its
 * parent's rectangle) and `arg` stay in $a1 and $a2 for the element's own draw function, so the game's C
 * does not name them (hostgen.json extra_params). */
void func_0050C2B0(gaddr element, float opacity, int rect, int arg) {
    const int slot = slot_of(element);

    if (covered(slot)) {
        return;
    }

    switch (slot) {
    case SLOT_COUNTERS:
    case SLOT_DPAD:
    case SLOT_RADAR:
    case SLOT_METER:
    case SLOT_QUICK_SELECT:
    case SLOT_POPUPS:
    case SLOT_PROMPTS:
        openrac_ui_place_begin(openrac_game_hud_side());
        func_0050C2B0__game(element, opacity, rect, arg);
        openrac_ui_place_end();
        break;

    case SLOT_WEAPON:
        /* The weapon's parts reach past the middle third by themselves. In a tall view of a split
         * screen the panel still goes up to the edge. */
        openrac_ui_place_begin(openrac_game_hud_side());
        openrac_ui_place_hold_across(1);
        func_0050C2B0__game(element, opacity, rect, arg);
        openrac_ui_place_hold_across(0);
        openrac_ui_place_end();
        break;

    default:
        func_0050C2B0__game(element, opacity, rect, arg);
        break;
    }
}
