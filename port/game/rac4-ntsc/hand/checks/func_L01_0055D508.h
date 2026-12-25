// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
/* Two runs of doublewords, the same or with one byte of difference. */
static void seed_(uint32_t* a) {
    a[2] = rnd(8) ? rnd(120) : 0u - rnd(9);
    for (uint32_t i = 0; i < 128; i += 4) {
        W32((a[1] & ~7u) + i, R32((a[0] & ~7u) + i));
    }
    if (rnd(2)) {
        W8((a[1] & ~7u) + rnd(128), rnd(256));
    }
}

#define SEED(a) seed_(a)
