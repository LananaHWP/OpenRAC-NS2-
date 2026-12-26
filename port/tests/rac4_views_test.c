/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's split screen (rac4-ntsc/host/views.c) with no disc: the game's layout routine is played
 * by one that does the same sums, on game memory laid out as the game lays it, and what the recorder,
 * the shared 2D and the view tests are told is checked.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/rac4-ntsc/host/draw_state.h"
#include "../game/rac4-ntsc/host/views.h"
#include "openrac/frame.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/ui.h"

void func_L00_005AEA40(int layout);
void func_004970F8(int again);

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;
gaddr openrac_relocate_low = 0xFFFFFFFFu, openrac_relocate_high = 0;

/* The game's words: its rows, its view context and its 2D's rectangle. */
enum {
    ROWS = 0x003D74B0,
    CONTEXT = 0x00237240,
    RECT = 0x001D3F40,
    SPLIT = 0x0021EDC8
};

#define WIDTH 512.0f
#define HEIGHT 416.0f
/* The tangent of half the game's view for one player. */
#define ANGLE 0.62f

static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "rac4 views check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)
#define NEAR(a, b) (fabsf((a) - (b)) < 0.51f)

gaddr openrac_relocate_data(gaddr address) {
    return address;
}

static float wider = 1.0f;
static int beside;

float openrac_game_picture_wider(void) {
    return wider;
}

int openrac_game_option(const char* key, int fallback) {
    CHECK(strcmp(key, "game_split_screen") == 0 && fallback == 0);
    return beside;
}

void rac4_screen_size(int* width, int* height) {
    *width = (int)WIDTH;
    *height = (int)HEIGHT;
}

/* What the recorder and the shared 2D were told. */
static int begun, ended, view;
static openrac_frame_viewport share;
static openrac_ui_split_view over;
static int over_set;

void openrac_frame_screen(float width, float height) {
    CHECK(width == WIDTH && height == HEIGHT);
}

void openrac_frame_view_begin(int v, const openrac_frame_viewport* rect) {
    ++begun;
    view = v;
    share = *rect;
}

void openrac_frame_view_end(void) {
    ++ended;
}

void openrac_ui_view(const openrac_ui_split_view* v) {
    over_set = v != NULL;

    if (v != NULL) {
        over = *v;
    }
}

void openrac_frame_wide(int on) {
    (void)on;
}

void func_00447988(void) {}

/* The game's HUD: no layout of its own is asked for. */
void func_004970F8__game(int again) {
    (void)again;
}

int func_00497810__game(unsigned player) {
    (void)player;
    return 0;
}

int func_00497848__game(unsigned player) {
    (void)player;
    return 0;
}

void func_00497880__game(int player, gaddr x, gaddr y) {
    (void)player, (void)x, (void)y;
}

gaddr func_00448A20(int layout) {
    return ROWS + 0x28u * (gaddr)layout;
}

static float row(int layout, int field) {
    return GREF(float, func_00448A20(layout) + 4u * (gaddr)field);
}

/* Half the game's view in pixels, and its middle. */
static float half_w, half_h, middle_x, middle_y;

/* The game's own: the view context from the row (0x005AEA40 and 0x00447BA8). */
void func_L00_005AEA40__game(int layout) {
    const float x = ANGLE * row(layout, 9);
    float y = x * 0.775f;

    /* Two players' low view. */
    if (GREF(int32_t, SPLIT) == 1 && GREF(int32_t, func_00448A20(layout) + 0x20u) != 0) {
        y /= 1.66666f;
    }

    GREF(float, CONTEXT + 0xB0) = x;
    GREF(float, CONTEXT + 0xB4) = y;
    half_w = WIDTH * row(layout, 4) * 0.5f;
    half_h = HEIGHT * row(layout, 5) * 0.5f;
    middle_x = WIDTH * (0.5f + row(layout, 6));
    middle_y = HEIGHT * (0.5f + row(layout, 7));
}

static void stock_rows(void) {
    static const float rows[10][10] = {
        {0, 1, 0, 1, 1, 1, 0, 0, 0, 1},
        {0, 1, 0, 0.5f, 1, 0.5f, 0, -0.25f, 1, 1.33333f},
        {0, 1, 0.5f, 1, 1, 0.5f, 0, 0.25f, 1, 1.33333f},
        {0, 0.5f, 0, 0.5f, 0.5f, 0.5f, -0.25f, -0.25f, 1, 1},
        {0, 0.5f, 0.5f, 1, 0.5f, 0.5f, -0.25f, 0.25f, 1, 1},
        {0.5f, 1, 0.5f, 1, 0.5f, 0.5f, 0.25f, 0.25f, 1, 1},
        {0, 0.5f, 0, 0.5f, 0.5f, 0.5f, -0.25f, -0.25f, 1, 1},
        {0.5f, 1, 0, 0.5f, 0.5f, 0.5f, 0.25f, -0.25f, 1, 1},
        {0, 0.5f, 0.5f, 1, 0.5f, 0.5f, -0.25f, 0.25f, 1, 1},
        {0.5f, 1, 0.5f, 1, 0.5f, 0.5f, 0.25f, 0.25f, 1, 1},
    };

    for (int i = 0; i < 10; ++i) {
        memcpy(G(func_00448A20(i)), rows[i], 0x28);
        GREF(int32_t, func_00448A20(i) + 0x20u) = i != 0;
    }
}

/* A point of the world a tenth right of and above the camera's middle: where the game puts it, through
 * the shared 2D, meets where the window draws it, to within a twentieth. */
