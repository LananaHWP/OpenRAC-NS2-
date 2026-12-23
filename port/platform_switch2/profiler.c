// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// A sampling profiler for the game's thread, on when OPENRAC_S2_HOME/profile_on.txt is there (its
// first number, when it has one, the samples a second; 1000 else). The thread that runs the game's
// tick marks itself (openrac_switch2_profile_here, each tick); a thread of the profiler's own then
// pauses it that many times a second (svcSetThreadActivity), reads where it is
// (svcGetThreadContext3) and its callers from its frame records (x29 chain, within the thread's
// stack), and lets it go on. Per address it counts the samples the thread was at it (self) and those
// it was on the stack as a return address (in its caller): a function's own time is its addresses'
// self counts, its time with what it calls also its call sites' stack counts.
//
// Every 10 s OPENRAC_S2_HOME/profile.txt is written again: the samples, the game frames and the
// seconds they took, the anchor (this file's openrac_switch2_profile_here, at run time), then one
// line per address, "address self stack", in hex and decimal. tools/profile_report.py names the
// addresses from the program's symbols (nm of the build's ELF) by the anchor's place in them.

#include <inttypes.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>
#include <time.h>
#include <unistd.h>

#include "trace.h"

extern long openrac_switch2_game_frame(void);

#define PROFILE_SLOTS (1u << 17)  // addresses kept (a power of two)
#define PROFILE_DEPTH 64          // callers read per sample

typedef struct {
    uint64_t address;
    uint32_t self;
    uint32_t stack;
} ProfileSlot;

static ProfileSlot* g_slots;
static uint32_t g_used;
static uint64_t g_samples, g_lost, g_failed;
static Handle g_target;
static uint64_t g_stack_low, g_stack_high;
static unsigned g_rate = 1000;
static int g_state;  // 0 not looked at, 1 on, -1 off

// The slot of `address`, made when there is room; NULL when the table is full.
static ProfileSlot* slot_of(uint64_t address) {
    uint32_t at = (uint32_t)((address >> 2) * 0x9E3779B1u) & (PROFILE_SLOTS - 1);

    for (uint32_t probe = 0; probe < 64; ++probe, at = (at + 1) & (PROFILE_SLOTS - 1)) {
        ProfileSlot* slot = &g_slots[at];

        if (slot->address == address) {
            return slot;
        }

        if (slot->address == 0) {
            // Leave a quarter free, so that a probe stays short.
            if (g_used >= PROFILE_SLOTS / 4 * 3) {
                return NULL;
            }

            slot->address = address;
            ++g_used;
            return slot;
        }
    }

    return NULL;
}

// Whether `fp` can be a frame record of the game thread: in its stack, aligned, and room for both
// words.
static int frame_in_stack(uint64_t fp) {
    return (fp & 7) == 0 && fp >= g_stack_low && fp + 16 <= g_stack_high;
}

// One sample: the thread paused, its place and callers read, then let go.
static void sample(void) {
    uint64_t frames[PROFILE_DEPTH + 2];
    int count = 0;
    ThreadContext context;

    if (R_FAILED(svcSetThreadActivity(g_target, ThreadActivity_Paused))) {
        ++g_failed;
        return;
    }

    const Result read = svcGetThreadContext3(&context, g_target);

    if (R_SUCCEEDED(read)) {
        frames[count++] = context.pc.x;
        uint64_t fp = context.fp;
        // A function that keeps no frame of its own (a leaf) has its caller only in lr; one that
        // does has lr saved in its record too, so lr counts only when the record does not hold it.
        if (!frame_in_stack(fp) || *(const uint64_t*)(uintptr_t)(fp + 8) != context.lr) {
            frames[count++] = context.lr;
        }

        // The frame records, each the caller's record and the return address, outwards.
        for (int depth = 0; depth < PROFILE_DEPTH && frame_in_stack(fp); ++depth) {
            const uint64_t next = *(const uint64_t*)(uintptr_t)fp;
            const uint64_t back = *(const uint64_t*)(uintptr_t)(fp + 8);

            if (back == 0) {
                break;
            }

            frames[count++] = back;

            // Records go outwards (to higher addresses); any other is not a record.
            if (next <= fp) {
                break;
            }

            fp = next;
        }
    }

    svcSetThreadActivity(g_target, ThreadActivity_Runnable);

    if (R_FAILED(read)) {
        ++g_failed;
        return;
    }

    ++g_samples;
    ProfileSlot* here = slot_of(frames[0]);

    if (here != NULL) {
        ++here->self;
    } else {
        ++g_lost;
    }

    // A return address counts once a sample (a recursion's repeats would count it again).
    for (int i = 1; i < count; ++i) {
        int seen = 0;

        for (int j = 1; j < i && !seen; ++j) {
            seen = frames[j] == frames[i];
        }

        ProfileSlot* slot = seen ? NULL : slot_of(frames[i]);

        if (slot != NULL) {
            ++slot->stack;
        }
    }
}

