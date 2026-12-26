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

/* With two views side by side the HUD is laid out in the upper part of each, of a quarter's shape: how much
 * of the view lies below that, in the pixels of the game's screen. 0 for any other view. */
float rac4_view_below_hud(void);

/* Whether the players' views last drawn were two side by side. */
int rac4_views_beside(void);

/* The line between two views, of which the game draws only one lying: stands it up between two side by
 * side. Any other box is left as it is. */
void rac4_view_line(int* y0, int* y1, int* x0, int* x1);

/* What the view being drawn covers of the picture, in the same pixels (left, top, right, bottom): past the
 * game's screen in a wider window. Returns 0 outside a split screen's views, with `rect` as it was. */
int rac4_view_covers(float rect[4]);

/* What follows covers the window past the picture's sides (openrac_frame_wide). `rac4_wide_holds` says it
 * for a whole part of the frame, `rac4_wide` for one thing drawn, after which the part's holds again. */
void rac4_wide_holds(int on);
void rac4_wide(int on);

/* The view being drawn in a split screen, in the pixels of the game's whole screen. What stands over the
 * world is laid out on a canvas of the view's size (rac4_view_interface(0)), whose top left the shared
 * 2D takes to the view's. */
typedef struct {
    int player;
    float left, top, width, height; /* the canvas */
    float middle_x, middle_y;       /* the view's middle in the picture */
    int beside;                     /* two views stand side by side */
    int views;
} rac4_view_canvas;

/* Returns 0 outside a split screen's views, with `canvas` as it was. */
int rac4_split_canvas(rac4_view_canvas* canvas);
