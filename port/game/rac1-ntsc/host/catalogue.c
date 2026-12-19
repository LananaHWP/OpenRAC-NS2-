/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Ratchet & Clank (NTSC-U): functions the NTSC decomp's catalogue (config/us/levels/functions.tsv)
 * lists apart where games/rac1's folds them into one, so the shared host C (port/game/rac1/host)
 * answers only the one games/rac1 names. Each answers as the function it is a copy of. Written in
 * this version's own names.
 */
#include "game_protos.h"
#include "openrac/game_host.h"

/* The levels' own copy of WadDecompress (level 0's 0x24D8D0; the executable's, FUN_0020b618, is answered in
 * port/game/rac1/host/hand.c): the same answer. */
int game_FUN_L00_0024d8d0(int src, int dst) {
    return game_FUN_0020b618(src, dst);
}

/* The hook point rac1.omni.collide.segment (libraries.tsv): the line query is the port's own C here
 * (port/game/rac1/host/collision.c, this version's func_L00_001EFC70), so the game's C that a hook
 * normally calls through to is that one. */
int game_FUN_L00_001efc70__game(gaddr a0, gaddr a1, int a2, gaddr a3, int a4) {
    return func_L00_001EFC70((unsigned int)a0, (unsigned int)a1, a2, (int)a3, a4);
}
