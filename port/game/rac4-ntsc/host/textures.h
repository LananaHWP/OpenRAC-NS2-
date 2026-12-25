/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/* Deadlocked's images by the handles its drawing routines are given (textures.c). */
#pragma once

#include <stdint.h>

#include "openrac/guest.h"
#include "openrac/ui_item.h"

/* The image the handle `texture` names, where the game keeps it. 0 when it names none that is known:
 * the frame's own buffers, or an image whose getter is not followed. */
int rac4_texture_image(uint64_t texture, openrac_game_ui_image* out);

/* The game keeps the picture or the palette at `data` in the place `block` that a handle names it
 * by, until another takes the place. */
void rac4_texture_place(int block, gaddr data);
/* As rac4_texture_place, for a picture whose texels are in the game's own order. */
void rac4_texture_place_tiled(int block, gaddr data);
/* As rac4_texture_place, for a picture of `rows` rows, fewer than its handle's power of two. */
void rac4_texture_place_rows(int block, gaddr data, int rows);
