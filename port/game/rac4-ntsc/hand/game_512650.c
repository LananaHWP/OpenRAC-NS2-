/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */
/* The matching C of rac4-decomp, but an item without a sequence of its own (-1: the EMP) has him stand as without one.
 * The disc hands -1 on and reads the word before his class's list of sequences. In "overrides". */
/* The sequence the hero stands in with the item he holds. */
s32 func_00512650(Player *player, s32 use_descriptor)
{
    s32 item;
    if (use_descriptor && player->enabled && !player->blocked) {
        item = player->mode == 2 ? player->item : -1;
        if (item == -1)
            return 0;
        {
            const s32 sequence = func_00548D28(item, 0)->value;

            return sequence >= 0 ? sequence : 0;
        }
    }
    if (func_00512610(player) && D_0021EDD4 != 1)
        return 0x65;
    item = player->item;
    if (item == 5)
        return 0x42;
    if (item == 2)
        return 0x40;
    if (item == 4 || item == 10)
        return 0x44;
    if (item == 6 || item == 7 || item == 3 || item == 8 || item == 9 || item == 13)
        return 0x4E;
    return 0;
}
