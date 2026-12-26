// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The screens Deadlocked has of its own, after the disc's pages of the same names (look.h).

#pragma once

#include <string_view>

#include "mpui/front/chrome.h"

namespace openrac::mpui::front::deadlocked {

Frame draw_online_page(Front& front, std::string_view title);
Frame draw_create_page(Front& front, std::string_view title);
Frame draw_staging_page(Front& front, std::string_view title);
// The campaign with others, in the place of the disc's local one.
Frame draw_coop_page(Front& front, std::string_view title);
Frame draw_coop_host_page(Front& front, std::string_view title);
Frame draw_coop_staging_page(Front& front, std::string_view title);

}  // namespace openrac::mpui::front::deadlocked
