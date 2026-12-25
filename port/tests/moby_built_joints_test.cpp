// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Tests scene::set_moby_built_joints (polaris/features/scene/moby_pose.h): a pose read from the joint
// matrices Deadlocked makes, on the class's inverse bind matrices, and its shadow's slab
// (moby_shadow.h, kRac4ShadowSlab).
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#include "polaris/features/scene/moby_pose.h"
#include "polaris/features/scene/moby_shadow.h"
#include "tests/check.h"

namespace {
using namespace openrac;

constexpr std::uint32_t kMoby = 0x1000, kClass = 0x2000, kBind = 0x3000, kJoints = 0x4000;
constexpr std::uint32_t kDirections = 0x5000;

using Ram = std::vector<std::uint8_t>;

// Writes `value` into `ram` at `address`.
template <typename T>
void put(Ram& ram, std::uint32_t address, T value) {
    std::memcpy(ram.data() + address, &value, sizeof(value));
}

// A moby of one joint: turned a quarter about z and moved to (10, 20, 30); it rests at (1, 2, 3).
Ram posed_moby() {
    Ram ram(0x8000);

    put(ram, kMoby + 0x24, kClass);
    ram[kMoby + 0x57] = 1;
    put(ram, kMoby + 0x58, kJoints);
    put(ram, kClass + 0x14, kBind);
    // Three rows: the x, y and z of the axes' images, then of the move back to the joint.
    put(ram, kBind, std::array{1.0f, 0.0f, 0.0f, -1.0f});
    put(ram, kBind + 0x10, std::array{0.0f, 1.0f, 0.0f, -2.0f});
    put(ram, kBind + 0x20, std::array{0.0f, 0.0f, 1.0f, -3.0f});
    put(ram, kJoints, std::array{0.0f, 1.0f, 0.0f, 0.0f});
    put(ram, kJoints + 0x10, std::array{-1.0f, 0.0f, 0.0f, 0.0f});
    put(ram, kJoints + 0x20, std::array{0.0f, 0.0f, 1.0f, 0.0f});
    put(ram, kJoints + 0x30, std::array{10.0f, 20.0f, 30.0f, 1.0f});

    return ram;
}

// The palette takes a vertex to the joint's space and out by its matrix; the bones are the game's.
void reads_the_games_joints() {
    Ram ram = posed_moby();
    const auto palette = scene::moby_palette(ram, kMoby);
    const auto bones = scene::moby_pose_matrices(ram, kMoby);

    CHECK(palette.size() == 1 && bones.size() == 1);

    // Nothing to compare without them.
    if (palette.empty() || bones.empty()) {
        return;
    }

    CHECK(palette[0][0][1] == 1.0f && palette[0][1][0] == -1.0f);
    // (0, 0, 0) is (-1, -2, -3) from the joint: turned (2, -1, -3), and moved.
    CHECK(palette[0][3][0] == 12.0f && palette[0][3][1] == 19.0f && palette[0][3][2] == 27.0f);
    CHECK(bones[0][3][0] == 10.0f && bones[0][3][1] == 20.0f && bones[0][3][2] == 30.0f);

    // No joints, or one that is not a number: drawn as stored.
    put(ram, kJoints + 0x30, std::numeric_limits<float>::quiet_NaN());
    CHECK(scene::moby_palette(ram, kMoby).empty());
    put(ram, kMoby + 0x58, 0u);
    CHECK(scene::moby_palette(ram, kMoby).empty());
}

// The slab is level, unless the moby asks for its own axis.
void casts_across_the_right_axis() {
    Ram ram(0x8000);

    put(ram, kMoby, std::array{0.0f, 0.0f, 5120.0f, 1024.0f});
    put(ram, kMoby + 0x10, std::array{0.0f, 0.0f, 5.0f});
    put(ram, kMoby + 0x34, std::uint16_t{0x400});
    ram[kMoby + 0x76] = 0x18;
    ram[kMoby + 0x77] = 1;
    put(ram, kMoby + 0x78, -5.0f);
    put(ram, kMoby + 0x7C, 1.0f);
    // The moby lies on its side: Going Commando's slab would stand upright and cast nothing.
    put(ram, kMoby + 0xE0, std::array{1.0f, 0.0f, 0.0f});
    put(ram, kDirections + 0x10, std::array{0.0f, 0.0f, -1.0f});
    const auto cast = [&] {
        return scene::moby_shadow_state_on_axis(
            ram, kMoby, kDirections, renderer::identity(), scene::kRac4ShadowSlab
        );
    };

    CHECK(cast().enabled);
    CHECK(cast().heights == (std::array<float, 2>{-1.0f, 1.0f}));

    // Straight down its own axis, which is level here: nothing below it.
    put(ram, kMoby + 0x36, std::uint16_t{0x40});
    ram[kMoby + 0x77] = 0xFF;
    CHECK(!cast().enabled);
    put(ram, kMoby + 0xE0, std::array{0.0f, 0.0f, 1.0f});
    CHECK(cast().enabled);
    put(ram, kMoby + 0x7C, 0.0f);
    CHECK(!cast().enabled);
}
}  // namespace

// Runs the checks; the exit status is how many failed.
int main() {
    scene::set_moby_built_joints(true);
    reads_the_games_joints();
    casts_across_the_right_axis();

    return openrac::test::result();
}
