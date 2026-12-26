// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors

#include "polaris/assets/textures/button_glyphs.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "common/log.h"

namespace openrac::renderer::button_glyphs {
namespace {

constexpr int kSheetWidth = 256;
constexpr int kSheetHeight = 128;
constexpr int kCellWidth = 24;
constexpr int kCellHeight = 16;
// The art sits in a 16-wide window at x 2 of its cell, where the game's own pictures are; the rest of the cell is the font's background.
constexpr int kArtX = 2;
constexpr int kCellRow = 96;
constexpr std::uint32_t kOpaque = 128;  // the chip's alpha: 128 is fully opaque

enum class Shape { Disc, Bumper, Trigger, Stick };

struct Cell {
    int u;
    Shape shape;
    const char* letters;         // in the Letters style
    const char* switch_letters;  // in the Switch style
};

// The game's order on the sheet: Cross, Square, Triangle, Circle, L1, L2, R1, R2, right stick, left stick.
constexpr std::array<Cell, 10> kCells = {{
    {0, Shape::Disc, "A", "B"},         // Cross: the button at the foot
    {24, Shape::Disc, "X", "Y"},        // Square: left
    {48, Shape::Disc, "Y", "X"},        // Triangle: top
    {72, Shape::Disc, "B", "A"},        // Circle: right
    {96, Shape::Bumper, "LB", "L"},     // L1
    {120, Shape::Trigger, "LT", "ZL"},  // L2
    {144, Shape::Bumper, "RB", "R"},    // R1
    {168, Shape::Trigger, "RT", "ZR"},  // R2
    {208, Shape::Stick, "R3", "R3"},    // right stick
    {232, Shape::Stick, "L3", "L3"},    // left stick
}};

// The style the pictures are drawn in now, and whether it follows the controller in use.
std::atomic<Style> g_style{Style::PlayStation};
std::atomic<bool> g_auto{false};
std::atomic<bool> g_menu{false};
// The keyboard and mouse's keys are in the sheets (set_keys_shown).
std::atomic<bool> g_keys{false};

// The Switch style's pictures: 24 x 16 RGBA, one per cell of the sheet (tools/make_switch_glyphs.py, whose source pack is credited in
// THIRD_PARTY_NOTICES.md).
constexpr std::uint8_t kSwitchArt[10][kCellWidth * kCellHeight * 4] =
#include "polaris/assets/textures/switch_glyph_art.inc"
    ;

using Picture = std::array<std::uint32_t, kCellWidth * kCellHeight>;

Picture switch_picture(std::size_t cell) {
    Picture out{};
    for (int i = 0; i < kCellWidth * kCellHeight; ++i) {
        const std::uint8_t* texel = &kSwitchArt[cell][i * 4];
        if (texel[3] != 0) {
            // the chip's alpha runs 0 to 128
            out[static_cast<std::size_t>(i)] =
                rgba(texel[0], texel[1], texel[2], (static_cast<std::uint32_t>(texel[3]) * kOpaque + 127u) / 255u);
        }
    }
    return out;
}

// 5 x 7 letters, one byte a row (bit 4 is the left column).
std::array<std::uint8_t, 7> letter(char c) {
    switch (c) {
        case 'A': return {0x0e, 0x11, 0x11, 0x1f, 0x11, 0x11, 0x11};
        case 'B': return {0x1e, 0x11, 0x11, 0x1e, 0x11, 0x11, 0x1e};
        case 'X': return {0x11, 0x11, 0x0a, 0x04, 0x0a, 0x11, 0x11};
        case 'Y': return {0x11, 0x11, 0x0a, 0x04, 0x04, 0x04, 0x04};
        case 'L': return {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1f};
        case 'R': return {0x1e, 0x11, 0x11, 0x1e, 0x14, 0x12, 0x11};
        case 'T': return {0x1f, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04};
        case 'Z': return {0x1f, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1f};
        case '3': return {0x0e, 0x11, 0x01, 0x06, 0x01, 0x11, 0x0e};
        default: return {};
    }
}

// The distance (negative inside) from a point to a rounded box.
float rounded_box(float px, float py, float cx, float cy, float hx, float hy, float r) {
    const float qx = std::fabs(px - cx) - (hx - r);
    const float qy = std::fabs(py - cy) - (hy - r);
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(qx, qy), 0.0f) - r;
}

struct Colours {
    std::uint32_t fill, rim, ink;
};

std::uint32_t grey(std::uint32_t v) {
    return rgba(v, v, v, kOpaque);
}

// A 24 x 16 picture: 0 where nothing is drawn (the font's background shows).
Picture draw(const Cell& cell, const char* letters) {
    Colours c{grey(228), grey(96), grey(16)};
    float hx = 7.75f;
    float hy = 7.75f;
    float radius = 7.75f;
    float cy = 8.0f;
    switch (cell.shape) {
        case Shape::Disc:
            break;
        case Shape::Bumper:
            hx = 8.0f;
            hy = 5.5f;
            radius = 5.5f;
            cy = 8.5f;
            break;
        case Shape::Trigger:
            hx = 8.0f;
            hy = 7.5f;
            radius = 4.0f;
            cy = 8.5f;
            c.fill = grey(196);
            break;
        case Shape::Stick:
            c = {grey(64), grey(210), grey(244)};
            break;
    }
    const float cx = static_cast<float>(kArtX) + 8.0f;
    Picture out{};
    for (int y = 0; y < kCellHeight; ++y) {
        for (int x = 0; x < kCellWidth; ++x) {
            const float d = rounded_box(
                static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f, cx, cy, hx, hy, radius
            );
            if (d <= 0.0f) {
                out[static_cast<std::size_t>(y * kCellWidth + x)] = d > -1.0f ? c.rim : c.fill;
            }
        }
    }
    int count = 0;
    while (letters[count] != 0) {
        ++count;
    }
    const int width = count * 5 + (count - 1);
    const int x0 = static_cast<int>(std::floor(cx - static_cast<float>(width) / 2.0f + 0.5f));
    const int y0 = static_cast<int>(std::floor(cy - 3.5f));
    for (int i = 0; i < count; ++i) {
        const auto rows = letter(letters[i]);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (((rows[static_cast<std::size_t>(row)] >> (4 - col)) & 1) != 0) {
                    out[static_cast<std::size_t>((y0 + row) * kCellWidth + x0 + i * 6 + col)] = c.ink;
                }
            }
        }
    }
    return out;
}

