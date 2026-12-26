// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The room of a campaign for two: the planet along the top, the two heroes side by side as the
// disc's staging for one console has them, the talk under them, and at the right the planet's
// missions, how hard they are and the room's buttons. The second place says how a partner comes in
// while nobody sits there.

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "mpui/front/deadlocked/kit.h"
#include "mpui/front/deadlocked/screens.h"
#include "mpui/front/screens/parts.h"

namespace openrac::mpui::front::deadlocked {
namespace {

constexpr float kStripBottom = 67.5f;
constexpr float kBodyTop = 98.0f;
constexpr float kLabelHigh = 18.0f;
constexpr float kMissionsWide = 176.0f;
constexpr float kMissionsWider = 236.0f;
constexpr float kButton = 20.0f;
constexpr float kTalkHigh = 56.0f;
constexpr float kReadyHigh = 18.0f;
constexpr float kStar = 11.0f;
constexpr float kPi2 = 6.2832f;

// The planet along the top, who hosts and who may come in.
void draw_room_strip(Front& front, const Area& area) {
    const openrac_front_state& state = front.state();
    const openrac_front_coop& coop = state.coop;
    Painter& paint = front.paint();

    if (coop.planet.banner != 0) {
        draw_shown(paint, coop.planet.banner, area, kStripShape);
    } else {
        draw_art(paint, ART_STRIP, area);
    }

    paint.fill_down(area, {0, 0, 0, 0.1f}, {0, 0, 0, 0.7f});
    Area line = area.inset(10.0f, 3.0f);
    line = line.cut_bottom(18.0f);
    const std::string host = say("Host: {0}", state.match.host_name);
    paint.text(
        line.cut_right(std::min(paint.width(host, kSmallText) + 1.0f, line.w * 0.45f)),
        host,
        kSmallText,
        theme::kGold,
        Align::RIGHT
    );
    line.cut_right(12.0f);

    if (state.voice_trouble[0] != 0) {
        paint.icon(Icon::MICROPHONE_OFF, line.cut_left(16.0f), 12.0f, theme::kWarning);
        draw_sliding(front, line, state.voice_trouble, kSmallText, theme::kWarning);
    } else {
        paint.text(line, coop.access, kSmallText, theme::kGold);
    }
}

// The number of the place in the corner of its panel, in the player's colour on the disc's HUD.
void draw_number(Painter& paint, const Area& panel, int place) {
    const Colour tone = place == 0 ? theme::kFriend : theme::kWarning;
    const Area plate{panel.x + 6.0f, panel.y + 26.0f, 30.0f, 20.0f};
    paint.fill(plate, {0, 0, 0, 0.55f});
    paint.fill({plate.x, plate.bottom() - 2.0f, plate.w, 2.0f}, tone);
    paint
        .text(plate, place == 0 ? say("P1") : say("P2"), {Font::PLAIN, 15.0f}, tone, Align::CENTRE);
}

// A player's place: the hero, the name over it, the suit and whether they are ready under it.
// Returns whether it is chosen.
Item draw_player(Front& front, const Area& panel, const openrac_front_person& person, int place) {
    Ui& ui = front.ui();
    Painter& paint = front.paint();
    const Item item = ui.item(make_id("co-op seat", person.key), panel, true, false);
    const bool lit = item.focused;
    const bool away = has(person, OPENRAC_FRONT_AWAY);
    const bool ready = has(person, OPENRAC_FRONT_READY);
    draw_art(paint, ART_HERO, panel);
    paint.hero(place, person.skin, std::max(person.team, 0), panel.inset(6.0f, 22.0f));

    if (away) {
        paint.fill(panel, {0, 0, 0, 0.5f});
    }

    const Area head{panel.x, panel.y, panel.w, 22.0f};
    paint.fill_down(head, {0, 0, 0, 0.7f}, {0, 0, 0, 0.35f});
    Area name = head.inset(8.0f, 0.0f);
    ui.ping(name.cut_right(44.0f), person.ping);
    name.cut_right(4.0f);
    Colour colour;

    if (const Icon mark = person_mark(person, colour); mark != Icon::NONE) {
        paint.icon(mark, name.cut_left(16.0f), 12.0f, colour);
    }

    paint.text(name, person.name, kBodyText, name_colour(person.flags, lit));
    draw_number(paint, panel, place);

    Area foot{panel.x, panel.bottom() - 42.0f, panel.w, 42.0f};
    paint.fill_down(foot, {0, 0, 0, 0.25f}, {0, 0, 0, 0.8f});
    const Area bar = foot.cut_bottom(21.0f);
    Area suit = foot.inset(8.0f, 0.0f);
    draw_card_icons(front, suit.cut_right(36.0f), person, lit);
    suit.cut_right(4.0f);
    paint.text(suit, person.skin_name, kSmallText, theme::kGold);
    const std::string state = has(person, OPENRAC_FRONT_LOADING) && person.download >= 0
                                  ? say("Loading {0}%", std::to_string(person.download))
                              : away  ? std::string(say("Connection lost"))
                              : ready ? std::string(say("READY"))
                                      : std::string(say("NOT READY"));
    const Colour tone = away ? theme::kWarning : ready ? theme::kFriend : theme::kMuted;

    if (ready && !away) {
        paint.fill(bar, theme::kFriend.faded(0.16f));
    }

    paint.text(bar, state, kHeadingText, tone, Align::CENTRE);

    if (lit) {
        selected(paint, panel.inset(-2.6f * kAcross, -1.2f * kDown), 0.25f);
    }

    return item;
}

// The second place while it is free: how a partner comes in.
void draw_free_place(Front& front, const Area& panel) {
    const openrac_front_state& state = front.state();
    const openrac_front_coop& coop = state.coop;
    Ui& ui = front.ui();
    Painter& paint = front.paint();
    const Item item = ui.item(make_id("co-op free seat"), panel, state.social != 0, false);
    recess(paint, panel);
    const float pulse =
        0.55f + 0.2f * static_cast<float>(std::sin(std::fmod(ui.time(), 2.0) * 0.5 * kPi2));
    paint.fill({panel.x, panel.y, panel.w, 22.0f}, {0, 0, 0, 0.3f});
    paint.text(
        {panel.x + 8.0f, panel.y, panel.w - 16.0f, 22.0f},
        say("Open slot"),
        kBodyText,
        item.focused ? theme::kBright : theme::kMuted
    );
    draw_number(paint, panel, 1);
    Area words = panel.inset(10.0f, 0.0f);
    words.cut_top(panel.h * 0.24f);
    paint.icon(Icon::FRIEND_ADD, words.cut_top(38.0f), 34.0f, theme::kWarning.faded(pulse));
    words.cut_top(6.0f);
    words.cut_top(
        paint.wrapped(
            words, say("Waiting for a partner"), kBodyText, theme::kGold, 18.0f, Align::CENTRE
        )
        + 8.0f
    );

    if (coop.code[0] != 0) {
        paint.text(words.cut_top(16.0f), say("Code"), kSmallText, theme::kMuted, Align::CENTRE);
        paint.text(
            words.cut_top(26.0f), coop.code, {Font::PLAIN, 22.0f}, theme::kWarning, Align::CENTRE
        );
    }
    if (item.focused) {
        selected(paint, panel.inset(-2.6f * kAcross, -1.2f * kDown), 0.25f);
    }
    if (item.chosen) {
        front.show(Popup::INVITE);
    }
}

// The missions of the planet, with the stars each was finished in. The host chooses.
void draw_missions(Front& front, const Area& area) {
    const openrac_front_state& state = front.state();
    const openrac_front_coop& coop = state.coop;
    Ui& ui = front.ui();
    Painter& paint = front.paint();
    Area panel = area;
    const Area label = panel.cut_top(kLabelHigh * kDown);
    const auto finished = std::count_if(
        coop.missions, coop.missions + coop.mission_count, [](const openrac_front_mission& each) {
            return each.stars > 0;
        }
    );
    band(paint, label);
    draw_label(
        paint, label, say("MISSIONS"), of_text(static_cast<int>(finished), coop.mission_count)
    );
    panel.cut_top(2.0f * kDown);
    recess(paint, panel);
    ListSpec spec;
    spec.name = "co-op missions";
    spec.count = coop.mission_count;
    spec.pitch = std::max(
        std::min(panel.h / static_cast<float>(std::max(spec.count, 1)), kRowHigh * kDown),
        ui.touch() ? 25.0f : 17.0f
    );
    spec.key = [&coop](int n) {
        return static_cast<std::uint64_t>(coop.missions[n].id);
    };
    // One size for all the names. One too long even so slides while it is selected.
    TextStyle print = kSmallText;
    const float room = panel.w - 12.0f - 14.0f - 29.0f;
    float longest = 1.0f;

    for (int n = 0; n < coop.mission_count; ++n) {
        longest = std::max(longest, paint.width(coop.missions[n].name, print));
    }

    print.across = std::clamp(room / longest, 0.78f, 1.0f);

    const ListResult result = ui.list(rows_of(panel), spec, [&](const ListRow& row) {
        const openrac_front_mission& mission = coop.missions[row.index];
        const bool on = row.index == coop.mission;
        Area line = row.area.inset(6.0f, 0.0f);

        if (on) {
            paint.fill(row.area.inset(2.6f * kAcross, 1.0f), steel_colour(0x501F1CA3u));
        }

        paint.icon(on ? Icon::PLAY : Icon::NONE, line.cut_left(14.0f), 10.0f, theme::kGold);

        // One star and its number: five would leave a name no room.
        Area stars = line.cut_right(29.0f);

        if (mission.open == 0) {
            paint.icon(Icon::LOCK, stars.cut_right(14.0f), 11.0f, theme::kDisabled);
        } else if (mission.stars > 0) {
            paint.icon(Icon::STAR, stars.cut_right(14.0f), kStar, theme::kWarning);
            stars.cut_right(2.0f);
            paint
                .text(stars, std::to_string(mission.stars), kSmallText, theme::kGold, Align::RIGHT);
        }

        const Colour tone = row.item.focused    ? theme::kBright
                            : mission.open == 0 ? theme::kDisabled
                            : on                ? theme::kGold
                                                : theme::kMuted;

        if (row.item.focused) {
            draw_sliding(front, line, mission.name, print, tone);
        } else {
            paint.text(line, cut_to(paint, mission.name, print, line.w), print, tone);
        }
    });

    if (result.chosen >= 0) {
        const openrac_front_mission& mission = coop.missions[result.chosen];

        if (state.match.host != 0 && mission.open != 0) {
            front.send(OPENRAC_FRONT_DO_COOP_MISSION, mission.id);
        } else {
            ui.sound(SOUND_DENIED);
        }
    }
}

// How many are ready and what the room waits for, or the seconds until the start.
void draw_ready(Front& front, const Area& area) {
    const openrac_front_match& match = front.state().match;
    Painter& paint = front.paint();
    band(paint, area);
    Area line = area.inset(8.0f, 0.0f);

    if (match.countdown >= 0) {
        const float pulse =
            0.6f + 0.4f * static_cast<float>(std::cos(std::fmod(front.ui().time(), 1.0) * kPi2));
        paint.fill(area, steel_colour(0x801F1CA3u).faded(pulse));
        paint.text(line, countdown_text(match), kHeadingText, theme::kGold, Align::CENTRE);
        return;
    }

    line.cut_left(
        paint.text(
            line,
            ready_text(match),
            kHeadingText,
            everyone_ready(match) ? theme::kFriend : theme::kGold
        )
        + 12.0f
    );
    bool map = false;
    const std::string wait = match.players < 2 && match.can_start != 0
                                 ? std::string(say("You may start alone"))
                                 : room_wait_text(match, map);
    paint.text(line, wait, kSmallText, map ? theme::kWarning : theme::kGold, Align::RIGHT);
}

}  // namespace

Frame draw_coop_staging_page(Front& front, std::string_view title) {
    const openrac_front_state& state = front.state();
    const openrac_front_coop& coop = state.coop;
    Ui& ui = front.ui();
    Painter& paint = front.paint();
    const float right = inner_right(paint);
    const float side = right - (front.wide() ? kMissionsWider : kMissionsWide);
    const float left_end = side - 3.0f;
    const Frame frame = draw_page(ui, title);
    draw_room_strip(front, px(kLeft, kTop, right, kStripBottom));

    // ---- Where it goes: the planet and the mission ----

    const std::string mission = coop.mission >= 0 && coop.mission < coop.mission_count
                                    ? coop.missions[coop.mission].name
                                    : "";
    Area line = px(kLeft, 70.5f, right, 88.5f);
    recess(paint, line);
    line = line.inset(8.0f, 0.0f);
    const float wants = second_width(
        paint.width(coop.planet.name, kBodyText) + 1.0f,
        paint.width(mission, kBodyText) + 1.0f,
        line.w - 12.0f
    );
    paint.text(line.cut_right(wants), mission, kBodyText, theme::kGold, Align::RIGHT);
    line.cut_right(12.0f);
    paint.text(line, coop.planet.name, kBodyText, theme::kGold);
    band(paint, px(kLeft, 91.0f, right, 95.0f));

    // ---- The room's buttons, first: the selection starts on them ----

    constexpr std::array kCommands{RoomCommand::GO, RoomCommand::SKIN, RoomCommand::INVITE};
    const float buttons = kBottom - static_cast<float>(kCommands.size()) * (kButton + 2.0f);

    for (std::size_t n = 0; n < kCommands.size(); ++n) {
        const float top = buttons + 2.0f + static_cast<float>(n) * (kButton + 2.0f);
        const Area place = px(side, top, right, top + kButton);
        recess(paint, place);
        draw_room_command(front, kCommands[n], rows_of(place).inset(0.0f, -1.0f));
    }

    // ---- The two ----

    const float talk_top = kBottom - kTalkHigh;
    const float ready_top = talk_top - kReadyHigh - 2.0f;
    const float half = (left_end - kLeft - 3.0f) * 0.5f;
    const openrac_front_person* chosen = nullptr;

    for (int place = 0; place < 2; ++place) {
        const float from = kLeft + static_cast<float>(place) * (half + 3.0f);
        const Area panel = px(from, kBodyTop, from + half, ready_top - 3.0f);

        if (place >= state.people_count) {
            draw_free_place(front, panel);
            continue;
        }

        const Item item = draw_player(front, panel, state.people[place], place);

        if (item.focused) {
            chosen = &state.people[place];
        }
        if (item.chosen) {
            choose_seat(front, place);
        }
    }

    draw_ready(front, px(kLeft, ready_top, left_end, ready_top + kReadyHigh));
    Area talk = px(kLeft, talk_top, left_end, kBottom);
    recess(paint, talk);
    const Area entry = talk.cut_bottom(20.0f * kDown).inset(3.0f, 1.0f);
    draw_chat_lines(front, talk, "room talk");
    draw_chat_entry(front, entry, "room entry");

    // ---- The missions, and how hard they are ----

    const float hard_top = buttons - 23.0f;
    draw_missions(front, px(side, kBodyTop, right, hard_top - 3.0f));
    const Area hard = px(side, hard_top, right, hard_top + 21.0f);
    recess(paint, hard);
    const Item step = ui.item(make_id("co-op difficulty"), rows_of(hard), coop.option_count > 0);
    Area words = hard.inset(8.0f, 0.0f);
    words.cut_left(draw_stars(paint, words, coop.difficulty, kStar) + 6.0f);

    if (const char* const said = coop.difficulties[std::clamp(coop.difficulty, 0, 4)];
        said != nullptr) {
        paint.text(
            words, said, kSmallText, step.focused ? theme::kBright : theme::kGold, Align::RIGHT
        );
    }
    if (step.focused && coop.option_count > 0) {
        const int by = ui.take(PRESS_LEFT) ? -1 : ui.take(PRESS_RIGHT) || step.chosen ? 1 : 0;

        if (by != 0) {
            ui.sound(SOUND_MOVE);
            front.send(OPENRAC_FRONT_DO_COOP_STEP, coop.options[0].id, by);
        }
    }

    take_room_presses(front, chosen, true);

    return frame;
}

}  // namespace openrac::mpui::front::deadlocked
