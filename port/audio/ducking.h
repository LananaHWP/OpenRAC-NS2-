// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The sound library's duckers: while a volume group sounds (speech), other groups (music, effects) are
// turned down over a moment, and come back after it. Deadlocked sets two (command 0x60 of its library):
// its speech groups 6 and 7 over groups 0, 1, 3, 4 and 5. Rates and steps follow the disc's own module
// (its functions 0x1C93C, the step, and 0x1CBAC, the setting).

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace openrac::audio {

// The library's four duckers and how far each volume group is turned down now. No lock: the caller
// serialises the calls.
class Duckers {
public:
    // Steps a second: the library runs them at every fourth of its 240 ticks.
    static constexpr int kStepsPerSecond = 60;
    // The groups a ducker can turn down (the library's sixteenth is not one of them).
    static constexpr std::size_t kGroups = 15;
    // A level or a time of one, in the library's 16.16 numbers.
    static constexpr std::int32_t kOne = 0x10000;

    // Starts with no ducker set and every group at full.
    Duckers() { m_level.fill(1.0f); }

    // Sets ducker `index` (0 to 3): while group `source` sounds, the groups of the mask `targets` go down
    // to `level`, over `down` and back over `up` (16.16; the library makes 30 steps of a time of one).
    // A `source` below 0 takes the ducker away. Another index changes nothing.
    void set(
        std::uint32_t index,
        std::int32_t source,
        std::uint32_t targets,
        std::int32_t level,
        std::int32_t down,
        std::int32_t up
    );

    // One step, with the groups that sound now (bit g = group g).
    void step(std::uint32_t sounding);

    // How far group `group` is turned down, 1 for not at all; it is squared into the volume, as a master
    // volume is.
    [[nodiscard]] float level(std::size_t group) const {
        return group < kGroups ? m_level[group] : 1.0f;
    }

private:
    // One ducker: what set() was given, and where it is between full and its level.
    struct Ducker {
        std::int32_t source = -1;
        std::uint32_t targets = 0;
        std::int32_t level = kOne;
        std::int32_t down_step = 1;
        std::int32_t up_step = 1;
        std::int32_t now = kOne;
    };

    std::array<Ducker, 4> m_duckers{};
    std::array<float, kGroups> m_level{};
};

}  // namespace openrac::audio