// How many texels of a box of the sheet are at least this opaque (alpha 0 to 128).
int opaque_in(const Rgba8Image& image, int x0, int y0, int x1, int y1) {
    int count = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if ((image.texel(x, y) >> 24) >= 64) {
                ++count;
            }
        }
    }
    return count;
}

// Whether `image` is one of the game's font sheets (it has three, one per font): the ten button cells in its row 96, as measured on dumped sheets.
// The four round buttons are filled in their first 16 columns (from x 2) and clear after them, the four shoulder and trigger pills fill most of
// 21 x 13 from (3, 2), the two stick cells hold a picture. Nothing else is both 256 x 128 and that.
bool is_font_sheet(const Rgba8Image& image) {
    if (image.width != kSheetWidth || image.height != kSheetHeight) {
        return false;
    }
    for (const Cell& cell : kCells) {
        const int u = cell.u;
        switch (cell.shape) {
            case Shape::Disc:
                if (opaque_in(image, u + kArtX, kCellRow, u + kArtX + 16, kCellRow + kCellHeight) < 150
                    || opaque_in(image, u + 19, kCellRow, u + kCellWidth, kCellRow + kCellHeight) != 0) {
                    return false;
                }
                break;
            case Shape::Bumper:
            case Shape::Trigger:
                if (opaque_in(image, u + 3, kCellRow + 2, u + 24, kCellRow + 15) < 200
                    || opaque_in(image, u, kCellRow, u + 3, kCellRow + kCellHeight) != 0) {
                    return false;
                }
                break;
            case Shape::Stick:
                if (opaque_in(image, u + 1, kCellRow + 2, u + 15, kCellRow + 15) < 100) {
                    return false;
                }
                break;
        }
    }
    return true;
}

}  // namespace

