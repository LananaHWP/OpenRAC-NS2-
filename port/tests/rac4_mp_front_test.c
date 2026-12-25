/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's online screens without the game: the rules a new game announces, the letters and the
 * filters, and what the screens show of a server's games, a staging room and its results. The client
 * and the game's settings object are written here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/rac4-ntsc/host/mp_front_live.h"
#include "../game/rac4-ntsc/host/mp_match.h"
#include "../game/rac4-ntsc/host/mp_net.h"
#include "../game/rac4-ntsc/host/mp_results.h"
#include "mpui/words.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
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
    return strcmp(name, "OPENRAC_SERVER") == 0 ? "Play.Example.org" : NULL;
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

int openrac_front_screen(void) {
    return OPENRAC_FRONT_FIND;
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

    /* The second player of this console changes the skin alone. */
    give(OPENRAC_FRONT_DO_SKIN, 1, 7, 0, "");
    CHECK(changed_slot == 1 && changed_skin == 7 && changed_team == 0 && changed_ready == 0);
    give(OPENRAC_FRONT_DO_ADMIN, OPENRAC_FRONT_POWER_KICK, 0, state.people[2].key, "");
    CHECK(changed_slot == 101);
}

static void test_results(void) {
    results = (struct mp_results){.mode = MODE_CONQUEST, .teams = 1, .winning_team = 1, .winning_slot = -1, .count = 2};
    results.player[0] = (struct mp_result_player){.slot = 2, .team = 1, .won = 1, .kills = 9, .name = "Bob"};
    results.player[1] = (struct mp_result_player){.slot = 0, .local = 1, .name = "Ann"};
    played = 1;
    rac4_front_live(&state);
    CHECK(state.stage == OPENRAC_FRONT_STAGE_RESULTS && state.result_count == 2);
    CHECK(strcmp(state.result_title, "Red team wins") == 0);
    CHECK(strcmp(state.results[0].cells[1], "9") == 0);
    CHECK((state.results[1].person.flags & OPENRAC_FRONT_SELF) != 0);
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

int main(void) {
    openrac_guest_base = calloc(1, GUEST_RAM_SIZE + 0x1000);
    openrac_say_in(1);
    test_letters();
    test_create();
    test_games();
    test_room();
    test_results();
    test_servers();
    test_people();
    puts("rac4 online screens passed");

    return 0;
}
