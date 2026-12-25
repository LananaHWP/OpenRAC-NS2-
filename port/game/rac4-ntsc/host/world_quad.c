/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Deadlocked: the quads its effects draw in the world (libraries.tsv), those that show the frame
 * behind them too (heat, lenses, screens). One routine draws them all with the record the other
 * games have (common/lib/world_quad.h); it still runs, so what it sets for the drawing after it
 * is followed (draw_state.c), and its list is not sent.
 */
#include "../../common/lib/world_quad.h"

#include "draw_state.h"
#include "textures.h"

/* What the game knows to be set already, so as not to set it twice; its first byte: in use. */
#define KNOWN_SETTINGS 0x00239540u

void func_0044DB58__game(gaddr list, gaddr record, gaddr matrix, int flags);
int func_0044DF08(int list, unsigned int name, long long word);
void func_004E7990(int name, unsigned long long word, int unused);

/* 0x0044DB58: the world's quad: its record, and a matrix for its corners or 0. */
void func_0044DB58(gaddr list, gaddr record, gaddr matrix, int flags) {
    openrac_world_quad quad;
    float width, height;

    func_0044DB58__game(list, record, matrix, flags);
    openrac_world_quad_read(&quad, record, matrix);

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

/* 0x0044DE80: one setting, left out when it is known to be set and need not be repeated. The
 * decompiled C takes the word as 32 bits, which loses a blend's weight. */
void func_0044DE80(int list, int name, unsigned long long word, int always) {
    if (RAC4_WORD(uint8_t, KNOWN_SETTINGS) == 0) {
        func_004E7990(name, word, 0);
    } else if (func_0044DF08(list, (unsigned int)name, (long long)word) != 0 || always != 0) {
        func_004E7990(name, word, 1);
    }
}