// ---- Up Your Arsenal ---------------------------------------------------------------------------------------------------------------
// Its round buttons are in a sheet of their own, 64 x 64 texels (dumped from a console): 16 x 16 pictures at (0, 1) Circle, (17, 1)
// Triangle, (34, 1) Square and (1, 18) Cross, in a few colour variants (the palette); the lower rows of the sheet are not a picture. Its
// font pages (256 x 128, 4 bits) hold the shoulder and trigger buttons as five 24 to 26 x 16 boxes: L1, R1, L2, R2 and an empty one, in
// reading order, where the page puts them (the rows move from page to page).
namespace {

struct IconCell {
    int x, y;
    std::size_t art;  // the index of the Switch picture (kCells)
};
constexpr std::array<IconCell, 4> kIcons = {{{0, 1, 3}, {17, 1, 2}, {34, 1, 1}, {1, 18, 0}}};
constexpr int kIconSize = 16;

bool is_icon_sheet(const Rgba8Image& image) {
    if (image.width != 64 || image.height != 64) {
        return false;
    }
    for (const IconCell& cell : kIcons) {
        const int solid = opaque_in(image, cell.x, cell.y, cell.x + kIconSize, cell.y + kIconSize);
        // A round button: mostly filled, with clear corners and a clear column after it.
        if (solid < 130 || solid > 250 || (image.texel(cell.x, cell.y) >> 24) >= 64
            || (image.texel(cell.x + kIconSize - 1, cell.y + kIconSize - 1) >> 24) >= 64
            || (image.texel(cell.x + kIconSize - 1, cell.y) >> 24) >= 64
            || (image.texel(cell.x, cell.y + kIconSize - 1) >> 24) >= 64
            || (cell.x + kIconSize < 64 && opaque_in(image, cell.x + kIconSize, cell.y, cell.x + kIconSize + 1, cell.y + kIconSize) != 0)) {
            return false;
        }
    }
    return true;
}

struct Box {
    int x, y, w, h;
};

// The boxes in `image` that are 22 to 28 x 15 to 17 texels of connected, at least half opaque texels, in reading order.
std::vector<Box> find_pills(const Rgba8Image& image) {
    std::vector<Box> found;
    std::vector<std::uint8_t> seen(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height), 0);
    std::vector<int> stack;
    auto solid = [&](int x, int y) { return (image.texel(x, y) >> 24) >= 40; };
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const std::size_t at = static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(x);
            if (seen[at] != 0 || !solid(x, y)) {
                continue;
            }
            int min_x = x, max_x = x, min_y = y, max_y = y, count = 0;
            stack.assign(1, y * image.width + x);
            seen[at] = 1;
            while (!stack.empty()) {
                const int here = stack.back();
                stack.pop_back();
                const int cx = here % image.width;
                const int cy = here / image.width;
                ++count;
                min_x = std::min(min_x, cx);
                max_x = std::max(max_x, cx);
                min_y = std::min(min_y, cy);
                max_y = std::max(max_y, cy);
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx;
                        const int ny = cy + dy;
                        if (nx < 0 || ny < 0 || nx >= image.width || ny >= image.height) {
                            continue;
                        }
                        const std::size_t n = static_cast<std::size_t>(ny) * static_cast<std::size_t>(image.width) + static_cast<std::size_t>(nx);
                        if (seen[n] == 0 && solid(nx, ny)) {
                            seen[n] = 1;
                            stack.push_back(ny * image.width + nx);
                        }
                    }
                }
            }
            const int w = max_x - min_x + 1;
            const int h = max_y - min_y + 1;
            if (w >= 22 && w <= 28 && h >= 15 && h <= 17 && count >= 90) {
                found.push_back({min_x, min_y, w, h});
            }
        }
    }
    std::sort(found.begin(), found.end(), [](const Box& a, const Box& b) { return a.y != b.y ? a.y < b.y : a.x < b.x; });
    return found;
}

bool is_font_page(const Rgba8Image& image, std::vector<Box>& pills) {
    if (image.width != kSheetWidth || image.height != kSheetHeight) {
        return false;
    }
    pills = find_pills(image);
    return pills.size() == 5;
}

// The pill of Switch picture `art` stretched over `box`, the box cleared first.
void draw_pill(Rgba8Image& image, const Box& box, std::size_t art) {
    const Picture picture = switch_picture(art);
    int x0 = kCellWidth, y0 = kCellHeight, x1 = -1, y1 = -1;
    for (int y = 0; y < kCellHeight; ++y) {
        for (int x = 0; x < kCellWidth; ++x) {
            if (picture[static_cast<std::size_t>(y * kCellWidth + x)] != 0) {
                x0 = std::min(x0, x);
                x1 = std::max(x1, x);
                y0 = std::min(y0, y);
                y1 = std::max(y1, y);
            }
        }
    }
    if (x1 < x0) {
        return;
    }
    const int sw = x1 - x0 + 1;
    const int sh = y1 - y0 + 1;
    for (int y = 0; y < box.h; ++y) {
        for (int x = 0; x < box.w; ++x) {
            const int sx = x0 + x * sw / box.w;
            const int sy = y0 + y * sh / box.h;
            image.set_texel(box.x + x, box.y + y, picture[static_cast<std::size_t>(sy * kCellWidth + sx)]);
        }
    }
}

