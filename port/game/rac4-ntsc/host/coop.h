/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The campaign with two to four players, each at a computer of his own. Every computer runs the same
 * level with all the players from the same pads (coop_step.h), as one console does with its two; what
 * travels is the pads. At the start of a level, and for a player who comes back, the host's copy of the
 * game's memory goes to the others (coop_state.h). Game thread only. */
#ifndef OPENRAC_RAC4_COOP_H
#define OPENRAC_RAC4_COOP_H

#include <stdint.h>

/* A campaign online is being played: its pads are the ones all computers share. */
int rac4_coop_on(void);
/* The players who have a hero, and which of them sits here. */
int rac4_coop_seats(void);
int rac4_coop_own(void);

/* The game reads its eight pads next (pad.c). Here the game waits for the others. */
void rac4_coop_pads_read(void);
/* What controller `pad` holds for this tick; 0 for a place without a player. */
int rac4_coop_pad(int pad, uint16_t* buttons, uint8_t analog[4]);
/* The controller here that shakes for `pad`'s player, -1 for none. */
int rac4_coop_motor(int pad);
/* The camera's speed for the right stick of player `player` (camera_latch.c). */
float rac4_coop_camera_speed(int player);

/* From the startup (entry.c). */
void rac4_coop_install(void);

#endif
