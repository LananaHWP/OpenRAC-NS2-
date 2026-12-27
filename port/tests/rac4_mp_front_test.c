/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's online screens without the game: the rules a new game announces, the letters and the
 * filters, and what the screens show of a server's games, a staging room and its results. The client
 * and the game's settings object are written here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#if defined(_WIN32)
#include <direct.h>
#define make_dir(p) _mkdir(p)
#define drop_dir(p) _rmdir(p)
#else
#include <unistd.h>
#define make_dir(p) mkdir((p), 0755)
#define drop_dir(p) rmdir(p)
#endif

#include "../game/common/lib/mp_talk.h"
#include "../game/rac4-ntsc/host/coop_online.h"
#include "../game/rac4-ntsc/host/mp_front_live.h"
#include "../game/rac4-ntsc/host/mp_match.h"
#include "../game/rac4-ntsc/host/mp_net.h"
#include "../game/rac4-ntsc/host/mp_results.h"
#include "../game/rac4-ntsc/host/mp_wide.h"
#include "../game/rac4-ntsc/host/save_format.h"
#include "mpui/words.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/mp_hub.h"
#include "openrac/mp_server.h"
#include "openrac/mp_ui.h"
#include "openrac/net_wire.h"
#include "openrac/player_login.h"
#include "openrac/social.h"

static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "rac4 mp front check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)
#define SETTINGS_AT 0x00100000u
#define COUNT(a) ((int)(sizeof(a) / sizeof(a)[0]))

/* ---- What the files under test ask for ---- */

uint8_t* openrac_guest_base;
gaddr openrac_relocate_low, openrac_relocate_high;
struct openrac_online_session openrac_online;
int openrac_game_language = 1;
static struct mp_client client;
static int online, played, changed_slot, changed_team, changed_skin, changed_ready;
static enum mp_match_phase phase;
static struct mp_results results;
static openrac_social_profile profile;
static char asked_words[8192]; /* the last room asked for: its packet's bytes after the opcode */
static size_t asked_size;
static struct mp_advert asked_advert;
static int plain_create;

gaddr openrac_relocate_data(gaddr address) {
    return address;
}

gaddr openrac_relocate_level_data(int from, gaddr address) {
    (void)from;
    return address;
}

gaddr openrac_guest_static(uint32_t size) {
    static gaddr next = 0x01000000u;
    const gaddr at = next;

    next += (size + 15) & ~15u;
    return at;
}

uint32_t rac4_program_loads(void) {
    return 1;
}

/* The player whose menu is open: the first one here. */
int func_00505B20(void);
int func_00505B20(void) {
    return 0;
}

struct mp_client* rac4_mp_client(void) {
    return online ? &client : NULL;
}

int rac4_mp_open(const char* address, const char* name, int locals) {
    (void)address, (void)name, (void)locals;
    online = 1;
    return 1;
}

void rac4_mp_close(void) {
    online = 0;
}

void rac4_mp_pump(void) {}

int rac4_mp_ended(void) {
    return 0;
}

void rac4_mp_rules(int (*rules)(void* user, const char* key, const char* policy), void* user) {
    (void)rules, (void)user;
}

enum mp_match_phase rac4_mp_match_phase(void) {
    return phase;
}

int rac4_mp_match_trouble(void) {
    return 0;
}

int rac4_mp_match_reason(void) {
    return 0;
}

int rac4_mp_match_countdown(void) {
    return -1;
}

int rac4_mp_match_played(int seen) {
    const int before = played;

    played = seen ? 0 : played;
    return before;
}

int rac4_mp_match_can_start(void) {
    return 1;
}

int rac4_mp_match_start(void) {
    return 1;
}

void rac4_mp_match_leave(void) {
    phase = MATCH_NONE;
}

void rac4_mp_match_rules(int mode, uint8_t rules[0x58]) {
    memset(rules, 0, 0x58);
    rules[RULE_MINUTES] = (uint8_t)(10 + mode);
}

int rac4_mp_match_change(int slot, int team, int skin, int ready) {
    changed_slot = slot;
    changed_team = team;
    changed_skin = skin;
    changed_ready = ready;
    return 1;
}

int rac4_mp_match_create(const struct mp_advert* game, const struct mp_match_player* player) {
    (void)player;
    asked_advert = *game;
    plain_create++;
    return 1;
}

int rac4_mp_match_create2(
    const struct mp_advert* game, const struct mp_match_player* player, const uint8_t* rest, size_t size
) {
    (void)player;
    asked_advert = *game;
    memcpy(asked_words, rest, size);
    asked_size = size;
    return 1;
}

int rac4_mp_match_join(const char* code, const struct mp_match_player* player) {
    (void)player;
    asked_size = (size_t)snprintf(asked_words, sizeof asked_words, "%s", code);
    return 1;
}

int rac4_mp_match_join2(const struct mp_match_player* player, const uint8_t* rest, size_t size) {
    (void)player;
    memcpy(asked_words, rest, size);
    asked_size = size;
    return 1;
}

int rac4_mp_results(struct mp_results* out) {
    *out = results;
    return results.count;
}

int mp_client_index(const struct mp_client* c) {
    return c->session == c->room.host ? 0 : 1;
}

int mp_client_host(const struct mp_client* c) {
    (void)c;
    return 0;
}

const struct mp_member* mp_client_member(const struct mp_client* c, int32_t session) {
    return session == c->room.member[0].session ? &c->room.member[0] : &c->room.member[1];
}

const struct mp_member* mp_client_member_at(const struct mp_client* c, int at) {
    return at >= 0 && at < c->room.count ? &c->room.member[at] : NULL;
}

int mp_client_list(struct mp_client* c) {
    (void)c;
    return 1;
}

/* The part the link registers, and what goes out through it. */
static struct rac4_mp_part part;
static int sent_packet, invited;
static uint8_t sent[1024];
static size_t sent_size;

int rac4_mp_part(const struct rac4_mp_part* p) {
    part = *p;
    return 1;
}

int mp_client_packet(struct mp_client* c, int packet, const uint8_t* body, size_t size) {
    (void)c;
    sent_packet = packet;
    sent_size = size;
    memcpy(sent, body, size);
    return 1;
}

int mp_client_list2(struct mp_client* c, const uint8_t* rest, size_t size) {
    (void)c;
    memcpy(asked_words, rest, size);
    asked_size = size;
    return 1;
}

int rac4_mp_match_invited(const struct mp_match_player* player) {
    (void)player;
    return ++invited;
}

/* The advert's own bytes: here the mode and the level alone. */
int mp_advert_read(struct mp_advert* a, const uint8_t* bytes, size_t size) {
    memset(a, 0, sizeof *a);

    if (size != 2) {
        return 0;
    }

    a->mode = bytes[0];
    a->level = bytes[1];
    return 1;
}

void rac4_mp_report_start(openrac_net_reader body) {
    (void)body;
}

int openrac_transport_secure(const openrac_transport* stream) {
    return stream != NULL;
}

/* The hub's part: one server listed. */
static openrac_hub_server hub_server =
    {.id = 1, .host = "play.example.org", .port = 7770, .games = 2, .capacity = 100, .players = 7,
     .name = "Play", .region = "Europe"};