// Up Your Arsenal's pictures: its round button sheet, or a font page's shoulder and trigger boxes. True when `image` was one of them.
bool patch_uya(Rgba8Image& image) {
    std::vector<Box> pills;
    const bool icons = is_icon_sheet(image);
    if (!icons && !is_font_page(image, pills)) {
        return false;
    }
    if (icons) {
        for (const IconCell& cell : kIcons) {
            // In a menu the Cross picture shows what answers it, the pad's right button, and the Circle picture the foot.
            const std::size_t from =
                menu_swapped() && (cell.art == 0 || cell.art == 3) ? 3 - cell.art : cell.art;
            const Picture art = g_style == Style::Switch ? switch_picture(from) : draw(kCells[cell.art], kCells[from].letters);
            for (int y = 0; y < kIconSize; ++y) {
                for (int x = 0; x < kIconSize; ++x) {
                    image.set_texel(cell.x + x, cell.y + y, art[static_cast<std::size_t>(y * kCellWidth + kArtX + x)]);
                }
            }
        }
    } else {
        // L1, R1, L2, R2 in reading order; the fifth box stays empty.
        constexpr std::array<std::size_t, 4> kPillArt = {4, 6, 5, 7};
        for (std::size_t i = 0; i < kPillArt.size(); ++i) {
            const Picture art = g_style == Style::Switch ? switch_picture(kPillArt[i]) : draw(kCells[kPillArt[i]], kCells[kPillArt[i]].letters);
            if (g_style == Style::Switch) {
                draw_pill(image, pills[i], kPillArt[i]);
            } else {
                for (int y = 0; y < kCellHeight && y < pills[i].h; ++y) {
                    for (int x = 0; x < kCellWidth && x < pills[i].w; ++x) {
                        image.set_texel(pills[i].x + x, pills[i].y + y, art[static_cast<std::size_t>(y * kCellWidth + x)]);
                    }
                }
            }
        }
    }
    static int told = 0;
    if (told++ < 6) {
        log::info("button glyphs: an Up Your Arsenal {} got the {} pictures", icons ? "button sheet" : "font page", g_style == Style::Switch ? "Switch" : "letters");
    }
    return true;
}

}  // namespace

void set_style(int style) {
    g_auto.store(style == 3, std::memory_order_relaxed);
    g_style.store(
        style == 1   ? Style::Letters
        : style == 2 ? Style::Switch
                     : Style::PlayStation,
        std::memory_order_relaxed
    );
}

void set_pad_style(int pad) {
    // Only the automatic style follows the pad; no pad leaves the pictures as they are.
    if (!g_auto.load(std::memory_order_relaxed) || pad < 0 || pad > 2) {
        return;
    }
    const Style now = pad == 1 ? Style::Letters : pad == 2 ? Style::Switch : Style::PlayStation;
    if (g_style.exchange(now, std::memory_order_relaxed) != now) {
        log::info(
            "button glyphs: the controller in use shows {} pictures",
            pad == 0   ? "PlayStation"
            : pad == 1 ? "letter"
                       : "Switch"
        );
    }
}

Style style() {
    return g_style.load(std::memory_order_relaxed);
}

void set_menu_context(bool menu) {
    g_menu.store(menu, std::memory_order_relaxed);
}

void set_keys_shown(bool shown) {
    g_keys.store(shown, std::memory_order_relaxed);
}

// The style the sheets are made in: the PlayStation's own pictures while the keys are shown.
static Style shown_style() {
    return g_keys.load(std::memory_order_relaxed) ? Style::PlayStation
                                                  : g_style.load(std::memory_order_relaxed);
}

bool menu_swapped() {
    return shown_style() != Style::PlayStation && g_menu.load(std::memory_order_relaxed);
}

unsigned variant() {
    return (static_cast<unsigned>(shown_style()) << 1) | (menu_swapped() ? 1u : 0u);
}

bool patch(Rgba8Image& image) {
    if (shown_style() == Style::PlayStation) {
        return false;
    }
    if (!is_font_sheet(image)) {
        return patch_uya(image);
    }
    for (std::size_t k = 0; k < kCells.size(); ++k) {
        const Cell& cell = kCells[k];
        // In a menu the Cross cell (the foot) shows what answers it, the pad's right button, and the Circle cell the foot.
        const std::size_t from = menu_swapped() && (k == 0 || k == 3) ? 3 - k : k;
        const Picture art = g_style == Style::Switch ? switch_picture(from) : draw(cell, kCells[from].letters);
        // What is behind a picture: the sheet's own background (the cell's first texel; the pictures start further in).
        const std::uint32_t background = image.texel(cell.u, kCellRow);
        for (int y = 0; y < kCellHeight; ++y) {
            for (int x = 0; x < kCellWidth; ++x) {
                const std::uint32_t picture = art[static_cast<std::size_t>(y * kCellWidth + x)];
                image.set_texel(cell.u + x, kCellRow + y, picture != 0 ? picture : background);
            }
        }
    }
    static int told = 0;
    if (told++ < 4) {
        log::info(
            "button glyphs: a font sheet got the {} pictures",
            g_style == Style::Switch ? "Switch" : "letters"
        );
    }
    return true;
}

}  // namespace openrac::renderer::button_glyphs
