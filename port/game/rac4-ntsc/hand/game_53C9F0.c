/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* The two teleporter lookups ask for 0x100 + slot. Only slot % 10 goes into
 * the event's kind, but overlay_3DF440 writes the whole slot at +0xC. */
Type1 *func_0053C9F0(s32 *owner, s32 category, s32 flagged) {
    Type1 *p;
    s32 identifier = *owner;
    s32 slot = -1;

    if (category >= 0x100 && category < 0x100 + 24) {
        slot = category - 0x100;
        category = slot % 10;
    }
    for (p = D_00220D8C; p != 0; p = p->f58) {
        if (p->f8 == identifier && (p->f0 & 15) == (u32)category && (!flagged || p->f55)) {
            if (slot < 0 || (((p->f0 >> 4) & 63) >= 4 && *(s32 *)((u8 *)p + 0xC) == slot)) {
                return p;
            }
        }
    }
    return 0;
}