int openrac_hub_open(const char* address, const char* name, const openrac_hub_game* game) {
    (void)address, (void)name, (void)game;
    return 1;
}

void openrac_hub_close(void) {}
void openrac_hub_tick(void) {}

enum openrac_hub_state openrac_hub_state(void) {
    return OPENRAC_HUB_READY;
}

int openrac_hub_waits(void) {
    return 0;
}

int32_t openrac_hub_account(void) {
    return 0;
}

const openrac_hub_server* openrac_hub_servers(int* count) {
    *count = 1;
    return &hub_server;
}

void openrac_hub_result(openrac_net_reader r) {
    (void)r;
}

openrac_ladder_source openrac_hub_ladder(void) {
    return (openrac_ladder_source){0};
}

/* The chat's part. */
static mp_room_list rooms = {.count = 2, .selected = 1, .rows = {{"Lobby", 3}, {"Clans", 1}}};
static struct openrac_chat_member talker =
    {.session = 9, .name = "Bob #0A1B", .card = {.visibility = 2, .platform = 1, .version = "1.0"}};
static char whispered[64];

const mp_room_list* mp_rooms(void) {
    return &rooms;
}

int mp_room_join(int index) {
    rooms.selected = index;
    return 1;
}

const struct openrac_chat_member* mp_room_players(int* count) {
    *count = 1;
    return &talker;
}

const struct openrac_chat_line* mp_room_lines(int* count) {
    static const struct openrac_chat_line LINE =
        {.time = 5, .sender = 9, .team = -1, .name = "Bob #0A1B", .text = "hello"};

    *count = 1;
    return &LINE;
}

const struct openrac_chat_line* mp_whispers(int* count) {
    static const struct openrac_chat_line LINE =
        {.time = 6, .sender = 5, .destination = 9, .team = -1, .name = "Ann", .text = "psst"};

    *count = 1;
    return &LINE;
}

void mp_room_talk(int held) {
    (void)held;
}

int mp_whisper(int32_t session, const char* text) {
    snprintf(whispered, sizeof whispered, "%d %s", (int)session, text);
    return 1;
}

void rac4_front_tab_open(void) {}

int openrac_front_describe(const char* json, size_t size) {
    (void)json, (void)size;
    return 1;
}

openrac_mp_ui* openrac_mp_ui_create(void) {
    return NULL;
}

void openrac_mp_ui_destroy(openrac_mp_ui* ui) {
    (void)ui;
}

int openrac_mp_ui_describe(openrac_mp_ui* ui, const char* json, size_t size) {
    (void)ui, (void)json, (void)size;
    return 0;
}

const char* openrac_mp_ui_text(openrac_mp_ui* ui, int n) {
    (void)ui, (void)n;
    return NULL;
}

int openrac_mp_ui_max_players(openrac_mp_ui* ui, int most) {
    (void)ui;
    return most;
}

int openrac_player_result(const uint8_t* data, size_t size) {
    (void)data, (void)size;
    return 1;
}

int openrac_player_social(const char* command, char* answer, size_t capacity) {
    (void)command, (void)answer, (void)capacity;
    return 0;
}

int openrac_game_player_input(int port, char* name, int size) {
    (void)port, (void)name, (void)size;
    return 1;
}

void openrac_social_reset_peers(void) {}

void openrac_social_bind(int32_t session, const char* key) {
    (void)session, (void)key;
}

const char* openrac_social_key(int32_t session) {
    (void)session;
    return "";
}

const openrac_social_voice* openrac_social_settings(const char* key) {
    (void)key;
    return NULL;
}

int openrac_social_set_voice(const char* key, int volume, int muted) {
    (void)key, (void)volume, (void)muted;
    return 1;
}

int mp_client_kick(struct mp_client* c, int at) {
    (void)c;
    changed_slot = 100 + at;
    return 1;
}

void rac4_front_close(void) {}

/* A text says its number, so that a test sees which one is shown. */
void rac4_front_text(char* out, size_t size, int id) {
    snprintf(out, size, "T%04X", id);
}

static int options[64];
static const char* option_keys[64];

static int* option(const char* key) {
    for (int n = 0; n < 64; n++) {
        if (option_keys[n] == NULL || strcmp(option_keys[n], key) == 0) {
            option_keys[n] = option_keys[n] != NULL ? option_keys[n] : strdup(key);
            return &options[n];
        }
    }

    return NULL;
}

int openrac_game_option(const char* key, int fallback) {
    const int* value = option(key);

    return value != NULL && *value != 0 ? *value - 1 : fallback;
}

void openrac_game_set_option(const char* key, int value) {
    *option(key) = value + 1;
}

const char* openrac_game_quick_phrase(int id, const char* text) {
    (void)id, (void)text;
    return "";
}

void openrac_game_note(const char* message) {
    (void)message;
}

void openrac_game_warn(const char* message) {
    (void)message;
}

const char* openrac_env_string(const char* name) {
    /* The room's messages are checked one by one here: no direct links beside them. A join code's
     * room asks no router and no STUN server. */
    return strcmp(name, "OPENRAC_RAC4_COOP_DIRECT") == 0 || strcmp(name, "OPENRAC_RAC4_COOP_STUN") == 0
                   || strcmp(name, "OPENRAC_RAC4_COOP_UPNP") == 0
               ? "off"
               : NULL;
}

const char* openrac_game_coop_relay(void) {
    return "";
}

/* No movie plays here (game/common/program/movie.cpp). */
void (*openrac_movie_blank_hook)(void) = NULL;
void (*openrac_movie_start_hook)(void) = NULL;

void rac4_mp_log(const char* format, ...) {
    (void)format;
}

int openrac_data_file_read(const char* name, char* out, size_t size) {
    (void)name, (void)size;
    out[0] = 0;
    return 0;
}

int openrac_data_file_write(const char* name, const char* text) {
    (void)name, (void)text;
    return 1;
}

static int on_screen = OPENRAC_FRONT_FIND;

int openrac_front_screen(void) {
    return on_screen;
}

void openrac_front_open(int screen) {
    (void)screen;
}

/* No server is asked anything. */
#include "../game/common/lib/mp_status.h"
mp_status_job* mp_status_ask(const char* host, int port, const char* key, int version) {
    (void)host, (void)port, (void)key, (void)version;
    return NULL;
}

int mp_status_done(mp_status_job* job) {
    (void)job;
    return 1;
}

void mp_status_drop(mp_status_job* job) {
    (void)job;
}

int openrac_transport_hash(const void* data, size_t size, char out[65]) {
    (void)data, (void)size;
    out[0] = 0;
    return 0;
}

/* The launcher's part. */
static char social_said[300];

#define SOCIAL(name)                                                                               \
    int openrac_social_##name(const char* value) {                                                 \
        snprintf(social_said, sizeof social_said, #name " %s", value);                             \
        return 1;                                                                                  \
    }
