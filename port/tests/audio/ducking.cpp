// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The sound library's duckers (audio/ducking.h) with the two settings Deadlocked makes.

#include "audio/ducking.h"

#include <cmath>
#include <cstdint>

#include "tests/check.h"

namespace {

using openrac::audio::Duckers;

// Deadlocked's settings (0x004E0858): its speech groups, and the groups they turn down.
constexpr std::int32_t kSpeech = 6;
constexpr std::int32_t kOtherSpeech = 7;
constexpr std::uint32_t kTurnedDown = 0x3B;
constexpr std::int32_t kHalf = 0x8000;

// Whether `a` is within a thousandth of `b`.
bool near(float a, float b) {
    return std::abs(a - b) < 0.001f;
}

// Checks the way down, the hold, the way back, and which groups move.
void down_and_back() {
    Duckers d;

    d.set(0, kSpeech, kTurnedDown, 0x6666, kHalf, kHalf);
    d.set(1, kOtherSpeech, kTurnedDown, 0x8CCC, kHalf, kHalf);
    d.step(1u << 1);
    CHECK(d.level(1) == 1.0f);

    // Half a second of the library's time is 15 steps.
    for (int i = 0; i < 7; ++i) {
        d.step(1u << kSpeech);
    }

    CHECK(d.level(1) < 0.75f && d.level(1) > 0.7f);

    for (int i = 0; i < 9; ++i) {
        d.step(1u << kSpeech);
    }

    CHECK(near(d.level(0), 0.4f) && near(d.level(1), 0.4f) && near(d.level(5), 0.4f));
    // The speech groups, movies' group 2 and a group past the last stay.
    CHECK(d.level(2) == 1.0f && d.level(6) == 1.0f && d.level(7) == 1.0f && d.level(15) == 1.0f);

    // Both speak: the lower one counts. The first one ends: up to the other's level.
    for (int i = 0; i < 20; ++i) {
        d.step(1u << kSpeech | 1u << kOtherSpeech);
    }

    CHECK(near(d.level(1), 0.4f));

    for (int i = 0; i < 20; ++i) {
        d.step(1u << kOtherSpeech);
    }

    CHECK(near(d.level(1), 0.55f));

    for (int i = 0; i < 16; ++i) {
        d.step(0);
    }

    CHECK(d.level(1) == 1.0f);
}

// Checks that a ducker can be taken away, and that settings the library ignores change nothing.
void taken_away() {
    Duckers d;

    d.set(4, kSpeech, kTurnedDown, 0, 0, 0);
    d.step(1u << kSpeech);
    CHECK(d.level(1) == 1.0f);
    // No time at all: down in one step.
    d.set(0, kSpeech, kTurnedDown, 0x4000, 0, 0);
    d.step(1u << kSpeech);
    CHECK(d.level(1) == 0.25f);
    d.set(0, -1, 0, 0, 0, 0);
    d.step(1u << kSpeech);
    CHECK(d.level(1) == 1.0f);
}

}  // namespace

// Runs each check; the exit code is 1 when any of them failed.
int main() {
    down_and_back();
    taken_away();

    return openrac::test::result();
}
