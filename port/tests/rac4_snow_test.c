/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's snow (rac4-ntsc/host/snow.c) with no disc: a camera and a weather made up here, and the
 * quads the window gets: in view, one identity a flake from picture to picture, moved by the wind.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/common/lib/world_quad.h"
#include "../game/rac4-ntsc/host/textures.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"

void func_L00_005E1E20(void);

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;
gaddr openrac_relocate_low, openrac_relocate_high;

enum {
    SNOW = 0x00270EC0,
    CONTEXT = 0x00237240,
    VIEW = 0x0021DD9C,
    PICTURE = 0x00274D9C
};

/* The weather's cell and period, and the camera's tangents and near distance, in the game's units. */
#define SIDE 3500.0f
#define PERIOD 28000.0f
#define TAN_X 0.62f
#define TAN_Y 0.48f
#define NEAR_AT 200.0f

static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "rac4 snow check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)

gaddr openrac_relocate_data(gaddr address) {
    return address;
}

gaddr openrac_relocate_level_data(int from, gaddr address) {
    CHECK(from == 0);
    return address;
}

static const unsigned char fix_on = 1;
static float wider = 1.0f;

const unsigned char* openrac_game_fix(const char* key) {
    CHECK(strcmp(key, "fix_wide_moby_effects") == 0);
    return &fix_on;
}

float openrac_game_view_opened(void) {
    return 1.0f;
}

/* Supplies the window's width to the single view in views.c. */
float openrac_game_picture_wider(void) {
    return wider;
}

int rac4_strip_image(uint64_t texture, openrac_game_ui_image* out) {
    /* Eight texels a side of 32 bits at the place the game loaded them, with their own alpha. */
    CHECK(texture == (0x4CC004000ull | 0x2A40u));
    out->width = out->height = 8;
    return OPENRAC_STRIP_IMAGE;
}

openrac_strip_settings openrac_strip_state_now(void) {
    return (openrac_strip_settings){.depth = 0x31000118u};
}

enum {
    MOST = 20000
};

static openrac_game_quad quads[2][MOST];
static int counts[2], now;

void openrac_world_quad_draw(openrac_world_quad* quad, int found) {
    CHECK(found == OPENRAC_STRIP_IMAGE && quad->quad.image.width == 8);
    CHECK(quad->settings.blend == 0x44 && quad->settings.tests == 0x73001);
    CHECK(quad->settings.depth == 0x31000118u && counts[now] < MOST && quad->quad.id != 0);
    quads[now][counts[now]++] = quad->quad;
}

/* The game's own: a tick of wind on the drift. */
static float drift_tick;

void func_L00_005E1E20__game(void) {
    float drift = GREF(float, SNOW + 0x120) + drift_tick;

    drift += drift < 0.0f ? PERIOD : drift >= PERIOD ? -PERIOD : 0.0f;
    GREF(float, SNOW + 0x120) = drift;
    GREF(int32_t, SNOW + 0x17C) += 1;
}

/* Looks along x from the origin: y goes to the left, z up. */
static void set_up(void) {
    const float across[3] = {0.0f, -1.0f, 0.0f}, down[3] = {0.0f, 0.0f, -1.0f},
                in[3] = {1.0f, 0.0f, 0.0f};

    for (int i = 0; i < 3; ++i) {
        const gaddr row = SNOW + 0xC0u + 16u * (gaddr)i;

        GREF(float, row) = across[i] / (TAN_X * NEAR_AT);
        GREF(float, row + 4u) = down[i] / (TAN_Y * NEAR_AT);
        GREF(float, row + 8u) = in[i] / NEAR_AT;
        GREF(float, row + 12u) = in[i] / NEAR_AT;
    }

    GREF(float, SNOW + 0x150) = TAN_X;
    GREF(float, SNOW + 0x154) = TAN_Y;
    GREF(float, SNOW + 0x158) = NEAR_AT;
    GREF(float, SNOW + 0x15C) = 10000.0f;
    GREF(float, SNOW + 0x160) = 1.25f;
    GREF(float, SNOW + 0x164) = 1.5f;
    GREF(float, SNOW + 0x168) = 1.75f;
    GREF(float, SNOW + 0x16C) = 1.1f;
    GREF(float, SNOW + 0x3EC8) = SIDE;
    GREF(float, SNOW + 0x3ECC) = PERIOD;
    GREF(float, SNOW + 0x3EFC) = 1.0f;
    GREF(float, SNOW + 0x3F00) = 160.0f;
    GREF(float, SNOW + 0x3F04) = 120.0f;
    GREF(float, SNOW + 0x3F08) = 90.0f;
    GREF(float, SNOW + 0x3F0C) = 48.0f;
    GREF(float, SNOW + 0x3F10) = 10.0f;
    GREF(float, SNOW + 0x3F14) = 250.0f;
    GREF(float, SNOW + 0x3F18) = 20.0f;
    GREF(float, SNOW + 0x3F20) = 1000.0f;
    GREF(float, CONTEXT + 0xA0) = NEAR_AT;
    GREF(float, CONTEXT + 0x190) = 256.0f;
    GREF(float, CONTEXT + 0x194) = 208.0f;
    GREF(uint32_t, PICTURE) = 0x2A40u << 8;
}

