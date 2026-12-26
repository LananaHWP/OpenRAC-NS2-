/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The retail movie entry accepts a disc sector, byte count, an EE buffer
 * allocator, audio channel, and console display mode. The native player
 * owns its buffers and window; the surrounding game code retains its movie
 * state transitions. Its result is 1 when skipped and 0 at normal completion.
 */
#include <stdint.h>

#include "openrac/game_host.h"
#include "rac4_game.h"

#define MOVIE_FLAGS 0x0021DAD8u

/* Plays the movie of `bytes` bytes at disc sector `sector` with the native player, the sound on
 * `channel`. The retail allocator and display mode are not used. */
int func_004EEEB0(int sector, int bytes, int allocator, int channel, int display_mode) {
    (void)allocator;
    (void)display_mode;
    /* 0x004EF078 checks both the one-movie lock and the mode on a fresh Start press. */
    const uint32_t flags = RAC4_HERE(uint32_t, MOVIE_FLAGS);
    const int start_skips = !(flags & 0x80u) && (flags & ~0xC0u) != 2;
    const int skipped =
        openrac_game_play_movie((uint32_t)sector, (uint32_t)bytes, channel, start_skips);

    /* The queue still needs bit 6 to decide whether a skip cancels the next movie. */
    RAC4_HERE(uint32_t, MOVIE_FLAGS) &= ~0x80u;
    return skipped;
}
