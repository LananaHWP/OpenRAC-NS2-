/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors */
#include "mp_steel.h"

#include <math.h>
#include <string.h>

#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/ui.h"

/* The layouts' file (IDENTIFIED.tsv, gui_layouts), and in it the shapes of the menus' frame, which
 * func_0049C988 places: a pointer to its points, one to its corners' numbers at +0xC, how many
 * there are of each at +0x10 and +0x12, and at +0x14 whether it is lines. */
#define GUI_LAYOUTS 0x00270CC0u
#define SHAPE_CORNERS 0xCu
#define SHAPE_POINT_COUNT 0x10u
#define SHAPE_PART_COUNT 0x12u
#define SHAPE_LINES 0x14u
#define SCREEN_WIDE 512.0f
/* How near a side counts as at it. */
#define SCREEN_EDGE 2.0f
#define SCREEN_HIGH 416.0f
/* A shape's points are in sixteenths of a pixel. */
#define POINT 16.0f

static const uint16_t SHAPES[OPENRAC_STEEL_SHAPES] = {
    0x154, 0x1B8, 0x21C, 0x280, 0x2F4, 0x368, 0x3DC, 0x444, 0x558, 0x5F4,
    0x658, 0x6BC, 0x720, 0x834, 0x8C4, 0x92C, 0x994, 0x9FC, 0xAA8,
};

static void point_of(gaddr points, unsigned number, float* x, float* y) {
    *x = (float)GREF(int16_t, points + 4u * number) / POINT;
    *y = (float)GREF(int16_t, points + 4u * number + 2u) / POINT;
}

int rac4_steel_shape(int number, openrac_front_shape* out) {
    if (number < 0 || number >= OPENRAC_STEEL_SHAPES) {
        return 0;
    }

    const gaddr shape = OPENRAC_DATA(GUI_LAYOUTS) + SHAPES[number];
    const gaddr points = GREF(gaddr, shape);
    const gaddr corners = GREF(gaddr, shape + SHAPE_CORNERS);
    const unsigned count = GREF(uint16_t, shape + SHAPE_POINT_COUNT);
    const unsigned parts = GREF(uint16_t, shape + SHAPE_PART_COUNT);
    const int lines = GREF(uint8_t, shape + SHAPE_LINES) != 0;

    if (points == 0 || points >= GUEST_RAM_SIZE - 0x400u || corners == 0
        || corners >= GUEST_RAM_SIZE - 0x100u || parts > OPENRAC_FRONT_QUADS
        || count > OPENRAC_FRONT_CORNERS || (lines && 4 * parts > OPENRAC_FRONT_CORNERS)) {
        return 0;
    }

    out->quads = (int)parts;
    out->textured = 0;

    if (!lines) {
        out->corners = (int)count;

        for (unsigned n = 0; n < count; n++) {
            point_of(points, n, &out->x[n], &out->y[n]);
        }
        for (unsigned n = 0; n < 4 * parts; n++) {
            const unsigned corner = GREF(uint8_t, corners + n);

            out->quad[n / 4][n % 4] = (uint8_t)(corner < count ? corner : 0);
        }
    } else {
        out->corners = (int)(4 * parts);

        for (unsigned n = 0; n < parts; n++) {
            float x[2], y[2];

            point_of(points, GREF(uint8_t, corners + 2 * n), &x[0], &y[0]);
            point_of(points, GREF(uint8_t, corners + 2 * n + 1), &x[1], &y[1]);

            const float dx = x[1] - x[0], dy = y[1] - y[0];
            const float length = fmaxf(sqrtf(dx * dx + dy * dy), 0.001f);

            for (unsigned k = 0; k < 4; k++) {
                const float side = (k & 1) != 0 ? -0.5f : 0.5f;

                out->x[4 * n + k] = x[k >> 1] - dy / length * side;
                out->y[4 * n + k] = y[k >> 1] + dx / length * side;
                out->quad[n][k] = (uint8_t)(4 * n + k);
            }
        }
    }

    for (int n = 0; n < out->corners; n++) {
        out->x[n] /= SCREEN_WIDE;
        out->y[n] /= SCREEN_HIGH;
    }

    return 1;
}

static void pen_half(
    const float* origin, const float x[4], const float y[4], const uint32_t rgba[4]
) {
    openrac_ui_quad quad;

    memset(&quad, 0, sizeof quad);

    for (int n = 0; n < 4; n++) {
        quad.x[n] = x[n] + (origin != NULL ? origin[0] : 0.0f);
        quad.y[n] = y[n] + (origin != NULL ? origin[1] : 0.0f);
    }

    memcpy(quad.rgba, rgba, sizeof quad.rgba);
    quad.flags = OPENRAC_UI_FLAT | OPENRAC_UI_SHADED;
    openrac_ui_draw_quad(&quad);
}

/* The colour halfway between two. */
static uint32_t between(uint32_t a, uint32_t b) {
    return (a & b) + ((a ^ b) >> 1 & 0x7F7F7F7Fu);
}

static void pen_quad(void* user, const float x[4], const float y[4], const uint32_t rgba[4]) {
    const float* origin = user;

    /* One as wide as the game's screen would be taken for a plate over the whole of a wider window: it
     * goes in two halves. */
    if (origin != NULL && fminf(x[0], x[2]) + origin[0] <= SCREEN_EDGE
        && fmaxf(x[1], x[3]) + origin[0] >= SCREEN_WIDE - SCREEN_EDGE) {
        const float top = (x[0] + x[1]) / 2, bottom = (x[2] + x[3]) / 2;
        const float upper = (y[0] + y[1]) / 2, lower = (y[2] + y[3]) / 2;
        const uint32_t over = between(rgba[0], rgba[1]), under = between(rgba[2], rgba[3]);

        pen_half(
            origin,
            (const float[4]){x[0], top, x[2], bottom},
            (const float[4]){y[0], upper, y[2], lower},
            (const uint32_t[4]){rgba[0], over, rgba[2], under}
        );
        pen_half(
            origin,
            (const float[4]){top, x[1], bottom, x[3]},
            (const float[4]){upper, y[1], lower, y[3]},
            (const uint32_t[4]){over, rgba[1], under, rgba[3]}
        );

        return;
    }

    pen_half(origin, x, y, rgba);
}

static void pen_shape(void* user, int number, float x, float y, uint32_t rgba) {
    static openrac_front_shape shape;
    const uint32_t colours[4] = {rgba, rgba, rgba, rgba};

    if (!rac4_steel_shape(number, &shape)) {
        return;
    }

    for (int n = 0; n < shape.quads; n++) {
        float at_x[4], at_y[4];

        for (int k = 0; k < 4; k++) {
            at_x[k] = x + shape.x[shape.quad[n][k]] * SCREEN_WIDE;
            at_y[k] = y + shape.y[shape.quad[n][k]] * SCREEN_HIGH;
        }

        pen_quad(user, at_x, at_y, colours);
    }
}

openrac_steel_pen rac4_steel_pen_at(const float origin[2], float size) {
    return (openrac_steel_pen){(void*)origin, pen_quad, pen_shape, size, size};
}

const openrac_steel_pen rac4_steel_pen = {NULL, pen_quad, pen_shape, 1.0f, 1.0f};
