/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/* Deadlocked: the views of a split screen (views.c). */
#pragma once

/* How much wider than the game's own the view being drawn is: the whole picture's share, or in a
 * split screen the view's, whose shape is its own. */
float rac4_view_wider(void);

/* The same outside the views, in the updates, for the test against every player's camera: how much wider
 * than the view context, which is the whole screen's again, the players' views were last drawn. */
float rac4_views_wider(void);

/* Whether a split screen's views are being drawn: the lists sent meanwhile are one picture. */
int rac4_views_drawing(void);

/* The interface is laid out in the view's part of the game's own screen (1), and what stands over the
 * world in all the view covers (0). Does nothing outside a split screen. */
void rac4_view_interface(int on);

/* The line between two views, of which the game draws only one lying: stands it up between two side by
 * side. Any other box is left as it is. */
void rac4_view_line(int* y0, int* y1, int* x0, int* x1);