SOCIAL(add)
SOCIAL(accept)
SOCIAL(decline)
SOCIAL(remove)
SOCIAL(block)
SOCIAL(unblock)
SOCIAL(open)
SOCIAL(clan_invite)
SOCIAL(clan_withdraw)
SOCIAL(clan_remove)
SOCIAL(clan_promote)
SOCIAL(favourite)
SOCIAL(unfavourite)
SOCIAL(recent)

int openrac_social_invite(const char* key, const char* location) {
    snprintf(social_said, sizeof social_said, "invite %.4s %s", key, location);
    return 1;
}

int openrac_social_clan_create(const char* name, const char* tag) {
    snprintf(social_said, sizeof social_said, "create %s [%s]", name, tag);
    return 1;
}

int openrac_social_clan_leave(void) {
    return 1;
}

int openrac_social_clan_disband(void) {
    return 1;
}

int openrac_social_clan_message(const char* text, uint32_t id) {
    (void)text, (void)id;
    return 1;
}

int openrac_social_invisible(int on) {
    (void)on;
    return 1;
}

int openrac_social_refresh(void) {
    return 1;
}

const openrac_social_profile* openrac_social_read(void) {
    return &profile;
}

int openrac_social_blocked(const char* key) {
    (void)key;
    return 0;
}

/* ---- The tests ---- */

static uint8_t packet[2048];
static size_t packet_size;

static void p_u8(int v) {
    openrac_net_put_u8(packet, &packet_size, v);
}

static void p_i32(int32_t v) {
    openrac_net_put_i32(packet, &packet_size, v);
}

static void p_text(const char* v) {
    openrac_net_put_text(packet, &packet_size, v);
}

/* Hands the packet made to the part, as mp_net.c does. */
static void arrive(int kind) {
    part.packet(part.user, kind, (openrac_net_reader){packet, packet_size});
    packet_size = 0;
}

static openrac_front_state state;

static void give(int kind, int id, int value, uint64_t key, const char* text) {
    openrac_front_command command = {.kind = kind, .id = id, .value = value, .key = key};

    snprintf(command.text, sizeof command.text, "%s", text);
    rac4_front_command(&command);
}

static void test_letters(void) {
    char out[32];
    const uint8_t bytes[] = {'a', 0x10, 'b', 0};

    CHECK(rac4_front_glyph('A') == 'A');
    CHECK(rac4_front_glyph(0x4E00) == 0);
    /* An icon of the disc's texts is no letter. */
    rac4_front_utf8(out, sizeof out, bytes);
    CHECK(strcmp(out, "ab") == 0);
    /* Every high-bit lead byte owns the next byte. Unsupported glyphs must not
     * turn into ASCII or consume the lead byte of the next letter. */
    const uint8_t mixed[] = {8, 'a', 0x81, 'X', 0x82, 0x80, 0x80, 0x31, 0x13, 'b', 0};
    rac4_front_utf8(out, sizeof out, mixed);
    CHECK(strcmp(out, "a\xC3\xA9" "b") == 0);
    /* If the accent won't fit, even a shorter letter after it is past the cut. */
    const uint8_t accented[] = {'a', 0x80, 0x31, 'b', 0};
    rac4_front_utf8(out, 3, accented);
    CHECK(strcmp(out, "a") == 0);
    rac4_front_utf8(out, 4, accented);
    CHECK(strcmp(out, "a\xC3\xA9") == 0);
    /* No letter is cut in half. */
    rac4_front_copy(out, 3, "a\xC3\xA9\xC3\xA9");
    CHECK(strcmp(out, "a") == 0 || strcmp(out, "a\xC3\xA9") == 0);
}

/* Without a policy the plain packet goes, and a password never makes an open game. */
static void test_create(void) {
    memset(&client, 0, sizeof client);
    online = 1;
    client.phase = MP_READY;
    give(OPENRAC_FRONT_DO_CREATE_GAME, 0, 0, 0, "");
    CHECK(plain_create == 1);
    CHECK(asked_advert.mode == MODE_CONQUEST && rac4_front_map_of(asked_advert.level) >= 0);
    CHECK(asked_advert.capacity > 1 && asked_advert.capacity <= MP_ROOM_LIMIT);
    /* The disc's first bolt limit is 70, kept in tens. */
    CHECK(asked_advert.rules[RULE_BOLTS] == 7);
    CHECK(asked_advert.rules[RULE_VEHICLES_ON] == 1);
    /* All eight weapons, with those the game always has. */
    CHECK((asked_advert.rules[RULE_WEAPONS] & 0xFC) == 0xFC);
    CHECK((asked_advert.rules[RULE_WEAPONS + 1] & 0x81) == 0x81);

    client.offer = OFFER_FILTERS;
    asked_size = 0;
    give(OPENRAC_FRONT_DO_CREATE_GAME, 0, 0, 0, "");
    CHECK(plain_create == 1 && asked_size > 20);

    /* policy 1, the family, one player, the room's size, then its title */
    const uint8_t* at = (const uint8_t*)asked_words;

    CHECK(at[0] == 1 && at[1] == 0 && at[2] == strlen(MP_FAMILY));
    CHECK(memcmp(at + 3, MP_FAMILY, strlen(MP_FAMILY)) == 0);
    CHECK(at[3 + strlen(MP_FAMILY)] == 1);
    CHECK(at[4 + strlen(MP_FAMILY)] == asked_advert.capacity);
}

static void test_games(void) {
    memset(&client, 0, sizeof client);
    online = 1;
    phase = MATCH_NONE;
    client.phase = MP_READY;
    client.game_count = 3;

    for (int n = 0; n < 3; n++) {
        struct mp_game* game = &client.games[n];

        snprintf(game->code, sizeof game->code, "CODE0%d", n);
        snprintf(game->host, sizeof game->host, "Host%d", n);
        game->players = n + 1;
        game->capacity = 10;
        game->advert.level = 42;
        game->advert.mode = MODE_DEATHMATCH;
    }

    client.games[1].advert.started = 1;
    client.games[2].advert.level = 43; /* no map of the disc */
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_MENU && state.game_count == 2);
    CHECK(strcmp(state.games[0].name, "Host0") == 0);
    CHECK(state.games[0].flags == 0);
    CHECK((state.games[1].flags & OPENRAC_FRONT_GAME_STARTED) != 0 && state.games[1].reason[0] != 0);
    CHECK(state.mode_count == MP_MODES && state.map_picture == RAC4_FRONT_MAP_PHOTO + 1);

    give(OPENRAC_FRONT_DO_JOIN_GAME, 0, 0, state.games[0].key, "");
    CHECK(strcmp(asked_words, "CODE00") == 0);
}

