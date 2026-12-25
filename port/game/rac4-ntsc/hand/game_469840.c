/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* The transfer from the scratchpad that ends a blended pose (hand-written assembly), in C. Retail
 * starts the fromSPR DMA channel and polls it; as in Up Your Arsenal's (rac3-pal/hand/levels_436940.c)
 * the whole copy is made at the start, and there is nothing left to wait for. */
#include "common.h"

/* Copies `quads` quadwords from the scratchpad at `from` to main memory at `to`. */
void func_00469840(u32 to, u32 quads, u32 from) {
    u32 k;

    for (k = 0; k < (quads & 0xFFFF); k++) {
        u64 *out = (u64 *)((to & 0x01FFFFF0) + 16 * k);
        u64 *in = (u64 *)(0x70000000 + ((from + 16 * k) & 0x3FF0));

        out[0] = in[0];
        out[1] = in[1];
    }
}

/* Waits for the channel: the copy is already made. */
void func_00469880(void) {
}
