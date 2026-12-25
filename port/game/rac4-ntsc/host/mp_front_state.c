/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * What the online screens show while a server is there: the client's games and room (mp_client.h),
 * the staging room's slots in the game's settings object, the last match's results, and the
 * launcher's people. Nothing here changes the game. */
#include <stdio.h>
#include <string.h>

#include "mp_front_live.h"
#include "mp_match.h"
#include "mp_net.h"
#include "mp_results.h"
#include "mpui/words.h"
#include "openrac/game_host.h"
#include "openrac/mp_front_people.h"
#include "openrac/mp_front_settings.h"
#include "rac4_game.h"

#define COUNT(a) ((int)(sizeof(a) / sizeof(a)[0]))
#define PEOPLE_MS 5000
#define LINES 64
#define NO_CLIENT 0xFF

static openrac_front_game g_games[MP_GAMES];
static openrac_front_person g_people[MP_DISC_SLOTS];
static openrac_front_line g_lines[LINES];
static openrac_front_result g_results[MP_DISC_SLOTS];
static openrac_front_fact g_terms[24];
static const char* g_skins[MP_SKINS];
static int32_t g_skin_ids[MP_SKINS];
static uint64_t g_shown_game;

uint64_t rac4_front_game_key(const char* code) {
    return openrac_front_person_key(code);
}

void rac4_front_show_game(uint64_t key) {
    g_shown_game = key;
}

void rac4_front_results_seen(void) {
    rac4_mp_match_played(1);
}

/* Copies a name of the settings object, which may fill its field. */
static void read_name(char* out, size_t size, gaddr at, size_t field) {
    uint8_t bytes[17] = {0};

    memcpy(bytes, G(at), field < sizeof bytes - 1 ? field : sizeof bytes - 1);
    rac4_front_utf8(out, size, bytes);
}

int rac4_front_own_slot(const struct mp_client* c, int seat) {
    const gaddr s = RAC4_HERE(gaddr, NET_SETTINGS);
    const int me = c != NULL ? mp_client_index(c) : -1;

    for (int n = 0; s != 0 && me >= 0 && n < MP_DISC_SLOTS; n++) {
        if (GREF(uint8_t, s + SETTINGS_CLIENTS + (gaddr)n) == me && seat-- == 0) {
            return n;
        }
    }

    return -1;
}

/* ---- The game list ---- */

static void fill_games(openrac_front_state* state, const struct mp_client* c) {
    int shown = 0;

    for (int n = 0; n < c->game_count; n++) {
        const struct mp_game* from = &c->games[n];
        const struct mp_advert* ad = &from->advert;
        const int map = rac4_front_map_of(ad->level);
        const int most = from->capacity > 0 ? from->capacity : ad->capacity;

        /* A game of a map or a mode this build does not know cannot be shown or joined. */
        if (map < 0 || ad->mode < 0 || ad->mode >= MP_MODES) {
            continue;
        }
        if (rac4_front_hides(map, ad->mode, from->players, most, ad->started, 0, 0)) {
            state->filtered++;
            continue;
        }

        openrac_front_game* out = &g_games[shown++];

        *out = (openrac_front_game){.key = rac4_front_game_key(from->code),
                                    .map = map,
                                    .mode = ad->mode,
                                    .players = from->players,
                                    .most = most,
                                    .ping = c->clock.known ? (int)c->clock.rtt : -1,
                                    .minutes = ad->rules[RULE_MINUTES]};
        out->flags |= from->players >= most ? OPENRAC_FRONT_GAME_FULL : 0;
        out->flags |= ad->started ? OPENRAC_FRONT_GAME_STARTED | OPENRAC_FRONT_GAME_REFUSED : 0;
        rac4_front_copy(out->name, sizeof out->name, ad->name[0] != 0 ? ad->name : from->host);
        rac4_front_copy(out->host, sizeof out->host, from->host);
        rac4_front_copy(out->map_name, sizeof out->map_name, rac4_front_map_name(map));
        rac4_front_copy(
            out->mode_name,
            sizeof out->mode_name,
            rac4_front_mode_name(ad->mode, rac4_front_teams(ad->mode, ad->rules))
        );
        rac4_front_say_rules(out->rules, sizeof out->rules, ad->mode, ad->rules);

        if (ad->started) {
            rac4_front_copy(out->reason, sizeof out->reason, openrac_say("Match already started."));
        }
        if (out->key == g_shown_game || state->map_picture == 0) {
            state->map_picture = RAC4_FRONT_MAP_PHOTO + map;
        }
    }

    state->games = g_games;
    state->game_count = shown;
}