/* A list with the rooms' rules: a locked one, and one this player's device may not enter. */
static void test_listed(void) {
    memset(&client, 0, sizeof client);
    client.phase = MP_READY;
    client.session = 5;
    client.offer = OFFER_FILTERS | OFFER_INVITES | OFFER_ROOMS;
    client.admin = 1;
    rac4_front_link_opening();
    CHECK((part.extensions & (EXT_ADMIN | EXT_RESULTS)) == (EXT_ADMIN | EXT_RESULTS));
    rac4_front_live(&state);
    CHECK(state.game_count == 0);

    p_u8(PARTY_LIST2), p_u8(1), p_u8(2);

    for (int n = 0; n < 2; n++) {
        p_text(n ? "ROOM02" : "ROOM01"), p_text("Host"), p_u8(3), p_u8(8), p_text("");
        p_u8(0), p_u8(2), p_u8(MODE_CONQUEST), p_u8(42);
        p_i32(77), p_u8(n ? OPENRAC_LISTING_VOICE : OPENRAC_LISTING_LOCKED), p_u8(0), p_u8(0);
        p_u8(31), p_u8(n ? 16 : 63), p_u8(0), p_u8(40), p_u8(0), p_u8(65), p_text("");
        p_u8(1), p_u8(4), p_u8(0), p_u8(0), p_u8(n ? 1 : 0), p_u8(0), p_u8(n ? 3 : 0);
    }

    arrive(PACKET_PARTY);
    rac4_front_live(&state);
    CHECK(state.game_count == 2 && !state.searching);
    CHECK(state.games[0].flags == OPENRAC_FRONT_GAME_LOCKED && state.games[0].ping == 65);
    CHECK(
        state.games[1].flags
        == (OPENRAC_FRONT_GAME_VOICE | OPENRAC_FRONT_GAME_KEYS | OPENRAC_FRONT_GAME_REFUSED)
    );
    CHECK(strcmp(state.games[1].reason, "Switch input devices.") == 0);

    /* The rooms of the lobby, who is there, and what was said. */
    CHECK(state.room_count == 2 && state.rooms[1].here && state.people_count == 1);
    CHECK(strcmp(state.people[0].name, "Bob") == 0 && strcmp(state.people[0].tag, "0A1B") == 0);
    CHECK(state.people[0].platform == OPENRAC_FRONT_LINUX);
    CHECK(state.line_count == 2 && state.lines[1].kind == OPENRAC_FRONT_LINE_WHISPER_SENT);
    CHECK(strcmp(state.lines[1].name, "Bob") == 0);
    give(OPENRAC_FRONT_DO_WHISPER, 0, 0, state.people[0].key, "hi there");
    CHECK(strcmp(whispered, "9 hi there") == 0);
    give(OPENRAC_FRONT_DO_ROOM, 0, 0, 0, "");
    CHECK(rooms.selected == 0);

    /* An invitation: the server lets this console in without the room's code. */
    p_u8(0), p_i32(0), p_i32(900), p_u8(30), p_i32(9), p_text("Bob"), p_i32(0), p_i32(0);
    p_u8(3), p_u8(8), p_u8(0), p_u8(2), p_u8(MODE_CONQUEST), p_u8(42);
    arrive(PACKET_INVITE);
    rac4_front_live(&state);
    CHECK(state.invitation.id != 0 && strcmp(state.invitation.from, "Bob") == 0);
    CHECK(strstr(state.invitation.text, "3/8") != NULL);
    give(OPENRAC_FRONT_DO_ANSWER_INVITE, (int)state.invitation.id, 1, 0, "");
    CHECK(invited == 1 && sent_packet == PACKET_INVITE && sent[0] == 1 && sent_size == 10);

    /* A server's notice with something to choose. */
    rac4_front_live(&state);
    give(OPENRAC_FRONT_DO_CANCEL, 0, 0, 0, "");
}

static void test_full_room(void) {
    memset(&client, 0, sizeof client);
    client.phase = MP_READY;
    client.session = client.room.host = 100;
    client.room.in = 1;
    phase = MATCH_STAGING;
    GREF(gaddr, NET_SETTINGS) = SETTINGS_AT;
    memset(G(SETTINGS_AT), 0, GAME_SETTINGS_BYTES);
    GREF(uint8_t, SETTINGS_AT + SETTINGS_LEVEL) = 44;
    GREF(uint8_t, SETTINGS_AT + SETTINGS_MODE) = MODE_CAPTURE_THE_FLAG;
    const int widths[] = {11, 17, 24};
    for (int k = 0; k < COUNT(widths); k++) {
        const int width = widths[k];
        client.room.count = client.room.capacity = width;
        mp_wide_open(width);
        for (int i = 0; i < width; i++) {
            client.room.member[i] = (struct mp_member){.session = 100 + i, .client = i};
            snprintf(G(mp_wide_at(WIDE_GS_NAMES, i)), 16, "Pilot%d", i + 1);
            snprintf(G(mp_wide_at(WIDE_GS_CLANS, i)), 8, "C%d", i + 1);
            GREF(uint8_t, mp_wide_at(WIDE_GS_CLIENTS, i)) = (uint8_t)i;
            GREF(uint8_t, mp_wide_at(WIDE_GS_TEAMS, i)) = i % 2;
            GREF(uint8_t, mp_wide_at(WIDE_GS_STATES, i)) = SLOT_READY;
        }
        rac4_front_live(&state);
        CHECK(state.people_count == width && state.match.ready == width);
        for (int i = 0; i < width; i++) {
            const openrac_front_person* p = &state.people[i];
            CHECK(p->slot == i && p->team == i % 2 && p->session == 100 + i);
            CHECK(!strcmp(p->name, G(mp_wide_at(WIDE_GS_NAMES, i))));
            CHECK(!strcmp(p->clan, G(mp_wide_at(WIDE_GS_CLANS, i))));
        }
    }
    mp_wide_open(0);
}

