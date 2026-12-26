/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/* What Deadlocked's world is drawn with: the draw callback running (wide_view.c), whose quads and
 * strips are its owner's, and whether the world's quad is being drawn (world_quad.c). */
#pragma once

#include "openrac/guest.h"

/* The running draw callback's argument and function, 0 outside them, and how many world quads it
 * has drawn so far. */
extern gaddr rac4_draw_owner;
extern gaddr rac4_draw_callback;
extern unsigned rac4_draw_ordinal;

/* How many times func_0044DB58 is running: its strip is the quad itself, already recorded. */
extern int rac4_in_world_quad;

/* Records four corners (four floats each) as a quad of the world when the texture now set names a panel
 * the game drew, which a strip cannot sample, or when they are the lines over one: the window draws the
 * quads after the strips, in their order. Returns 0 when they are neither. */
int rac4_panel_quad(gaddr positions, gaddr colours, gaddr coordinates);
