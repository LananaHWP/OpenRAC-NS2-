// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Deadlocked's look, by the measures and colours of the disc's own menu layouts ("HBN_BEG", 59 of
// them): a page between 4.8 % and 94.7 % of the picture, a dark red band over it with the title and
// one under it with the commands, a strip of red art behind the title, and between them panels of
// dark glass parted by thin red lines. The selected row is red glass that fades towards two of its
// corners, held by the brackets of the game's selection frame (layouts 0 and 1).

#include <algorithm>
#include <array>

#include "mpui/front/chrome.h"
#include "mpui/front/contract.h"
#include "mpui/front/look.h"
#include "mpui/front/theme.h"

namespace openrac::mpui::front {
namespace {

// The page's side, and its bands from the top down (layout 0x25's, in units of the picture).
constexpr float kSide = 28.0f;
constexpr float kTitleTop = 25.0f;
constexpr float kTitleHigh = 27.0f;
constexpr float kBodyTop = 55.0f;
constexpr float kBodyBottom = 395.0f;
constexpr float kFootTop = 397.5f;
constexpr float kFootHigh = 21.5f;
constexpr float kMargin = 8.0f;

// The layouts' own colours: a band, the brackets, and the light pieces in their corners.
constexpr Colour kBand{84, 15, 7, 0.80f};
constexpr Colour kBracket{142, 9, 9, 1.0f};
constexpr Colour kGlint{200, 200, 200, 0.48f};
constexpr Colour kGlass{0, 0, 0, 0.42f};

// Draws one of the selection frame's two brackets at the corner `at`: arms `across` and `down`
// long, which point where their signs do.
void bracket(Painter& paint, Point at, float across, float down, float thick, float alpha) {
    const float x = across < 0.0f ? -1.0f : 1.0f;
    const float y = down < 0.0f ? -1.0f : 1.0f;
    const float cut = thick * 1.6f;
    // Each arm ends in a slant, and the corner between them is cut, as the disc's shapes are.
    const std::array<Point, 6> along{{
        {at.x + x * cut, at.y},
        {at.x + across, at.y},
        {at.x + across - x * thick, at.y + y * thick},
        {at.x + x * (cut + thick * 0.4f), at.y + y * thick},
        {at.x + x * thick * 0.5f, at.y + y * thick * 0.5f},
        {at.x + x * cut * 0.5f, at.y + y * cut * 0.5f},
    }};
    const std::array<Point, 6> up{{
        {at.x, at.y + y * cut},
        {at.x, at.y + down},
        {at.x + x * thick, at.y + down - y * thick},
        {at.x + x * thick, at.y + y * (cut + thick * 0.4f)},
        {at.x + x * thick * 0.5f, at.y + y * thick * 0.5f},
        {at.x + x * cut * 0.5f, at.y + y * cut * 0.5f},
    }};
    paint.shape(along, kBracket.faded(alpha));
    paint.shape(up, kBracket.faded(alpha));
}

// The little light wedge in a bracket's corner.
void glint(Painter& paint, Point at, float x, float y, float size, float alpha) {
    const std::array<Point, 4> wedge{{
        {at.x, at.y},
        {at.x + x * size, at.y},
        {at.x + x * size * 0.55f, at.y + y * size * 0.45f},
        {at.x, at.y + y * size},
    }};
    paint.shape(wedge, kGlint.faded(alpha));
}

void brackets(Painter& paint, const Area& area, float across, float down, float thick, float alpha) {
    bracket(paint, {area.x, area.bottom()}, across, -down, thick, alpha);
    bracket(paint, {area.right(), area.y}, -across, down, thick, alpha);
    glint(paint, {area.x + thick + 1.0f, area.bottom() - thick - 1.0f}, 1.0f, -1.0f, thick * 2.0f, alpha);
    glint(paint, {area.right() - thick - 1.0f, area.y + thick + 1.0f}, -1.0f, 1.0f, thick * 2.0f, alpha);
}

// A band of the page, with a strip of the menus' red art where the game has given one.
void band(Painter& paint, const Area& area, int art) {
    paint.fill(area, kBand);

    if (art != 0) {
        paint.strip(Picture{.id = art}, area, 0.62f, Colour{255, 255, 255, 0.85f});
    }
}

Frame places(float width) {
    const float w = width - 2.0f * kSide;
    const float third = w * 0.27f;
    Frame out;
    out.body =
        Area{kSide, kBodyTop, w, kBodyBottom - kBodyTop}.inset(kMargin, kMargin);
    out.hint_left = {kSide, kFootTop, third, kFootHigh};
    out.hint_middle = {kSide + third, kFootTop, w - 2.0f * third, kFootHigh};
    out.hint_right = {kSide + w - third, kFootTop, third, kFootHigh};

    return out;
}

Frame frame(Ui& ui, std::string_view title) {
    Painter& paint = ui.paint();
    const float width = paint.picture().w;
    const float w = width - 2.0f * kSide;
    const Area page{kSide, kTitleTop, w, kFootTop + kFootHigh - kTitleTop};
    band(paint, {kSide, kTitleTop, w, kTitleHigh}, OPENRAC_FRONT_BANNER);
    paint.fill({kSide, kBodyTop, w, kBodyBottom - kBodyTop}, kGlass);
    band(paint, {kSide, kFootTop, w, kFootHigh}, 0);
    paint.text(
        {kSide + 14.0f, kTitleTop, w - 28.0f, kTitleHigh},
        title,
        {Font::WIDE, theme::kTitle},
        theme::kBright,
        Align::LEFT
    );
    brackets(paint, page.inset(-5.0f, -5.0f), 92.0f, 64.0f, 3.4f, 1.0f);

    return places(width);
}

Area popup(Ui& ui, const Area& box, std::string_view title) {
    Painter& paint = ui.paint();
    constexpr float kHead = 30.0f;
    constexpr float kFoot = 8.0f;
    paint.fill(box, theme::kPopup);
    band(paint, {box.x, box.y, box.w, kHead}, OPENRAC_FRONT_BANNER);
    paint.fill({box.x, box.bottom() - 3.0f, box.w, 3.0f}, kBand);
    paint.text(
        {box.x + 14.0f, box.y, box.w - 28.0f, kHead},
        title,
        {Font::WIDE, theme::kHeading},
        theme::kBright,
        Align::LEFT
    );
    brackets(paint, box.inset(-4.0f, -4.0f), 48.0f, 34.0f, 3.0f, 1.0f);
    Area inside = box.inset(kPopupInset, 0.0f);
    inside.cut_top(kHead + 14.0f);
    inside.cut_bottom(kFoot + 14.0f);

    return inside;
}

// The game shades its selection from its red in two corners to nothing in the others (0x0049BAB0).
void mark(Painter& paint, const Area& row, float strength) {
    const Area bar = row.inset(0.0f, 1.0f);
    paint.fill(bar, theme::kBar.faded(strength * 0.55f));
    paint.fade(bar, theme::kBar.faded(strength), theme::kBar.faded(strength * 0.15f));

    // The brackets hold a row that has room for them.
    if (bar.w > 40.0f && bar.h > 10.0f) {
        const float down = std::min(bar.h * 0.55f, 22.0f);
        brackets(paint, bar.inset(-1.0f, -0.5f), std::min(bar.w * 0.2f, 26.0f), down, 1.6f, strength);
    }
}

}  // namespace

constinit const Look kDeadlocked{
    .colours =
        {
            .gold = {208, 208, 208, 1.0f},
            .bright = {255, 255, 255, 1.0f},
            .muted = {158, 150, 150, 1.0f},
            .disabled = {104, 100, 100, 1.0f},
            .ally = {122, 230, 140, 1.0f},
            .danger = {255, 96, 64, 1.0f},
            .whisper = {206, 176, 248, 1.0f},
            .warning = {240, 220, 64, 1.0f},
            .shadow = {0, 0, 0, 0.56f},
            .line = {168, 11, 11, 0.50f},
            .line_hot = {200, 24, 18, 1.0f},
            .panel = {84, 15, 7, 0.80f},
            .popup = {24, 5, 4, 1.0f},
            .field = {0, 0, 0, 0.45f},
            .scrim = {0, 0, 0, 0.55f},
            .bar = {158, 22, 20, 0.70f},
            .bar_hover = {158, 22, 20, 0.28f},
            .teams =
                {
                    {92, 148, 255, 1.0f},
                    {255, 84, 70, 1.0f},
                    {96, 214, 104, 1.0f},
                    {255, 156, 56, 1.0f},
                    {246, 222, 76, 1.0f},
                    {176, 112, 246, 1.0f},
                    {86, 220, 224, 1.0f},
                    {248, 140, 200, 1.0f},
                    {162, 170, 72, 1.0f},
                    {186, 78, 104, 1.0f},
                },
        },
    .widest = kPictureHeight * 64.0f / 27.0f,
    .places = places,
    .frame = frame,
    .popup = popup,
    .mark = mark,
};

}  // namespace openrac::mpui::front
