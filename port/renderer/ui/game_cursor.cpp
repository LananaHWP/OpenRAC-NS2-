// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The menu cursor's texture (game_cursor.h), made from the picture in game_cursor_image.h.

#include "renderer/ui/game_cursor.h"

#include <span>

#include "renderer/frame/colour_transfer.h"
#include "renderer/gl/gl.h"
#include "renderer/ui/game_cursor_image.h"

namespace openrac::renderer::ui::game_cursor {
namespace {

using namespace openrac::gl;

GLuint g_texture = 0;

}  // namespace

unsigned texture() {
    // Made once and kept, with mipmaps: it is drawn far smaller than its picture.
    if (g_texture == 0) {
        glGenTextures(1, &g_texture);
        upload_rgba8_smooth(g_texture, kImageSize, kImageSize, std::span(kImage));
    }

    return g_texture;
}

float tip_x() {
    return kTipX / static_cast<float>(kImageSize);
}

float tip_y() {
    return kTipY / static_cast<float>(kImageSize);
}

void release() {
    // Only a texture that was made is freed.
    if (g_texture != 0) {
        glDeleteTextures(1, &g_texture);
        g_texture = 0;
    }
}

}  // namespace openrac::renderer::ui::game_cursor
