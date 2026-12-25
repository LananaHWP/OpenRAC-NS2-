/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The frame under Deadlocked's pause menu, as Up Your Arsenal's (rac3-pal/host/picture.c, whose two
 * functions these are, instruction for instruction). As the menu opens the game reads its frame
 * buffer back to main memory in tiles of 64 by 64, and every frame after writes them over the
 * buffer and draws the menu on top. It reads nothing of the tiles but to write them back, so the
 * window keeps its own frame instead, as sharp and as wide as it was. */
#include <stddef.h>
#include <stdint.h>

#include "openrac/frame.h"
#include "openrac/guest.h"

#define PAUSE_PICTURE 0x52340012u

void func_004E7D90(int to, int frame, int bytes);
void func_L00_006796D0(int from, int frame, int bytes);

/* 0x004E7D90: keeps the last frame drawn with the world in. `to`: main memory, `frame`: the buffer
 * in the console's video memory, `bytes`: its size. */
void func_004E7D90(int to, int frame, int bytes) {
    (void)to, (void)frame, (void)bytes;
    openrac_frame_snapshot_world(PAUSE_PICTURE);
}

/* 0x006796D0 of level 0, each frame the menu is open: draws the kept frame over the whole window. */
void func_L00_006796D0(int from, int frame, int bytes) {
    (void)from, (void)frame, (void)bytes;
    openrac_frame_picture(
        PAUSE_PICTURE, NULL, 0x80808080u, OPENRAC_BLEND_OPAQUE | OPENRAC_PICTURE_WHOLE
    );
}