/* ---- The room ---- */

static void fill_seat(
    openrac_front_state* state, const struct mp_client* c, gaddr s, int slot, int second
) {
    openrac_front_person* out = &g_people[state->people_count++];
    const int client = GREF(uint8_t, s + SETTINGS_CLIENTS + (gaddr)slot);
    const struct mp_member* member = mp_client_member_at(c, client);
    const int state_of = GREF(uint8_t, s + SETTINGS_STATES + (gaddr)slot);
    const int own = client == mp_client_index(c);

    *out = (openrac_front_person){
        .key = ((uint64_t)(uint32_t)(member != NULL ? member->session : 0) << 8) + 1u + (uint64_t)slot,
        .session = member != NULL ? member->session : 0,
        .slot = slot,
        .ping = -1,
        .platform = OPENRAC_FRONT_NO_CARD,
        .input = OPENRAC_FRONT_OTHER_PAD,
        .team = GREF(uint8_t, s + SETTINGS_TEAMS + (gaddr)slot),
        .skin = GREF(uint8_t, s + SETTINGS_SKINS + (gaddr)slot),
        .volume = 100,
        .games = -1,
        .wins = -1,
    };
    read_name(out->name, sizeof out->name, s + SETTINGS_NAMES + 16u * (gaddr)slot, 16);
    read_name(out->clan, sizeof out->clan, s + SETTINGS_CLANS + 8u * (gaddr)slot, 8);
    rac4_front_copy(out->skin_name, sizeof out->skin_name, rac4_front_skin_name(out->skin));
    out->flags |= OPENRAC_FRONT_ONLINE_NOW;
    out->flags |= own ? OPENRAC_FRONT_SELF : 0;
    out->flags |= second ? OPENRAC_FRONT_SECOND_SEAT : 0;
    out->flags |= !second && client == mp_client_host(c) ? OPENRAC_FRONT_HOST : 0;
    out->flags |= state_of == SLOT_READY || state_of == SLOT_STARTED ? OPENRAC_FRONT_READY : 0;
    out->flags |= member != NULL && member->away ? OPENRAC_FRONT_AWAY : 0;

    if (!own && mp_client_index(c) == mp_client_host(c) && (c->features & FEATURE_KICK) != 0) {
        out->powers |= OPENRAC_FRONT_POWER_KICK;
    }
    if (own && c->clock.known) {
        out->ping = (int)c->clock.rtt;
    }
    if (own && !second) {
        state->me.team = out->team;
        state->me.skin = out->skin;
        state->match.my_team = out->team;
    }

    state->match.ready += (out->flags & OPENRAC_FRONT_READY) != 0;
}

static void fill_room(openrac_front_state* state, const struct mp_client* c) {
    const gaddr s = RAC4_HERE(gaddr, NET_SETTINGS);
    openrac_front_match* match = &state->match;
    const uint8_t* rules = c->advert.rules;
    int before = -1;

    if (s == 0) {
        return;
    }

    for (int n = 0; n < MP_DISC_SLOTS; n++) {
        const int client = GREF(uint8_t, s + SETTINGS_CLIENTS + (gaddr)n);

        if (client != NO_CLIENT) {
            fill_seat(state, c, s, n, client == before);
            before = client;
        }
    }

    const int map = rac4_front_map_of(GREF(int16_t, s + SETTINGS_LEVEL));
    const int mode = GREF(uint8_t, s + SETTINGS_MODE);

    state->people = g_people;
    match->host = mp_client_index(c) == mp_client_host(c);
    match->can_start = rac4_mp_match_can_start();
    match->can_ready = 1;
    match->team_play = rac4_front_teams(mode, rules);
    match->teams = mode == MODE_CAPTURE_THE_FLAG || mode == MODE_CONQUEST ? 2 : MP_DISC_SLOTS;
    match->players = state->people_count;
    match->most = c->room.capacity > 0 ? c->room.capacity : MP_ROOM_LIMIT;
    match->countdown = rac4_mp_match_countdown();
    match->map = map;
    match->mode = mode;
    match->minutes = rules[RULE_MINUTES];

    const struct mp_member* host = mp_client_member(c, c->room.host);

    if (host != NULL) {
        rac4_front_copy(match->host_name, sizeof match->host_name, host->name);
    }

    rac4_front_copy(
        match->name, sizeof match->name, c->advert.name[0] != 0 ? c->advert.name : match->host_name
    );
    rac4_front_copy(match->map_name, sizeof match->map_name, rac4_front_map_name(map));
    rac4_front_copy(
        match->mode_name, sizeof match->mode_name, rac4_front_mode_name(mode, match->team_play)
    );
    rac4_front_say_rules(match->rules, sizeof match->rules, mode, rules);
    rac4_front_copy(state->goal, sizeof state->goal, openrac_say(rac4_front_goal(mode)));
    state->terms = g_terms;
    state->term_count = rac4_front_terms(g_terms, COUNT(g_terms), mode, rules);
    state->map_picture = map >= 0 ? RAC4_FRONT_MAP_PHOTO + map : 0;
}

