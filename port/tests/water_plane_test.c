/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The open water of the later games (common/lib/water_plane.c) as strips, from a view and a water made
 * up here: where its grid lies, how far it reaches in a wider picture, its waves, its two layers and
 * the settings each is drawn with.
 */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/common/lib/water_plane.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;
gaddr openrac_guest_sp = 0x01FF0000u;

gaddr openrac_guest_frame(uint32_t size) {
    openrac_guest_sp = (openrac_guest_sp - size) & ~15u;
    return openrac_guest_sp;
}

static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "water plane check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)

static const unsigned char fix_on = 1;

const unsigned char* openrac_game_fix(const char* key) {
    (void)key;
    return &fix_on;
}

float openrac_game_view_opened(void) {
    return 1.0f;
}

/* The settings in effect, and what the strips came to. */
static uint64_t settings[0x100];
static int begun, strips, plains;
static float side, far_x, low, high;
static uint32_t first_colour;

static void set(int name, uint64_t word) {
    settings[name] = word;
}

static uint64_t texture(int n) {
    return 0x1000u + (uint64_t)n;
}

static void begin(void) {
    ++begun;
}

/* The reflection first, then the surface over it, each with its own tests. */
static void take(const openrac_strip* strip) {
    const int surface = strips++ & 1;

    /* Two rows of 65 points across the view and 12 past either side. */
    CHECK(begun == 1 && strip->count == 2 * (65 + 2 * 12) && (strip->flags & OPENRAC_STRIP_LIQUID) != 0);
    CHECK(settings[0x47] == (surface ? 0x5000Bu : 0x51001u));
    CHECK(settings[0x42] == ((uint64_t)(surface ? 0x40 : 0x20) << 32 | 0x64u));
    plains += strip->plain;

    /* The surface has effect texture 5 of the game's, the reflection none. */
    if (surface) {
        CHECK(settings[0x06] == 0x1000u + 0x62u + 5u && !strip->plain);
    } else {
        first_colour = GREF(uint32_t, strip->colours);
    }

    for (int i = 0; i < strip->count; ++i) {
        const float* at = (const float*)G(strip->positions + 12u * (gaddr)i);

        CHECK(isfinite(at[0]) && isfinite(at[1]) && isfinite(at[2]));
        side = strips <= 2 ? fmaxf(side, fabsf(at[1])) : side;
        far_x = fmaxf(far_x, at[0]);
        low = fminf(low, at[2]);
        high = fmaxf(high, at[2]);
    }
}

#define VIEW 0x1000u
#define CONTEXT 0x2000u
#define VARS 0x3000u
#define WAVES 0x4000u

/* Draws `water` from nothing drawn. */
static int draw(const openrac_water_plane* water) {
    begun = strips = plains = 0;
    side = far_x = high = 0.0f;
    low = 1000.0f;
    memset(settings, 0, sizeof settings);
    return openrac_water_plane_draw(water);
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);

    /* The eye 40 units up, looking along x. */
    GREF(float, VIEW + 0x148u) = 40.0f;
    GREF(float, VIEW + 0x160u) = 1.0f;
    GREF(float, VIEW + 0x174u) = 1.0f;
    GREF(float, VIEW + 0x188u) = 1.0f;
    GREF(float, CONTEXT + 0xB0u) = 0.6f;
    GREF(float, CONTEXT + 0xB4u) = 0.45f;

    /* The water at height 2: a surface texture and no reflection's. */
    GREF(int32_t, VARS + 0x00u) = 5;
    GREF(int32_t, VARS + 0x04u) = -1;
    GREF(float, VARS + 0x24u) = 8.0f;
    GREF(uint8_t, VARS + 0x33u) = 0x40;
    GREF(uint8_t, VARS + 0x34u) = 0x60;
    GREF(uint8_t, VARS + 0x37u) = 0x20;
    GREF(float, VARS + 0x4Cu) = 2.0f;

    openrac_water_plane water =
        {.view = VIEW,
         .context = CONTEXT,
         .vars = VARS,
         .waves = WAVES,
         .row_unit = 1.0f,
         .picture_wider = 1.0f,
         .texture_base = 0x62,
         .white_texture = -1,
         .tests_after = 0x50000u,
         .set = set,
         .texture = texture,
         .begin = begin,
         .strip = take};

    /* 105 rows make 104 pairs of two layers, flat at the water's height, out to the horizon. */
    CHECK(draw(&water) == 1 && strips == 208 && plains == 104);
    CHECK(low == 2.0f && high == 2.0f && far_x > 900.0f);
    CHECK((first_colour & 0xFFu) == 0x60u && settings[0x47] == 0x50000u);

    /* A wider picture's water reaches further to the sides. */
    const float narrow = side;

    water.picture_wider = 1.75f;
    CHECK(draw(&water) == 1 && side > narrow * 1.7f);
    water.picture_wider = 1.0f;

    /* With a white texture for the missing one, which doubles a colour, half of it. */
    water.white_texture = 0x16;
    CHECK(draw(&water) == 1 && plains == 0 && (first_colour & 0xFFu) == 0x30u);
    water.white_texture = -1;

    /* One wave of half a unit. */
    GREF(float, WAVES) = 0.5f;
    GREF(float, WAVES + 0x10u) = 0.7f;
    water.reach = 0.5f;
    CHECK(draw(&water) == 1 && low < 1.6f && low >= 1.5f && high > 2.4f && high <= 2.5f);

    /* From under the water, and looking up, nothing. */
    GREF(float, VIEW + 0x148u) = 1.0f;
    CHECK(draw(&water) == 0 && begun == 0 && strips == 0);
    free(openrac_guest_base);

    return 0;
}
