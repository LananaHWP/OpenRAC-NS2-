/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Deadlocked: the quads its effects draw in the world (libraries.tsv), those that show the frame
 * behind them too (heat, lenses, screens). One routine draws them all with the record the other
 * games have (common/lib/world_quad.h); it still runs, so what it sets for the drawing after it
 * is followed (draw_state.c), and its list is not sent.
 */
#include "../../common/lib/world_quad.h"

#include <string.h>

#include "draw_state.h"
#include "render.h"
#include "textures.h"

/* What the game knows to be set already, so as not to set it twice; its first byte: in use. */
#define KNOWN_SETTINGS 0x00239540u

void func_0044DB58__game(gaddr list, gaddr record, gaddr matrix, int flags);
int func_0044DF08(int list, unsigned int name, long long word);
void func_004E7990(int name, unsigned long long word, int unused);

/* Gives a draw callback's quad its owner, the callback's argument, and an id that is the same from
 * one tick to the next while the callback draws the same quads, so that a frame between ticks moves
 * it from the last tick's corners (rac3-pal/host/render.c, rac3_world_quad). */
static void name_quad(openrac_game_quad* quad) {
    /* Outside the callbacks nothing says whose it is. */
    if (rac4_draw_owner == 0) {
        return;
    }

    const uint32_t words[3] = {rac4_draw_callback, rac4_draw_owner, rac4_draw_ordinal++};
    uint32_t h = 2166136261u;

    /* The callback, its argument and the quad's place in what it draws. */
    for (int i = 0; i < 3; ++i) {
        h = (h ^ words[i]) * 16777619u;
    }

    quad->id = 0x40000000u | (h & 0x3FFFFFFFu);
    quad->owner = quad->parent = rac4_draw_owner;
}

/* 0x0044DB58: the world's quad: its record, and a matrix for its corners or 0. */
void func_0044DB58(gaddr list, gaddr record, gaddr matrix, int flags) {
    openrac_world_quad quad;
    float width, height;

    rac4_in_world_quad++;
    func_0044DB58__game(list, record, matrix, flags);
    rac4_in_world_quad--;
    openrac_world_quad_read(&quad, record, matrix);
    name_quad(&quad.quad);

    /* The routine takes one of its prepared blends for the record's (0x003D7770), with its own
     * weight: what is set after it is what the quad is drawn with. */
    const uint64_t texture = quad.settings.texture, filter = quad.settings.filter;

    quad.settings = openrac_strip_state_now();
    quad.settings.texture = texture;
    quad.settings.filter = filter;

    /* The frame's own buffers are 512 texels a side, of which the screen is a part. */
    if (rac4_texture_frame(texture, &width, &height)) {
        const float across = (float)(1u << ((texture >> 26) & 0xFu)) / width;
        const float down = (float)(1u << ((texture >> 30) & 0xFu)) / height;

        for (int i = 0; i < 4; ++i) {
            quad.quad.st[i][0] *= across;
            quad.quad.st[i][1] *= down;
        }
    }

    openrac_world_quad_draw(&quad, rac4_strip_image(texture, &quad.quad.image));
}

/* The blends of the lines over a monitor, and of the two draws that make them. */
enum {
    BLEND_LINES = 0x41, /* (Cd - Cs) As + Cd: the window weighs Cd by no more than 1 in one draw */
    BLEND_LIFT = 0x49,  /* Cd As + Cd */
    BLEND_TAKE = 0x42   /* Cd - Cs As */
};

int rac4_panel_quad(gaddr positions, gaddr colours, gaddr coordinates) {
    openrac_world_quad quad;
    int found = OPENRAC_STRIP_NO_IMAGE;

    memset(&quad, 0, sizeof quad);
    quad.settings = openrac_strip_state_now();

    const int lines = quad.settings.blend == BLEND_LINES;

    /* Neither a panel nor the lines over one. */
    if (!lines && !rac4_texture_panel(quad.settings.texture)) {
        return 0;
    }

    memcpy(quad.quad.corner, G(positions), sizeof quad.quad.corner);
    memcpy(quad.quad.rgba, G(colours), sizeof quad.quad.rgba);
    memcpy(quad.quad.st, G(coordinates), sizeof quad.quad.st);
    name_quad(&quad.quad);

    /* The lines have a picture of the game's: Cd is lifted first, then the picture taken from it. */
    if (lines) {
        found = rac4_strip_image(quad.settings.texture, &quad.quad.image);

        if (found != OPENRAC_STRIP_IMAGE) {
            return 0;
        }

        quad.settings.blend = BLEND_LIFT;
        openrac_world_quad_draw(&quad, found);
        quad.settings.blend = BLEND_TAKE;
    }

    openrac_world_quad_draw(&quad, found);

    return 1;
}

/* 0x0044DE80: one setting, left out when it is known to be set and need not be repeated. The
 * decompiled C takes the word as 32 bits, which loses a blend's weight. */
void func_0044DE80(int list, int name, unsigned long long word, int always) {
    if (RAC4_WORD(uint8_t, KNOWN_SETTINGS) == 0) {
        func_004E7990(name, word, 0);
    } else if (func_0044DF08(list, (unsigned int)name, (long long)word) != 0 || always != 0) {
        func_004E7990(name, word, 1);
    }
}
