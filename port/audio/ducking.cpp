// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The sound library's duckers (ducking.h).

#include "audio/ducking.h"

#include <algorithm>

namespace openrac::audio {
namespace {

// The change of one step that covers `way` in `time` (16.16): 30 steps for a time of one, at least one
// step, and never no change at all.
std::int32_t step_of(std::int32_t way, std::int32_t time) {
    const std::int64_t steps =
        std::max<std::int64_t>(static_cast<std::int64_t>(time) * 30 >> 16, 1);
    const auto change = static_cast<std::int32_t>(way / steps);

    return change == 0 ? 1 : change;
}

}  // namespace

// NOLINTNEXTLINE(readability-function-size): the library's own six settings
void Duckers::set(
    std::uint32_t index,
    std::int32_t source,
    std::uint32_t targets,
    std::int32_t level,
    std::int32_t down,
    std::int32_t up
) {
    // The library has four and ignores any other.
    if (index >= m_duckers.size()) {
        return;
    }

    Ducker& d = m_duckers[index];

    // Taken away: its groups are free at the next step.
    if (source < 0) {
        d.source = -1;
        return;
    }

    d = {source, targets, level, step_of(kOne - level, down), step_of(kOne - level, up), kOne};
}

void Duckers::step(std::uint32_t sounding) {
    std::array<std::int32_t, kGroups> lowest{};

    lowest.fill(kOne);

    // Each ducker moves, then holds its groups down to where it is; the lowest of them counts.
    for (Ducker& d : m_duckers) {
        // Not set.
        if (d.source < 0) {
            continue;
        }

        // Down while its group sounds, back up when it does not.
        if ((sounding >> (d.source & 31) & 1) != 0) {
            d.now = std::max(d.now - d.down_step, d.level);
        } else {
            d.now = std::min(d.now + d.up_step, kOne);
        }

        // Only the groups it names.
        for (std::size_t g = 0; g < kGroups; ++g) {
            if ((d.targets >> g & 1) != 0) {
                lowest[g] = std::min(lowest[g], d.now);
            }
        }
    }

    // In parts of one from here on.
    for (std::size_t g = 0; g < kGroups; ++g) {
        m_level[g] = static_cast<float>(lowest[g]) / static_cast<float>(kOne);
    }
}

}  // namespace openrac::audio