/* A picture of the snow; how many of its flakes the last one had too. */
static int picture(void) {
    int kept = 0;

    now ^= 1;
    counts[now] = 0;
    func_L00_005E1E20();

    for (int i = 0; i < counts[now]; ++i) {
        for (int j = 0; j < counts[now ^ 1]; ++j) {
            kept += quads[now][i].id == quads[now ^ 1][j].id;
        }
    }

    return kept;
}

/* The middle of a quad, along `axis`. */
static float middle(const openrac_game_quad* q, int axis) {
    return 0.25f
           * (q->corner[0][axis] + q->corner[1][axis] + q->corner[2][axis] + q->corner[3][axis]);
}

/* How far to the side the picture's flakes go, for each unit ahead. */
static float widest(void) {
    float most = 0.0f;

    for (int i = 0; i < counts[now]; ++i) {
        const openrac_game_quad* q = &quads[now][i];

        CHECK(
            middle(q, 0) > 0.0f && (q->rgba[0] & 0xFFFFFFu) == 0x5A78A0u && q->rgba[0] >> 24 <= 48
        );
        most = fmaxf(most, fabsf(middle(q, 1)) / middle(q, 0));
    }

    return most;
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    set_up();

    /* No flakes for a weather without any. */
    GREF(float, SNOW + 0x3F18) = 0.0f;
    CHECK(picture() == 0 && counts[now] == 0);
    GREF(float, SNOW + 0x3F18) = 20.0f;

    /* Still air: the same flakes in the same places, all in view. */
    picture();

    const int narrow = counts[now];

    CHECK(narrow > 60 && narrow < 400 && widest() < TAN_X * 1.02f);
    CHECK(picture() == narrow && counts[now] == narrow);
    CHECK(middle(&quads[0][3], 2) == middle(&quads[1][3], 2));

    /* Wind along x, over the drift's return to its start: each flake keeps its identity, and is a tick
     * of wind further on. */
    drift_tick = 60.0f;
    GREF(float, SNOW + 0x140) = 60.0f * 60.0f;
    GREF(float, SNOW + 0x120) = PERIOD - 90.0f;
    picture();

    for (int tick = 0; tick < 6; ++tick) {
        CHECK(picture() > counts[now] * 8 / 10);

        for (int i = 0; i < counts[now]; ++i) {
            for (int j = 0; j < counts[now ^ 1]; ++j) {
                const float moved = middle(&quads[now][i], 0) - middle(&quads[now ^ 1][j], 0);

                CHECK(
                    quads[now][i].id != quads[now ^ 1][j].id
                    || fabsf(moved - 60.0f / 1024.0f) < 0.02f
                );
            }
        }
    }

    /* A wide picture has them out to its sides, and as many more. */
    wider = 4.0f / 3.0f;
    picture();
    picture();
    CHECK(widest() > TAN_X * 1.2f && widest() < TAN_X * wider * 1.02f);
    CHECK(counts[now] > narrow * 11 / 10);

    /* Another player's view knows nothing of this one's last picture: its flakes stand there. */
    GREF(int32_t, VIEW) = 1;
    CHECK(picture() == 0 && counts[now] > 0);

    /* Only those before the plane. */
    GREF(float, SNOW + 0x3EF8) = 1.0f;
    GREF(float, SNOW + 0x3EFC) = 0.0f;
    picture();

    for (int i = 0; i < counts[now]; ++i) {
        CHECK(middle(&quads[now][i], 2) > -0.6f);
    }

    puts("rac4 snow: flakes in view, their identity, the wind, a wide picture and the plane");
    return 0;
}