static void check_points(void) {
    const float tan_y = GREF(float, CONTEXT + 0xB4), tan_x = GREF(float, CONTEXT + 0xB0);
    const float across = over.rect[2] - over.rect[0], down = over.rect[3] - over.rect[1];
    const float shown = tan_x * rac4_view_wider();
    const float game_x = middle_x + 0.1f / tan_x * half_w,
                game_y = middle_y - 0.1f / tan_y * half_h;
    const float at_x =
        game_x + (over.rect[0] + over.rect[2] - over.canvas[0] - over.canvas[2]) * 0.5f;
    const float at_y =
        game_y + (over.rect[1] + over.rect[3] - over.canvas[1] - over.canvas[3]) * 0.5f;
    const float drawn_x = (over.rect[0] + over.rect[2] + across * 0.1f / shown) * 0.5f;
    const float drawn_y = (over.rect[1] + over.rect[3] - down * 0.1f / tan_y) * 0.5f;

    CHECK(fabsf(at_x - drawn_x) < 0.05f * across * 0.1f / shown);
    CHECK(fabsf(at_y - drawn_y) < 0.5f);
    /* The game's canvas is as large as what the view covers. */
    CHECK(
        NEAR(over.canvas[2] - over.canvas[0], across) && NEAR(over.canvas[3] - over.canvas[1], down)
    );
}

static int rect_is(int w, int h, int x0, int y0) {
    const int32_t* r = (const int32_t*)G(RECT);

    return r[0] == w && r[1] == h && r[2] == x0 + w / 2 && r[3] == y0 + h / 2
           && r[4] == (2048 - 256 + x0) * 16 && r[5] == (2048 - 208 + y0) * 16
           && r[6] == r[4] + w * 16 && r[7] == r[5] + h * 16;
}

/* A box the game draws in the frame: whether it was turned into the standing line. */
static int turned(int y0, int y1, int x0, int x1) {
    const int was = y0 * 7 + y1 * 5 + x0 * 3 + x1;

    rac4_view_line(&y0, &y1, &x0, &x1);

    if (y0 * 7 + y1 * 5 + x0 * 3 + x1 == was) {
        return 0;
    }

    CHECK(y0 == 0 && y1 == 416 && x0 == 255 && x1 == 257);
    return 1;
}

/* A picture of `players` views from layout `first`, on a picture `w` times the game's width. */
static void picture(int players, int first, float w, int side) {
    begun = ended = 0;
    wider = w;
    beside = side;
    GREF(int32_t, SPLIT) = players - 1;
    CHECK(!rac4_views_drawing());
    /* The option counts from the HUD's layout on. */
    func_004970F8(0);

    for (int i = 0; i < players; ++i) {
        func_L00_005AEA40(first + i);
        CHECK(rac4_views_drawing() && begun == i + 1 && ended == i && view == i && over_set);
        check_points();

        /* The interface: the game's part of its own screen, of two tall views the upper half. */
        const int half = players == 2 && side;

        rac4_view_interface(1);
        CHECK(rect_is(
            (int)(share.x1 - share.x0),
            (int)(share.y1 - share.y0) >> half,
            (int)share.x0,
            (int)share.y0
        ));
        rac4_view_interface(0);
        CHECK(over_set && !turned(208, 209, 0, 512));
        /* The option is the picture's: it does not change between two views. */
        beside = side ^ 1;
    }

    beside = side;
    func_L00_005AEA40(0);
    CHECK(!rac4_views_drawing() && ended == players && !over_set);
    CHECK(rac4_view_wider() == w);
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    stock_rows();

    /* One player: no view, the game's row as it was. */
    func_L00_005AEA40(0);
    CHECK(begun == 0 && ended == 0 && !rac4_views_drawing() && row(0, 4) == 1.0f);

    /* Two, one above the other, at 4:3 and at 16:9: each half of the whole picture. */
    for (int wide = 0; wide < 2; ++wide) {
        const float w = wide ? 4.0f / 3.0f : 1.0f;

        picture(2, 1, w, 0);
        CHECK(share.x0 == 0.0f && share.x1 == 512.0f && share.y0 == 208.0f && share.y1 == 416.0f);
        CHECK(NEAR(over.rect[0], 256.0f - 256.0f * w) && NEAR(over.rect[2], 256.0f + 256.0f * w));
        CHECK(!turned(208, 209, 0, 512));

        /* Effects are kept as far to the sides as the views show them. */
        CHECK(rac4_views_wider() > 1.6f * w);

        /* Side by side: the line between them stands, once, and no other box is touched. */
        picture(2, 1, w, 1);
        CHECK(share.x0 == 256.0f && share.x1 == 512.0f && share.y0 == 0.0f && share.y1 == 416.0f);
        CHECK(NEAR(over.rect[0], 256.0f) && NEAR(over.rect[2], 256.0f + 256.0f * w));
        CHECK(!turned(100, 200, 0, 512) && turned(208, 209, 0, 512) && !turned(208, 209, 0, 512));

        /* Three and four: the game's quarters, their rows untouched. */
        picture(3, 3, w, 0);
        CHECK(share.x0 == 256.0f && share.y0 == 208.0f && row(5, 9) == 1.0f && row(5, 4) == 0.5f);
        picture(4, 6, w, 1);
        CHECK(share.x0 == 256.0f && share.y0 == 208.0f && !turned(208, 209, 0, 512));
    }

    /* One player again. */
    GREF(int32_t, SPLIT) = 0;
    CHECK(rac4_views_wider() == wider);
    puts("rac4 views: two players' halves, quarters, the line between and the view tests");
    return 0;
}
