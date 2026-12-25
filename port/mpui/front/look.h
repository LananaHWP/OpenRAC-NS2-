// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// How a game's online menus look: its colours, the frame of its screens, the panel of its popups and
// what marks the selected row. The screens draw through theme.h and chrome.h and name no game; the
// binding chooses the look once (use_look), before its first frame. Game thread only.

#pragma once

#include <string_view>

#include "mpui/front/geometry.h"

namespace openrac::mpui::front {

class Painter;
class Ui;
struct Frame;

// The gold and amber names are Up Your Arsenal's; each game puts its own colours in their places.
struct Colours {
    Colour gold;  // The menus' text.
    Colour bright;  // The selected row's.
    Colour muted;  // Secondary text and counts.
    Colour disabled;  // What cannot be chosen now.
    Colour ally;  // Friends, your own name, "ready".
    Colour danger;  // A failed ping, an error's sign.
    Colour whisper;  // Private messages.
    Colour warning;  // A middling ping, a warning notice.
    Colour shadow;  // Under every text, as the game prints it.
    Colour line;  // Panels' edges, the lines between rows.
    Colour line_hot;  // The frame's lit traces.
    Colour panel;  // The frame's plates and the main panel.
    Colour popup;  // A popup: the amber over black.
    Colour field;  // A text field, a slider's track.
    Colour scrim;  // Over the screen under a popup.
    Colour bar;  // The bar behind the selected row.
    Colour bar_hover;  // Behind the row under the pointer.
    Colour teams[10];  // In the game's order.
};

// The colours in use (theme.h names them).
extern constinit Colours g_colours;

struct Look {
    Colours colours;
    float widest;  // The widest layout, in units: a wider window keeps it in its middle.
    Frame (*places)(float width);
    Frame (*frame)(Ui& ui, std::string_view title);
    Area (*popup)(Ui& ui, const Area& box, std::string_view title);
    // Marks `row`, the selected one, as strongly as `strength` says.
    void (*mark)(Painter& paint, const Area& row, float strength);
};

extern const Look kUpYourArsenal;
extern const Look kDeadlocked;

// Returns the look in use, Up Your Arsenal's until another is chosen.
const Look& look();
void use_look(const Look& look);

}  // namespace openrac::mpui::front
