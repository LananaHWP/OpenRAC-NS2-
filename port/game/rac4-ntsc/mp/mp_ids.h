/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The players a message names. The game packs a player into 4 bits of its ids: the top of a guber's
 * or a shot's id, a nibble of a shot, a push or an event. That ends at 16. So a message on the wire
 * ends with those players once more, a byte each, and the bytes count. Only the two ends of the wire
 * know the game's form, so a larger room needs no other wire. */
#ifndef OPENRAC_RAC4_MP_IDS_H
#define OPENRAC_RAC4_MP_IDS_H

#include <stddef.h>
#include <stdint.h>

/* The most players a message names, and the byte for none. */
#define MP_IDS_MAX 3
#define MP_NOBODY 0xFF

/* The players a message on `channel` names: the bytes it has on the wire after the game's own. */
size_t mp_ids_count(int channel);

/* Writes the players of a message of the game's to `ids`. The body has its full size. */
void mp_ids_write(int channel, const uint8_t* body, uint8_t* ids);

/* Checks the players that came with a message, and that the game's form names the same. */
int mp_ids_valid(int channel, const uint8_t* body, const uint8_t* ids);

#endif