static void test_room(void) {
    uint8_t* s = openrac_guest_base + SETTINGS_AT;

    memset(&client, 0, sizeof client);
    client.phase = MP_READY;
    client.features = FEATURE_KICK;
    client.session = client.room.host = 5;
    client.room.in = 1;
    client.room.count = 2;
    client.room.capacity = 10;
    client.room.member[0] = (struct mp_member){.session = 5, .name = "Ann"};
    client.room.member[1] = (struct mp_member){.session = 6, .name = "Bob", .client = 1};
    phase = MATCH_STAGING;
    GREF(uint32_t, NET_SETTINGS) = SETTINGS_AT;
    memset(s, 0, GAME_SETTINGS_BYTES);
    memset(s + SETTINGS_CLIENTS, 0xFF, MP_DISC_SLOTS);
    memcpy(s + SETTINGS_NAMES, "Ann", 4);
    memcpy(s + SETTINGS_NAMES + 16, "Ann(2)", 7);
    memcpy(s + SETTINGS_NAMES + 32, "Bob", 4);
    s[SETTINGS_CLIENTS] = s[SETTINGS_CLIENTS + 1] = 0;
    s[SETTINGS_CLIENTS + 2] = 1;
    s[SETTINGS_TEAMS + 2] = 1;
    s[SETTINGS_SKINS + 2] = 3;
    s[SETTINGS_STATES + 2] = SLOT_READY;
    s[SETTINGS_LEVEL] = 44;
    s[SETTINGS_MODE] = MODE_CAPTURE_THE_FLAG;

    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_ROOM && state.people_count == 3);
    CHECK(state.match.host && state.match.map == 2 && state.match.teams == 2);
    CHECK(state.match.team_play && state.match.ready == 1);
    CHECK((state.people[0].flags & OPENRAC_FRONT_HOST) != 0);
    CHECK((state.people[1].flags & OPENRAC_FRONT_SECOND_SEAT) != 0);
    CHECK((state.people[1].flags & OPENRAC_FRONT_HOST) == 0);
    CHECK((state.people[2].flags & OPENRAC_FRONT_READY) != 0 && state.people[2].team == 1);
    CHECK(state.people[2].powers == OPENRAC_FRONT_POWER_KICK && state.people[0].powers == 0);
    CHECK(state.people[0].key != state.people[1].key && state.weapon_count == RAC4_WEAPONS);

    /* A guest has no advert: the rules are those the host sent, the title is the list's. */
    client.room.host = 6;
    snprintf(client.room.code, sizeof client.room.code, "ROOM01");
    client.game_count = 1;
    snprintf(client.games[0].code, sizeof client.games[0].code, "ROOM01");
    snprintf(client.games[0].advert.name, sizeof client.games[0].advert.name, "Friday");
    GREF(uint32_t, NET_RULES) = SETTINGS_AT + 0x400;
    memset(openrac_guest_base + SETTINGS_AT + 0x400, 0, RULE_BYTES);
    openrac_guest_base[SETTINGS_AT + 0x400 + RULE_MINUTES] = 15;
    rac4_front_live(&state);
    CHECK(state.match.minutes == 15 && strcmp(state.match.name, "Friday") == 0);
    client.game_count = 0;
    rac4_front_live(&state);
    CHECK(strcmp(state.match.name, "Friday") == 0);
    client.room.host = 5;
    GREF(uint32_t, NET_RULES) = 0;

    /* The second player of this console changes the skin alone. */
    give(OPENRAC_FRONT_DO_SKIN, 1, 7, 0, "");
    CHECK(changed_slot == 1 && changed_skin == 7 && changed_team == 0 && changed_ready == 0);
    give(OPENRAC_FRONT_DO_ADMIN, OPENRAC_FRONT_POWER_KICK, 0, state.people[2].key, "");
    CHECK(changed_slot == 101);
}

/* The talk button's question while voice chat is off, and what its YES does. */
static void test_voice(void) {
    online = 1;
    client.phase = MP_READY;
    openrac_game_set_option("game_voice", 0);
    openrac_online.session = 7;
    openrac_online.count = 1;
    openrac_online.members[0].session = 7;
    openrac_online.members[0].voice = 1; /* the server does not let him */
    rac4_front_live(&state);
    CHECK(!state.can_talk && !state.voice_off);
    openrac_online.members[0].voice = 2;
    rac4_front_live(&state);
    CHECK(!state.can_talk && state.voice_off);
    give(OPENRAC_FRONT_DO_VOICE_ON, 0, 0, 0, "");
    CHECK(openrac_game_option("game_voice", 0) && openrac_game_option("game_voice_push", 0));
    openrac_online.members[0].speaking = 1;
    rac4_front_live(&state);
    CHECK(state.can_talk && !state.voice_off && state.talking);

    /* The button is held in a room too, not in the server's chat rooms alone. */
    openrac_online.voice.lobby = 0;
    give(OPENRAC_FRONT_DO_TALK, 0, 1, 0, "");
    CHECK(openrac_online.voice.push);
    give(OPENRAC_FRONT_DO_TALK, 0, 0, 0, "");
    CHECK(!openrac_online.voice.push);
    memset(&openrac_online.members[0], 0, sizeof openrac_online.members[0]);
    openrac_online.session = openrac_online.count = 0;
    openrac_game_set_option("game_voice", 0);
}

static void test_results(void) {
    results = (struct mp_results){.mode = MODE_CONQUEST, .teams = 1, .winning_team = 1, .winning_slot = -1, .count = 2};
    results.player[0] = (struct mp_result_player){.slot = 2, .team = 1, .won = 1, .kills = 9, .name = "Bob"};
    results.player[1] = (struct mp_result_player){.slot = 0, .local = 1, .name = "Ann"};
    GREF(int32_t, OPENRAC_DATA(0x0021DA78u)) = 42;
    played = 1;
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_RESULTS && state.result_count == 2);
    CHECK(strcmp(state.result_title, "Red team wins") == 0);
    CHECK(strcmp(state.results[0].cells[1], "9") == 0);
    CHECK((state.results[1].person.flags & OPENRAC_FRONT_SELF) != 0);
    CHECK(state.match.team_play && state.match.map == 1 && state.match.mode == MODE_CONQUEST);
    CHECK(state.match.map_name[0] != 0 && state.match.mode_name[0] != 0);
    CHECK(strcmp(state.result_heads[4], "NODES") == 0);

    /* The same map for two views, and a time where the mode has one. */
    GREF(int32_t, OPENRAC_DATA(0x0021DA78u)) = 62;
    results.mode = MODE_JUGGERNAUT;
    results.player[0].seconds = 75;
    rac4_front_live(&state);
    CHECK(state.match.map == 1 && strcmp(state.results[0].cells[4], "1:15") == 0);
    results.mode = MODE_CONQUEST;

    /* A player who won is named before his team, as on the disc's screen. */
    results.winning_slot = 2;
    rac4_front_live(&state);
    CHECK(strcmp(state.result_title, "Bob wins") == 0);
    results.mode = MODE_DEATHMATCH;
    results.teams = 0;
    GREF(uint8_t, mp_wide_at(WIDE_GS_SKINS, 2)) = 3;
    results.winning_team = -1;
    results.winning_slot = 0;
    rac4_front_live(&state);
    CHECK(strcmp(state.result_title, "Ann wins") == 0 && state.results[0].team == -1);
    CHECK(state.result_heads[3] != NULL && state.result_heads[4] == NULL);
    /* Without teams a player still has his colour and skin, for his picture. */
    CHECK(state.results[0].person.team == 1 && state.results[0].person.skin == 3);

    /* He has left since; then nobody won, in a draw or a match that ended early. */
    results.winning_slot = 5;
    rac4_front_live(&state);
    CHECK(state.result_title[0] == 0);
    results.winning_slot = -1;
    rac4_front_live(&state);
    CHECK(strcmp(state.result_title, "DRAW") == 0);
    results.teams = 1;
    rac4_front_live(&state);
    CHECK(strcmp(state.result_title, "DRAW") == 0);

    /* PLAY AGAIN goes back to the room. */
    give(OPENRAC_FRONT_DO_READY, 0, 0, 0, "");
    CHECK(!played && !rac4_front_has_results());
    rac4_front_live(&state);
    CHECK(state.stage != OPENRAC_FRONT_STAGE_RESULTS);

    /* They come up over a cut link too, and a match without any does not hold him up. */
    played = 1;
    client.phase = MP_CLOSED;
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_RESULTS && state.result_count == 2);
    client.phase = MP_READY;
    CHECK(rac4_front_has_results());
    results.count = 0;
    CHECK(!rac4_front_has_results());
    rac4_front_live(&state);
    CHECK(state.stage != OPENRAC_FRONT_STAGE_RESULTS && !played);
    results.count = 2;
    played = 1;
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_RESULTS);
    give(OPENRAC_FRONT_DO_LEAVE_GAME, 0, 0, 0, "");
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_MENU);
}