static double seconds_now(void) {
    struct timespec now;

    clock_gettime(CLOCK_MONOTONIC, &now);
    return (double)now.tv_sec + (double)now.tv_nsec / 1e9;
}

// Writes the counts so far to profile.txt (through a temporary, renamed over it).
static void dump(double started, long first_frame) {
    FILE* f = fopen(OPENRAC_S2_HOME "/profile.txt.partial", "w");

    if (f == NULL) {
        return;
    }

    fprintf(
        f,
        "openrac-profile 1\nanchor %" PRIx64 "\nsamples %" PRIu64 "\nfailed %" PRIu64
        "\nlost %" PRIu64 "\nrate %u\nseconds %.3f\nframes %ld\naddresses %u\n",
        (uint64_t)(uintptr_t)&openrac_switch2_profile_here,
        g_samples,
        g_failed,
        g_lost,
        g_rate,
        seconds_now() - started,
        openrac_switch2_game_frame() - first_frame,
        g_used
    );

    for (uint32_t i = 0; i < PROFILE_SLOTS; ++i) {
        const ProfileSlot* slot = &g_slots[i];

        if (slot->address != 0) {
            fprintf(f, "%" PRIx64 " %u %u\n", slot->address, slot->self, slot->stack);
        }
    }

    fclose(f);
    rename(OPENRAC_S2_HOME "/profile.txt.partial", OPENRAC_S2_HOME "/profile.txt");
}

static void* sampler(void* unused) {
    (void)unused;
    const double started = seconds_now();
    const long first_frame = openrac_switch2_game_frame();
    const int64_t period = 1000000000ll / g_rate;
    double next_dump = started + 10.0;

    openrac_switch2_trace("profile: sampling the game thread %u times a second", g_rate);

    for (;;) {
        svcSleepThread(period);
        sample();

        if (seconds_now() >= next_dump) {
            next_dump += 10.0;
            dump(started, first_frame);
            openrac_switch2_trace(
                "profile: %" PRIu64 " samples (%" PRIu64 " failed, %" PRIu64 " lost), %u addresses",
                g_samples,
                g_failed,
                g_lost,
                g_used
            );
        }
    }

    return NULL;
}

void openrac_switch2_profile_here(void) {
    if (g_state != 0) {
        return;
    }

    g_state = -1;
    FILE* on = fopen(OPENRAC_S2_HOME "/profile_on.txt", "r");

    if (on == NULL) {
        return;
    }

    unsigned rate = 0;

    if (fscanf(on, "%u", &rate) == 1 && rate >= 50 && rate <= 5000) {
        g_rate = rate;
    }

    fclose(on);

    // The game thread's stack: the memory region its frame lies in.
    MemoryInfo info;
    u32 page = 0;

    if (R_FAILED(svcQueryMemory(&info, &page, (u64)(uintptr_t)__builtin_frame_address(0)))) {
        openrac_switch2_trace("profile: the game thread's stack was not found, no profile");
        return;
    }

    g_stack_low = info.addr;
    g_stack_high = info.addr + info.size;
    g_target = threadGetCurHandle();
    g_slots = calloc(PROFILE_SLOTS, sizeof *g_slots);

    if (g_slots == NULL) {
        openrac_switch2_trace("profile: no memory for the table, no profile");
        return;
    }

    pthread_t thread;
    pthread_attr_t attr;

    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 64 * 1024);

    if (pthread_create(&thread, &attr, sampler, NULL) != 0) {
        openrac_switch2_trace("profile: the sampler thread was not made, no profile");
        return;
    }

    pthread_detach(thread);
    g_state = 1;
    openrac_switch2_trace(
        "profile: on; game thread stack %" PRIx64 "-%" PRIx64, g_stack_low, g_stack_high
    );
}
