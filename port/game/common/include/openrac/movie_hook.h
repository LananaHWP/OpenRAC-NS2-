/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * openrac_movie_blank_hook is called on every blank of a movie the game plays (game/common/program/movie.cpp), while the game's
 * own ticks stand still: an online game keeps its connections alive with it (a cutscene of the host
 * would otherwise look to the others as if he had left). NULL for nothing. */
#ifndef OPENRAC_MOVIE_HOOK_H
#define OPENRAC_MOVIE_HOOK_H

#ifdef __cplusplus
extern "C" {
#endif

extern void (*openrac_movie_blank_hook)(void);

/* Called as the game asks for a movie, before it plays (or is left out): an online game waits there
 * for players still loading, so that a level's first cutscene starts for all at once. NULL for
 * nothing. */
extern void (*openrac_movie_start_hook)(void);

#ifdef __cplusplus
}
#endif

#endif
