/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * Deadlocked (PAL) at NTSC-U's 60 Hz. The port runs NTSC-U's code wherever PAL's is the same with
 * the numbers of 50 frames a second (tools/hostgen/release_rac4.py), so the speeds, rates and tick
 * counts the programs hold as data have to be NTSC-U's too. Each is set as the program comes into
 * game memory, before the game reads it (Up Your Arsenal's is rac3-pal/host/pal60_data.c). The
 * scenes are scene60.c's.
 */
#include <stddef.h>

#include "openrac/guest.h"
#include "pal60_words.h"
#include "rac4_version.h"

/* Sets NTSC-U's numbers in the data of `program`, an overlay or OPENRAC_OVERLAY_EXE for the boot
 * program, which was just copied in. A word is set only where game memory holds PAL's. */
void rac4_program_loaded(int program) {
    for (size_t i = 0; i < sizeof kProgramWords / sizeof kProgramWords[0]; ++i) {
        const Pal60Word* row = &kProgramWords[i];

        /* Every program's words are in the one table. */
        if (row->program == program && GREF(uint32_t, row->at) == row->pal) {
            GREF(uint32_t, row->at) = row->ntsc;
        }
    }
}