static void test_servers(void) {
    char host[254], address[262];

    CHECK(rac4_front_split(" Play.Example.org ", host) == 7770);
    CHECK(strcmp(host, "play.example.org") == 0);
    CHECK(rac4_front_split("[2001:db8::1]:99", host) == 99);
    CHECK(rac4_front_split("bad host/name", host) == 0 || strchr(host, '/') == NULL);
    CHECK(rac4_front_split("x:70000", host) == 0);
    rac4_front_first_server(address);
    CHECK(strcmp(address, "play.example.org:7770") == 0);
    CHECK(rac4_front_add_server("other.example.org:1234", address));
    rac4_front_live(&state);
    CHECK(state.server_count == 2);
    CHECK((state.servers[1].flags & OPENRAC_FRONT_SERVER_OWN) != 0);
    CHECK((state.servers[0].flags & OPENRAC_FRONT_SERVER_OFFICIAL) != 0);
    CHECK(state.servers[0].players == 7 && strcmp(state.servers[0].region, "Europe") == 0);
    rac4_front_server_address(state.servers[1].key, address);
    CHECK(strcmp(address, "other.example.org:1234") == 0);
    rac4_front_remove_server(state.servers[1].key);
    rac4_front_live(&state);
    CHECK(state.server_count == 1);
}

static void fill_key(char out[65], char c) {
    memset(out, c, 64);
    out[64] = 0;
}

static void test_people(void) {
    memset(&profile, 0, sizeof profile);
    fill_key(profile.key, 'a');
    snprintf(profile.name, sizeof profile.name, "Ann");
    profile.now = 1000000;
    profile.friend_count = 1;
    fill_key(profile.friends[0].player.key, 'b');
    snprintf(profile.friends[0].player.name, 17, "Bob");
    profile.friends[0].online = profile.friends[0].joinable = 1;
    snprintf(profile.friends[0].server, 261, "play.example.org:7770 ABCDEF");
    profile.inbox_count = 2;
    profile.inbox[0].kind = OPENRAC_SOCIAL_FRIEND;
    fill_key(profile.inbox[0].id, '1');
    fill_key(profile.inbox[0].from.key, 'c');
    profile.inbox[1].kind = OPENRAC_SOCIAL_CLAN;
    fill_key(profile.inbox[1].id, '2');
    snprintf(profile.inbox[1].target, 261, "Q Force");
    snprintf(profile.clan.name, 17, "Galaxy");
    fill_key(profile.clan.leader, 'a');

    rac4_front_live(&state);
    CHECK(state.social && strcmp(state.me.name, "Ann") == 0 && state.clan_leader);
    CHECK(state.friend_count == 2);
    CHECK((state.friends[0].flags & OPENRAC_FRONT_REQUESTED) != 0);
    CHECK((state.friends[1].flags & OPENRAC_FRONT_JOINABLE) != 0);
    CHECK(state.invitation.clan && strcmp(state.invitation.text, "Q Force") == 0);

    give(OPENRAC_FRONT_DO_ANSWER_FRIEND, 0, 1, state.friends[0].key, "");
    CHECK(strncmp(social_said, "accept 1111", 11) == 0);
    give(OPENRAC_FRONT_DO_CLAN, OPENRAC_FRONT_CLAN_CREATE, 0, 0, "Star Fleet");
    CHECK(strcmp(social_said, "create Star Fleet [SF]") == 0);
    give(OPENRAC_FRONT_DO_ANSWER_INVITE, (int)state.invitation.id, 1, 0, "");
    CHECK(strncmp(social_said, "accept 2222", 11) == 0);

    snprintf(client.room.code, sizeof client.room.code, "QWERTY");
    client.room.in = 1;
    give(OPENRAC_FRONT_DO_CONNECT, 0, 0, state.servers[0].key, "");
    give(OPENRAC_FRONT_DO_INVITE, 0, 0, state.friends[1].key, "");
    CHECK(strcmp(social_said, "invite bbbb play.example.org:7770 QWERTY") == 0);
}

/* ---- The campaign with others ---- */

static const struct rac4_mp_campaign* campaign;
static struct mp_coop_advert asked_campaign;
static uint8_t coop_said[16];
static struct rac4_coop_plan begun;
static int begins, begin_works = 1, campaign_end, coop_loading, host_started = -1;

void rac4_mp_campaign(const struct rac4_mp_campaign* c) {
    campaign = c;
}

void rac4_skin_close(void) {}

void rac4_front_want_coop(void) {}

void mp_client_pump(struct mp_client* c) {
    (void)c;
}

int mp_client_leave(struct mp_client* c) {
    c->room.in = c->room.campaign = 0;
    return 1;
}

int mp_client_started(struct mp_client* c, int started) {
    (void)c;
    host_started = started;
    return 1;
}

void mp_client_loading(struct mp_client* c, int seconds) {
    (void)c;
    coop_loading = seconds;
}

int mp_client_coop_advert(struct mp_client* c, const struct mp_coop_advert* advert) {
    (void)c;
    asked_campaign = *advert;
    return 1;
}

int mp_client_coop_send(
    struct mp_client* c, int to, int channel, const uint8_t* body, size_t size
) {
    (void)c, (void)to, (void)channel;
    memcpy(coop_said, body, size < sizeof coop_said ? size : sizeof coop_said);
    return 1;
}

int mp_client_create_coop(
    struct mp_client* c, const struct mp_coop_advert* advert, const uint8_t* rest, size_t size
) {
    (void)c;
    asked_campaign = *advert;
    memcpy(asked_words, rest, size);
    asked_size = size;
    return 1;
}

int mp_client_join2(struct mp_client* c, const uint8_t* rest, size_t size) {
    (void)c;
    memcpy(asked_words, rest, size);
    asked_size = size;
    return 1;
}

int mp_coop_advert_read(struct mp_coop_advert* a, const uint8_t* bytes, size_t size) {
    if (size != 3) {
        return 0;
    }

    *a = (struct mp_coop_advert){.level = bytes[0], .difficulty = bytes[1], .mission = bytes[2]};
    return 1;
}

int rac4_coop_start(const struct rac4_coop_plan* plan) {
    begun = *plan;
    begins++;
    return begin_works;
}

int rac4_coop_take_end(void) {
    const int end = campaign_end;

    campaign_end = 0;
    return end;
}

/* What every request about a campaign begins with, then `rest`. */
static int asked_for(const char* rest, size_t size) {
    const size_t head = 1 + 2 + sizeof MP_COOP_FAMILY - 1 + 1;

    return asked_size >= head + size && asked_words[0] == RAC4_FRONT_POLICY
           && memcmp(asked_words + 3, MP_COOP_FAMILY, sizeof MP_COOP_FAMILY - 1) == 0
           && asked_words[head - 1] == 1 && memcmp(asked_words + head, rest, size) == 0;
}