/* ---- The results ---- */

static int fill_results(openrac_front_state* state) {
    static struct mp_results results;
    const int count = rac4_mp_results(&results);

    for (int n = 0; n < count && n < MP_DISC_SLOTS; n++) {
        const struct mp_result_player* p = &results.player[n];
        openrac_front_result* out = &g_results[n];

        *out = (openrac_front_result){.team = results.teams ? p->team : -1, .won = p->won};
        out->person = (openrac_front_person){.key = 1u + (uint64_t)p->slot,
                                             .slot = p->slot,
                                             .ping = -1,
                                             .platform = OPENRAC_FRONT_NO_CARD,
                                             .input = OPENRAC_FRONT_OTHER_PAD,
                                             .team = out->team,
                                             .volume = 100,
                                             .games = -1,
                                             .wins = -1,
                                             .flags = p->local ? OPENRAC_FRONT_SELF : 0};
        rac4_front_utf8(out->person.name, sizeof out->person.name, (const uint8_t*)p->name);

        const int cells[] = {
            p->score, p->kills, p->deaths,
            results.mode == MODE_KING_OF_THE_HILL ? p->seconds : p->captures, p->suicides
        };

        for (int k = 0; k < COUNT(cells); k++) {
            snprintf(out->cells[k], sizeof out->cells[k], "%d", cells[k]);
        }
    }

    state->results = g_results;
    state->result_count = count;
    state->result_heads[0] = openrac_say("SCORE");
    state->result_heads[1] = openrac_say("column|KILLS");
    state->result_heads[2] = openrac_say("column|DEATHS");
    state->result_heads[3] = openrac_say(
        results.mode == MODE_CONQUEST           ? "column|NODES"
        : results.mode == MODE_CAPTURE_THE_FLAG ? "column|FLAGS"
                                                : "column|TIME"
    );
    state->result_heads[4] = openrac_say("column|SUICIDES");

    const char* winner = results.teams && results.winning_team >= 0
                             ? rac4_front_team_name(results.winning_team)
                             : "";

    for (int n = 0; !results.teams && n < count && n < MP_DISC_SLOTS; n++) {
        winner = results.player[n].slot == results.winning_slot ? g_results[n].person.name : winner;
    }

    if (winner[0] == 0) {
        rac4_front_copy(state->result_title, sizeof state->result_title, openrac_say("DRAW"));
    } else {
        openrac_say_with(
            state->result_title,
            sizeof state->result_title,
            results.teams ? "{0} team wins" : "{0} wins",
            (const char* const[]){winner, NULL}
        );
    }

    return count;
}

/* ---- The chat, as the window keeps it for every game ---- */

