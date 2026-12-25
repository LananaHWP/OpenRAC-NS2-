/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * What Deadlocked did with the console's own hardware and the port does for itself: the kernel's
 * clock and alarms (host/clock.c), the stored order of its 8-bit textures (host/texels.c) and the
 * frame kept under its pause menu (host/kept_picture.c). No disc is read. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "openrac/frame.h"
#include "openrac/guest.h"
#include "openrac/net_frame.h"

long long func_0012E370(void);
int func_0012EAA8(unsigned long long ticks, int handler, int argument);
int func_0012E978(unsigned long long ticks, gaddr handler, gaddr argument);
int func_0012EB98(int alarm);
int func_00461440(gaddr texels, int base, int width, int height);
void func_004E7D90(int to, int frame, int bytes);
void func_L00_006796D0(int from, int frame, int bytes);

static uint8_t memory[0x40000];
uint8_t* openrac_guest_base = memory;

/* Fails the program with the line of the check that did not hold. */
static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "rac4 library check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)

/* The host's clock, as the test sets it. */
static int64_t now_ns = 5000000000;

int64_t openrac_net_ns(void) {
    return now_ns;
}

/* The one function at a game address: the vertical blank's alarm handler, which sets the next alarm
 * while some are left. */
#define HANDLER 0x001618B0u

static int handled, last_alarm, left;

static int handler(int alarm, int clock, int count, int argument) {
    CHECK(clock == 0 && count == 0 && argument == 0x00173BB8);
    ++handled;
    last_alarm = alarm;

    if (left > 0) {
        --left;
        func_0012EAA8(0, (int)HANDLER, argument);
    }

    return 0;
}

openrac_host_fn openrac_guest_function(gaddr address) {
    CHECK(address == HANDLER);
    return (openrac_host_fn)handler;
}

/* The keyboard's repeat and the online waits divide the time by 0x24000 for milliseconds. */
static void test_clock(void) {
    CHECK(func_0012E370() == 0x24000);
    now_ns += 250000000; /* a quarter of a second */
    CHECK(func_0012E370() == 251LL * 0x24000);
    now_ns += 3600LL * 1000000000 * 1000; /* a thousand hours on, nothing has overflowed */
    CHECK(func_0012E370() == (3600LL * 1000000 + 251) * 0x24000);
}

static void test_alarms(void) {
    left = 5;
    CHECK(func_0012EAA8(0, (int)HANDLER, 0x00173BB8) > 0);
    CHECK(handled == 6 && left == 0 && last_alarm > 0);
    CHECK(func_0012E978(147456u * 20u, HANDLER, 0x00173BB8u) > 0 && handled == 7);
    /* A time-out of thirty seconds does not come; without a handler there is no alarm. */
    CHECK(func_0012E978(147456ull * 30000u, HANDLER, 0x00173BB8u) > 0 && handled == 7);
    CHECK(func_0012EAA8(0, 0, 0) < 0 && handled == 7);
    CHECK(func_0012EB98(last_alarm) == 0);
}

/* The texel that stored byte `i` is, as the texture readers work it out (common/frontend/
 * ui_images.cpp, untiled; tools' unswizzle): the order the level's own textures are in. */
static size_t texel_of(size_t i, size_t width) {
    const size_t pair = i / (width * 2);
    const size_t row = pair % 2 == 0 ? pair * 2 : (pair - 1) * 2 + 1;
    const size_t block = i % (width * 2) / 32, quad = i / 4 % 4, odd = i % 2;
    const size_t turn = (i / 16 + pair / 2) % 2;
    const size_t lane = (i % 4 + (odd == 0 ? turn : 4 - turn)) % 4;

    return (quad + (lane + block * 4) * 4) % width + (row + odd * 2) * width;
}

static void test_texels(void) {
    static const int sizes[][2] = {{16, 16}, {64, 32}, {32, 64}, {256, 128}};
    const gaddr at = 0x1000u;

    for (size_t s = 0; s < sizeof sizes / sizeof *sizes; ++s) {
        const size_t width = (size_t)sizes[s][0], bytes = width * (size_t)sizes[s][1];
        uint32_t random = 1;
        uint8_t* rows = malloc(bytes);

        CHECK(rows != NULL);

        for (size_t i = 0; i < bytes; ++i) {
            random = random * 1103515245u + 12345u;
            rows[i] = memory[at + i] = (uint8_t)(random >> 16);
        }

        memory[at + bytes] = 0xA5;
        func_00461440(at, 0, sizes[s][0], sizes[s][1]);

        for (size_t i = 0; i < bytes; ++i) {
            CHECK(memory[at + i] == rows[texel_of(i, width)]);
        }

        CHECK(memory[at + bytes] == 0xA5);
        free(rows);
    }

    /* The half of a 16 texel picture. */
    memcpy(&memory[at], "0123456789abcdef", 16);
    func_00461440(at, 0, 8, 8);
    CHECK(memcmp(&memory[at], "0123456789abcdef", 16) == 0);
}

static uint32_t kept, drawn;

void openrac_frame_snapshot_world(uint32_t id) {
    kept = id;
}

void openrac_frame_picture(uint32_t id, const float* rect, uint32_t rgba, int blend) {
    CHECK(rect == NULL && rgba == 0x80808080u);
    CHECK(blend == (OPENRAC_BLEND_OPAQUE | OPENRAC_PICTURE_WHOLE));
    drawn = id;
}

static void test_pause(void) {
    func_004E7D90(0x1000, 0x80000, 0xD0000);
    CHECK(kept != 0 && drawn == 0);
    func_L00_006796D0(0x1000, 0x80000, 0xD0000);
    CHECK(drawn == kept);
    /* The game's memory for the tiles is not written. */
    CHECK(memory[0x100] == 0);
}

int main(void) {
    test_clock();
    test_alarms();
    test_texels();
    test_pause();
    return 0;
}