static void coop_game(const char* code, int players, int level, int denial, int started) {
    p_text(code), p_text("Skrunch"), p_u8(players), p_u8(4), p_text("");
    p_u8(0), p_u8(3), p_u8(level), p_u8(2), p_u8(1);
    p_i32(77), p_u8(0), p_u8(started), p_u8(0);
    p_u8(31), p_u8(63), p_u8(0), p_u8(40), p_u8(0), p_u8(65), p_text("");
    p_u8(1), p_u8(4), p_u8(0), p_u8(0), p_u8(0), p_u8(0), p_u8(denial);
}

/* The open campaigns with their reasons, then a room of one's own from its making to its end. */
/* ---- The saved campaigns ---- */

#define CARD "rac4_mp_front_card"

const char* openrac_game_card_dir;

static uint8_t saved[RAC4_SAVE_SIZE];

static uint8_t* chunk(uint8_t* at, int32_t id, uint32_t size) {
    memcpy(at, &id, 4);
    memcpy(at + 4, &size, 4);

    return at + 8;
}

static void seal(uint8_t* section, uint32_t size) {
    const uint32_t data = size - 8;
    const uint32_t sum = openrac_save_crc16(section + 8, data, RAC4_SAVE_GLOBAL_SIZE);

    memcpy(section, &data, 4);
    memcpy(section + 4, &sum, 4);
}

/* A campaign on `level` with `bolts`; on that planet two missions are open and the first is won. */
static void save_campaign(const char* path, int32_t level, int32_t bolts) {
    const uint32_t sizes[2] = {RAC4_SAVE_GLOBAL_SIZE, RAC4_SAVE_LEVEL_SIZE};
    const int32_t ticks = 60;
    uint8_t* at = saved + 16;

    memset(saved, 0, sizeof saved);
    memcpy(saved, sizes, sizeof sizes);
    memcpy(chunk(at, RAC4_SAVE_CHUNK_LEVEL, 4), &level, 4);
    memcpy(chunk(at + 12, RAC4_SAVE_CHUNK_PROGRESS, 4), &bolts, 4);
    memcpy(chunk(at + 24, RAC4_SAVE_CHUNK_TIME, 4), &ticks, 4);
    at += 36;
    chunk(at, 7008, RAC4_SAVE_GLOBAL_SIZE - 8 - 36 - 8 - 8);
    chunk(saved + 8 + RAC4_SAVE_GLOBAL_SIZE - 8, -1, 0);
    seal(saved + 8, RAC4_SAVE_GLOBAL_SIZE);

    for (unsigned n = 0; n < RAC4_SAVE_LEVELS; n++) {
        uint8_t* const section = saved + 8 + RAC4_SAVE_GLOBAL_SIZE + n * RAC4_SAVE_LEVEL_SIZE;
        uint8_t* const missions = chunk(section + 8, 7009, RAC4_SAVE_LEVEL_SIZE - 24);

        chunk(section + RAC4_SAVE_LEVEL_SIZE - 8, -1, 0);

        if ((int32_t)n == (level - 1) % 20) {
            missions[8] = 6; /* open and won */
            missions[9] = 1;
            missions[10] = 3;
            missions[12 + 8] = 2; /* open */
        }

        seal(section, RAC4_SAVE_LEVEL_SIZE);
    }

    FILE* const file = fopen(path, "wb");

    CHECK(file != NULL && fwrite(saved, 1, sizeof saved, file) == sizeof saved);
    fclose(file);
}

static void test_saves(void) {
    openrac_game_card_dir = CARD;
    make_dir(CARD);
    make_dir(CARD "/" RAC4_SAVE_FOLDER);
    save_campaign(CARD "/" RAC4_SAVE_FOLDER "/save1.bin", 26, 1204900);
    save_campaign(CARD "/" RAC4_SAVE_FOLDER "/save2.bin", 3, 7);

    /* One that was cut short is an empty place. */
    FILE* const file = fopen(CARD "/" RAC4_SAVE_FOLDER "/save2.bin", "wb");

    CHECK(file != NULL && fwrite(saved, 1, 100, file) == 100);
    fclose(file);
    rac4_front_live(&state);

    const openrac_front_save* const saves = state.coop.saves;

    CHECK(state.coop.save_count == 4 && state.coop.save == -1);
    CHECK(!saves[0].used && saves[1].used && !saves[2].used && !saves[3].used);
    CHECK(saves[1].planet.level == 6 && saves[1].difficulty == -1);
    CHECK(strcmp(saves[1].bolts, "1,204,900") == 0 && saves[1].saved[0] != 0);
    give(OPENRAC_FRONT_DO_COOP_SAVE, 0, 2, 0, "");
    rac4_front_live(&state);
    CHECK(state.coop.save == -1 && state.coop.planet.level == 1);
    give(OPENRAC_FRONT_DO_COOP_SAVE, 0, 1, 0, "");
    rac4_front_live(&state);
    CHECK(state.coop.save == 1 && state.coop.planet.level == 6 && state.coop.mission_count > 2);
    CHECK(state.coop.missions[0].stars == 3 && state.coop.missions[1].open);
    CHECK(state.coop.missions[1].stars == 0 && !state.coop.missions[2].open);
    give(OPENRAC_FRONT_DO_COOP_HOST, 0, 0, 0, "");
    CHECK(asked_campaign.level == 26 && asked_campaign.mission == 1);
    CHECK(rac4_coop_room()->plan.slot == 1);
    give(OPENRAC_FRONT_DO_COOP_SAVE, 0, -1, 0, "");
    rac4_front_live(&state);
    CHECK(state.coop.save == -1 && state.coop.planet.level == 1);

    remove(CARD "/" RAC4_SAVE_FOLDER "/save1.bin");
    remove(CARD "/" RAC4_SAVE_FOLDER "/save2.bin");
    drop_dir(CARD "/" RAC4_SAVE_FOLDER);
    drop_dir(CARD);
    openrac_game_card_dir = NULL;
}