static void fill_lines(openrac_front_state* state) {
    const int count = openrac_online.lines < LINES ? openrac_online.lines : LINES;

    state->can_chat = openrac_online.send != NULL;

    for (int n = 0; n < count; n++) {
        const struct openrac_chat_line* from = &openrac_online.history[n];
        openrac_front_line* out = &g_lines[n];

        *out = (openrac_front_line){.id = (uint64_t)from->time * LINES + (uint64_t)n,
                                    .kind = from->destination != 0 ? OPENRAC_FRONT_LINE_WHISPER
                                            : from->team >= 0      ? OPENRAC_FRONT_LINE_TEAM
                                            : from->sender == 0    ? OPENRAC_FRONT_LINE_SYSTEM
                                                                   : OPENRAC_FRONT_LINE_CHAT,
                                    .session = from->sender,
                                    .team = from->team};
        rac4_front_copy(out->name, sizeof out->name, from->name);
        rac4_front_copy(out->text, sizeof out->text, from->text);
    }

    state->lines = g_lines;
    state->line_count = count;

    for (int n = 0; n < COUNT(state->quick); n++) {
        state->quick[n] = openrac_online.quick[n];
    }
}

/* ---- All of it ---- */

static int stage_of(const struct mp_client* c) {
    if (c == NULL || c->phase != MP_READY) {
        /* A seat asked back keeps its room on show. */
        if (c == NULL || c->resume.until == 0) {
            return OPENRAC_FRONT_STAGE_MENU;
        }
    }
    if (rac4_mp_match_played(0)) {
        return OPENRAC_FRONT_STAGE_RESULTS;
    }

    switch (rac4_mp_match_phase()) {
        case MATCH_STAGING:
        case MATCH_STARTING:
            return OPENRAC_FRONT_STAGE_ROOM;
        case MATCH_PLAYING:
            return OPENRAC_FRONT_STAGE_LOADING;
        default:
            return OPENRAC_FRONT_STAGE_MENU;
    }
}

static void fill_link(openrac_front_state* state, const struct mp_client* c) {
    openrac_front_link* link = &state->link;

    link->ping = c->clock.known ? (int)c->clock.rtt : -1;
    link->loss = -1;
    link->udp = c->state.granted ? 1 : -1;
    link->secure = 1;
    link->games = c->game_count;

    for (int n = 0; n < state->server_count; n++) {
        const openrac_front_server* server = &state->servers[n];

        if ((server->flags & OPENRAC_FRONT_SERVER_HERE) != 0) {
            snprintf(link->server, sizeof link->server, "%s", server->name);
            snprintf(link->region, sizeof link->region, "%s", server->region);
            link->players = server->players;
        }
    }
}

void rac4_front_live(openrac_front_state* state) {
    const struct mp_client* c = rac4_mp_client();

    memset(state, 0, sizeof *state);
    state->me.team = state->match.my_team = -1;
    state->me.slot = -1;
    state->me.ping = -1;
    state->me.platform = OPENRAC_FRONT_NO_CARD;
    state->me.input = OPENRAC_FRONT_OTHER_PAD;
    state->me.flags = OPENRAC_FRONT_SELF | OPENRAC_FRONT_ONLINE_NOW;
    state->me.games = state->me.wins = state->losses = -1;
    state->match.countdown = -1;
    state->modes = rac4_front_modes(&state->mode_count);

    if (c != NULL) {
        rac4_front_copy(state->me.name, sizeof state->me.name, c->name);
    }

    openrac_front_fill_people(state, PEOPLE_MS);
    rac4_front_fill_servers(state, rac4_front_here());
    rac4_front_fill_filters(state);
    openrac_front_fill_settings(state);
    fill_lines(state);
    state->stage = stage_of(c);

    for (int n = 0; n < MP_SKINS; n++) {
        g_skins[n] = rac4_front_skin_name(n);
        g_skin_ids[n] = n;
    }

    state->skins = g_skins;
    state->skin_ids = g_skin_ids;
    state->skin_count = MP_SKINS;

    if (c != NULL && c->phase == MP_READY) {
        fill_games(state, c);
        fill_link(state, c);
    }
    if (state->stage == OPENRAC_FRONT_STAGE_ROOM || state->stage == OPENRAC_FRONT_STAGE_LOADING) {
        fill_room(state, c);
    }
    if (state->stage == OPENRAC_FRONT_STAGE_RESULTS && fill_results(state) == 0) {
        state->stage = OPENRAC_FRONT_STAGE_MENU;
    }
    if (openrac_front_screen() == OPENRAC_FRONT_CREATE) {
        rac4_front_fill_create(state);
    }

    rac4_front_fill_messages(state);
}
