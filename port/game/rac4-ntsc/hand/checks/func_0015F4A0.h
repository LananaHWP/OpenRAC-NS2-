// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
/* No session yet, up to ten players, a server or none; the calls to the server go well most times. */
static uint32_t created_;

static void seed_(uint32_t*) {
    const uint32_t game = 0x172160;
    created_ = kArena + 0x10000;
    W32(0x21DFE8, rnd(12) ? 0 : 1);
    W32(0x21DBC0, rnd(4));
    W32(0x21DE10, rnd(2) ? rnd(0x60) : rnd(2) ? 0x1A0A : 0x25EC);
    W32(game + 0x14, rnd(6));
    W32(game + 0x18, rnd(6));
    W32(game + 0x258, rnd(3) ? 0 : 1);
    W32(created_ + 0x1C, rnd(8) ? kArena + 0x20000 : 0);

    for (uint32_t i = 0; i < 88; i += 4) {
        W32(0x1737E8 + i, static_cast<uint32_t>(next64()));
    }

    for (uint32_t i = 0; i < 16; i += 4) {
        W32(game + 0x164 + i, rnd(3) - 1);
    }
}

#define SEED(a) seed_(a)
#define RETURNS(at, n, r) (static_cast<uint32_t>((at) == 0x1EC93E8 || (at) == 0x1EC94C0 ? rnd(8) == 0 : rnd(100)))
#define WRITES(at, n, args, ram)                                                                   \
    do {                                                                                           \
        const uint32_t handle_ = 77, none_ = 0;                                                    \
        if ((at) == 0x11A518) memset((ram) + (args)[0], (args)[1], (args)[2]);                     \
        if ((at) == 0x1EC93E8) memcpy((ram) + (args)[0], &handle_, 4);                             \
        if ((at) == 0x1EC94C0) memcpy((ram) + (args)[0], trial_seed >> 16 & 7 ? &created_ : &none_, 4); \
    } while (0)
