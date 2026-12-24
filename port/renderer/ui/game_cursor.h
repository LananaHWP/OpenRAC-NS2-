// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The cursor drawn over the game's own menus where the system draws none (the Switch 2: a Joy-Con
// in mouse mode, a USB mouse). Its picture is game_cursor_image.h; the overlay draws it with ImGui
// at the pointer, its tip on the pointer's place.
#pragma once

namespace openrac::renderer::ui::game_cursor {

// The picture's texture, made on the first ask (the context is current).
unsigned texture();

// How far the tip is from the picture's top left, as shares of its size.
float tip_x();
float tip_y();

// Frees the texture (the context is current); the next texture() makes it again.
void release();

}  // namespace openrac::renderer::ui::game_cursor