static void test_coop(void) {
    memset(&client, 0, sizeof client);
    client.phase = MP_READY;
    client.session = 5;
    client.offer = OFFER_FILTERS;
    client.admin = 1;
    rac4_front_link_opening();
    rac4_front_live(&state);
    /* A server without campaigns: co-op is played by join code. */
    CHECK(state.coop.offered && state.coop.no_server && !state.coop.room);
    give(OPENRAC_FRONT_DO_COOP_HOST, 0, 0, 0, "");
    CHECK(!asked_for("", 0));
    rac4_coop_online_tick();
    rac4_front_live(&state);
    CHECK(state.coop.room && state.coop.by_code && state.match.host && state.people_count == 1);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_ROOM && state.match.most == MP_COOP_MOST);
    give(OPENRAC_FRONT_DO_LEAVE_GAME, 0, 0, 0, "");
    rac4_front_live(&state);
    CHECK(!state.coop.room && !state.coop.by_code && !rac4_coop_code());
    client.campaigns = 1;
    on_screen = OPENRAC_FRONT_COOP;
    rac4_front_ask_games();
    CHECK(asked_for("", 0));
    rac4_front_live(&state);
    CHECK(state.coop.offered && state.coop.searching && state.coop.game_count == 0);
    CHECK(state.coop.option_count == 3 && state.coop.planet.level == 1);

    p_u8(PARTY_LIST2), p_u8(1), p_u8(5);
    coop_game("ROOM01", 2, 26, 0, 0), coop_game("ROOM02", 1, 27, 8, 0);
    coop_game("ROOM03", 1, 28, 9, 0), coop_game("ROOM04", 4, 29, 0, 0);
    coop_game("ROOM05", 3, 30, 0, 1);
    arrive(PACKET_PARTY);
    rac4_front_live(&state);

    const openrac_front_coop_game* const games = state.coop.games;

    CHECK(state.coop.game_count == 5 && state.game_count == 0 && !state.coop.searching);
    /* The line above the list counts them too, their 11 players and this one. */
    CHECK(state.link.games == 5 && state.link.players == 12);
    CHECK(games[0].planet.level == 6 && games[0].difficulty == 2 && games[0].ping == 65);
    CHECK(games[0].flags == 0 && games[0].reason[0] == 0);
    CHECK(strcmp(games[1].reason, "Needs the European game") == 0);
    CHECK(strcmp(games[2].reason, "Other version of OpenRAC") == 0);
    CHECK(strcmp(games[3].reason, "Game full.") == 0);
    CHECK(games[3].flags == OPENRAC_FRONT_GAME_REFUSED);
    CHECK(games[4].flags == OPENRAC_FRONT_GAME_STARTED && games[4].reason[0] == 0);
    give(OPENRAC_FRONT_DO_COOP_JOIN, 0, 0, games[0].key, "");
    CHECK(asked_for("\0\0\6ROOM01\0\0\0\0\377\377", 15));
    give(OPENRAC_FRONT_DO_COOP_JOIN, 0, 0, 0, "K7RQ2M");
    CHECK(asked_for("\0\0\6K7RQ2M\0\0\0\0\377\377", 15));
    client.room.in = 0;
    campaign->refused(ERROR_PARTY_FULL);
    rac4_front_tick();
    rac4_front_live(&state);

    memset(&profile, 0, sizeof profile);
    snprintf(client.name, sizeof client.name, "Ann");
    test_saves();

    /* Friends only without a friend: nobody gets in without the code. */
    give(OPENRAC_FRONT_DO_COOP_STEP, 0, 1, 0, "");
    give(OPENRAC_FRONT_DO_COOP_STEP, 1, 1, 0, "");
    give(OPENRAC_FRONT_DO_COOP_HOST, 0, 0, 0, "");
    CHECK(asked_for("\2\0\3Ann\14\37\77\0\0\0\0\1\0\377\377", 17));
    CHECK(asked_campaign.level == 21 && asked_campaign.difficulty == 2);

    /* With one he alone is named. */
    fill_key(profile.friends[0].player.key, 'b');
    profile.friend_count = 1;
    give(OPENRAC_FRONT_DO_COOP_HOST, 0, 0, 0, "");
    CHECK(asked_for("\2\0\3Ann\4\37\77\0\1\0\100bbb", 15));

    /* The room: its code, its players, and only the difficulty to choose. */
    client.room = (struct mp_room){.in = 1, .count = 2, .capacity = 2, .campaign = 1, .host = 5};
    memcpy(client.room.code, "ROOM09", 7);
    client.room.member[0] = (struct mp_member){.session = 5, .name = "Ann", .client = 0};
    client.room.member[1] = (struct mp_member){.session = 6, .name = "Bob", .client = 1};
    rac4_coop_online_tick();
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_ROOM && state.coop.room);
    CHECK(strcmp(state.coop.code, "ROOM09") == 0 && state.coop.option_count == 1);
    CHECK(state.people_count == 2 && state.match.most == 2 && state.match.host);
    CHECK(state.people[0].flags & OPENRAC_FRONT_HOST && state.people[0].team == 1);
    CHECK(state.people[1].slot == 1 && state.people[1].team == 0);
    CHECK(!state.match.can_start && state.match.countdown == -1);
    CHECK(state.match.ready == 1 && !state.match.can_ready); /* the host starts instead */
    give(OPENRAC_FRONT_DO_COOP_STEP, 0, 1, 0, "");
    CHECK(asked_campaign.difficulty == 3 && coop_said[0] == 0x41);

    /* Bob is ready for this plan; the game starts for both. */
    const uint8_t ready[8] = {0x40, 1, coop_said[2], coop_said[3], 4};

    campaign->message(1, 41, ready, sizeof ready);
    rac4_front_live(&state);
    CHECK(state.match.can_start && state.people[1].flags & OPENRAC_FRONT_READY);
    CHECK(state.people[1].skin == 4);
    give(OPENRAC_FRONT_DO_START, 0, 0, 0, "");
    rac4_front_live(&state);
    CHECK(state.match.countdown == COOP_ROOM_SECONDS && begins == 0);
    rac4_coop_room()->starts = 1; /* the count is over */
    rac4_coop_online_tick();
    CHECK(begins == 1 && begun.seats == 3 && begun.level == 21 && begun.difficulty == 3);
    CHECK(strcmp(rac4_coop_name(1), "Bob") == 0 && rac4_coop_name(3)[0] == 0);
    CHECK(host_started == 1);

    /* The game's link: its messages alone, and the end of the load. */
    const struct coop_link* const link = coop_link_room();
    uint8_t bytes[COOP_STATE_MOST];
    int from = -1, channel = -1;

    CHECK(link != NULL && link->here() == 3);
    campaign->message(1, 40, (const uint8_t*)"0123456789abcdef", 16);
    CHECK(link->receive(&from, &channel, bytes) == 16 && from == 1 && channel == 40);
    link->loads(1);
    CHECK(coop_loading > 0 && link->seated() == 3);
    link->loads(0);
    CHECK(coop_loading == 0 && link->receive(&from, &channel, bytes) == 0);

    /* Its end: the room again, with nobody ready. */
    campaign_end = RAC4_COOP_NOT_ALIKE;
    rac4_coop_online_tick();
    CHECK(rac4_coop_take_return() && !rac4_coop_take_return() && host_started == 0);
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_ROOM && !state.match.can_start);

    /* A start that fails, and leaving. */
    begin_works = 0;
    campaign->message(1, 41, ready, sizeof ready);
    give(OPENRAC_FRONT_DO_START, 0, 0, 0, "");
    rac4_coop_room()->starts = 1;
    rac4_coop_online_tick();
    CHECK(begins == 2 && rac4_coop_room()->in && !rac4_coop_room()->playing);
    give(OPENRAC_FRONT_DO_LEAVE_GAME, 0, 0, 0, "");
    CHECK(!client.room.in && coop_link_room() == NULL);
    on_screen = OPENRAC_FRONT_FIND;
}

int main(void) {
    openrac_guest_base = calloc(1, GUEST_RAM_SIZE + 0x1000);
    openrac_say_in(1);
    test_letters();
    test_create();
    test_games();
    test_listed();
    test_full_room();
    test_room();
    test_voice();
    test_results();
    test_servers();
    test_people();
    test_coop();
    puts("rac4 online screens passed");

    return 0;
}
