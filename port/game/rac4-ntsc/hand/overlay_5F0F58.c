/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* Counts how long nothing was asked of each hero, and ends what was asked. The matching C ends at an address,
 * which the port's rows past ten do not reach (mp/wide.json). */
void func_L00_005F0F58(void) {
    s32 i;

    for (i = 0; i < 10; i++) {
        Ent *p = &D_004C8A98[i];
        s32 t = p->f8;

        if (p->f0 == 0) {
            p->fC = p->fC < 10 ? p->fC + 1 : 10;
        } else {
            p->fC = 0;
        }

        if (t != 0) {
            p->f8 = --t;

            if (t == 0) {
                p->f0 = 0;
            }
        }
    }
}
