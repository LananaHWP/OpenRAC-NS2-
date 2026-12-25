/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * The records Up Your Arsenal's and Deadlocked's programs are made of (program_records.c): the boot
 * program the disc's loader carries, and the levels' and the front end's own.
 */
#ifndef OPENRAC_GAME_PROGRAM_RECORDS_H
#define OPENRAC_GAME_PROGRAM_RECORDS_H

#include <stdint.h>

#include "openrac/guest.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Copies the records of the disc's file `path` (programs/NAME.records) to their addresses. Returns the
 * last record's entry, 0 when there is no program there; `game` begins the message that says so. */
uint32_t openrac_program_load(const char* path, const char* game);

/* Returns the entry of the program whose records start at `records` in game memory. */
gaddr openrac_program_entry(gaddr records);

/* Hands the runtime the program whose records start at `records` as overlay `overlay`'s
 * (openrac_guest_add_level_program, which copies it). */
void openrac_program_keep(int overlay, gaddr records);

#ifdef __cplusplus
}
#endif

#endif
