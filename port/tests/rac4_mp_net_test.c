/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's calls into DME, its objects and Medius (host/mp_dme.c, mp_netobj.c, mp_medius.c),
 * made as the game's own code makes them, on a room written here. No server and no disc. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../game/rac4-ntsc/host/mp_client.c"
#include "../game/rac4-ntsc/host/mp_net.h"
#include "../game/rac4-ntsc/host/rac4_game.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/net_playback.h"

static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "rac4 mp net check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)

/* ---- The game's calls ---- */

int func_0015DBB8(void);
int func_01E9DF88(void);
int func_01E9E138(gaddr id_out, gaddr handler);
int func_01E9E270(int flags, int connection, int to, int channel, int size, gaddr body);
int func_01E9E360(gaddr request, gaddr result);
int func_01E9E5D0(gaddr out, int connection);
int func_01E9E630(gaddr out);
int func_01E9E668(int connection, gaddr out);
int func_01E9E6B0(gaddr out, int connection);
int func_01E9E798(void);
int func_01E9E838(int connection);
int func_01E9E8C8(gaddr request);
int func_01E9EB08(gaddr options, gaddr result);
int func_01EC9340(gaddr out, int offset, int size, int kind, int count, gaddr extra);
int func_01EC93E8(gaddr, int, int, int, int, int, int, gaddr, gaddr, int);
int func_01EC94C0(gaddr out, int id);
int func_01EC95D0(gaddr type_out, gaddr name, int size);
int func_01EC9640(int type, gaddr create, gaddr update, gaddr destroy);
int func_01EC9730(gaddr out, int connection);
int func_01ED5B90(gaddr settings, gaddr error);
int func_01ED5E08(gaddr request, gaddr result, int user);
int func_01ED7948(gaddr request, gaddr callback, int user);
int func_0015ADA8(void);
void func_L00_006EC4C8(gaddr hero);
void func_L00_006ED1F8(gaddr hero);
void func_L00_006E8DC8(gaddr hero);

/* ---- The runtime ---- */

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;
gaddr openrac_relocate_low, openrac_relocate_high;
struct openrac_online_session openrac_online;
static gaddr statics = 0x01000000u;
static int in_level;

gaddr openrac_relocate_code(gaddr address) {
    return address;
}

gaddr openrac_relocate_data(gaddr address) {
    return address;
}

gaddr openrac_guest_static(uint32_t size) {
    const gaddr at = statics;

    statics += (size + 15) & ~15u;

    return at;
}

int rac4_in_level(void) {
    return in_level;
}

openrac_transport* openrac_transport_connect(
    const char* host, const char* port, int wait, const char* plain, openrac_ticket** ticket
) {
    (void)host, (void)port, (void)wait, (void)plain, (void)ticket;
    return (openrac_transport*)&statics;
}

int openrac_transport_write(openrac_transport* t, const uint8_t* data, size_t size) {
    (void)t, (void)data;
    return (int)size;
}

int openrac_transport_read(openrac_transport* t, uint8_t* data, size_t size) {
    (void)t, (void)data, (void)size;
    return -1;
}

void openrac_transport_close(openrac_transport* t) {
    (void)t;
}

void openrac_transport_forget(openrac_ticket** ticket) {
    *ticket = NULL;
}

void openrac_transport_expect_key(openrac_transport* t, const char* key) {
    (void)t, (void)key;
}

const char* openrac_transport_peer_key(const openrac_transport* t) {
    (void)t;
    return "";
}

int openrac_transport_secure(const openrac_transport* t) {
    (void)t;
    return 1;
}

const char* openrac_env_string(const char* name) {
    (void)name;
    return NULL;
}

const char* openrac_build_commit(void) {
    return "test";
}

enum openrac_login_result openrac_player_answer(
    int hub, const char* challenge, size_t length, char* answer, size_t capacity
) {
    (void)hub, (void)challenge, (void)length, (void)answer, (void)capacity;
    return OPENRAC_LOGIN_PLAYER;
}

struct openrac_online_mod openrac_game_online_mod(unsigned index) {
    (void)index;
    return (struct openrac_online_mod){0};
}

/* ---- The game's functions the bindings call ---- */

#define JOINED 0x00101000u
#define MEMBER 0x00102000u
#define HOST 0x00103000u
#define CREATE 0x00104000u
#define UPDATE 0x00105000u
#define DESTROY 0x00106000u
#define GONE 0x00107000u
#define HANDLER 0x00108000u

static struct {
    int joined, result, members[MP_ROOM_MAX], host, gone;
    int created, destroyed;
    unsigned fields;
    int got, channel, client;
    uint8_t body[MP_PACKET_MAX];
    int updates;
} game;

static void on_joined_game(gaddr words) {
    game.joined++;
    game.result = GREF(int32_t, words);
}

static void on_member(gaddr words) {
    CHECK(GREF(int32_t, words + 4) == MP_CONNECTION);
    game.members[GREF(int32_t, words + 8)] = !GREF(int32_t, words);
}

static void on_host_now(gaddr words) {
    game.host = GREF(int32_t, words + 4);
}

static void on_gone(gaddr words) {
    (void)words;
    game.gone++;
}

/* The callbacks find their object with an id they do not pass, as 0x0015F1D0 does. */
static gaddr own_record(void) {
    const gaddr out = 0x00200000u;

    CHECK(func_01EC94C0(out, 0x5EED) == 0 && GREF(gaddr, out));

    return GREF(gaddr, out);
}

static void on_create(int creator, int id) {
    CHECK(id && GREF(int32_t, own_record() + 8) == creator);
    game.created++;
}

static void on_update(int creator, int id, int field) {
    (void)creator, (void)id;
    own_record();

    if (field >= 0) {
        game.fields |= 1u << field;
    }
}

static void on_destroy(int creator, int id) {
    (void)creator, (void)id;
    own_record();
    game.destroyed++;
}

static int on_message(int connection, int channel, int client, gaddr body) {
    CHECK(connection == MP_CONNECTION);
    game.got++;
    game.channel = channel;
    game.client = client;
    memcpy(game.body, G(body), sizeof game.body);

    return 1;
}

openrac_host_fn openrac_guest_function(gaddr address) {
    static const struct {
        gaddr at;
        openrac_host_fn f;
    } table[] = {
        {JOINED, (openrac_host_fn)on_joined_game},
        {MEMBER, (openrac_host_fn)on_member},
        {HOST, (openrac_host_fn)on_host_now},
        {CREATE, (openrac_host_fn)on_create},
        {UPDATE, (openrac_host_fn)on_update},
        {DESTROY, (openrac_host_fn)on_destroy},
        {GONE, (openrac_host_fn)on_gone},
        {HANDLER, (openrac_host_fn)on_message},
    };

    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
        if (table[i].at == address) {
            return table[i].f;
        }
    }

    CHECK(0);

    return NULL;
}

int func_0015ADA8__game(void) {
    return game.updates++;
}

void func_L00_006EC4C8__game(gaddr hero) {
    (void)hero;
    game.updates++;
}

void func_L00_006ED1F8__game(gaddr hero) {
    (void)hero;
    game.updates++;
}

void func_L00_006E8DC8__game(gaddr hero) {
    (void)hero;
    game.updates++;
}

void func_L00_006ECBD0(gaddr hero) {
    (void)hero;
}

/* ---- A room ---- */

#define BUFFER 0x00201000u
#define WORD 0x00202000u

/* The bytes of a relay as it comes: class, channel, body. */
static void arrive(struct mp_client* c, int32_t from, int kind, const uint8_t* body, size_t size) {
    static uint8_t bytes[4 + MP_PACKET_MAX];

    bytes[0] = (uint8_t)(from >> 24);
    bytes[1] = (uint8_t)(from >> 16);
    bytes[2] = (uint8_t)(from >> 8);
    bytes[3] = (uint8_t)from;
    bytes[4] = (uint8_t)kind;
    memcpy(bytes + 5, body, size);
    CHECK(enqueue(c, PACKET_RELAY, from, 0, (reader){bytes + 4, size + 1}));
}

static void message_from(struct mp_client* c, int32_t from, int channel, size_t size) {
    static uint8_t body[MP_PACKET_MAX];

    body[0] = MP_CLASS_GAME;
    body[1] = (uint8_t)channel;
    memset(body + 2, 0, sizeof body - 2);
    body[2] = 1;
    arrive(c, from, RELAY_ROOM_PACKET, body, size + 2);
}

/* The settings of a room whose slot k is client k's. */
static void settings_fill(uint8_t* s) {
    memset(s, 0, GAME_SETTINGS_BYTES);
    memset(s + SETTINGS_TEAMS, 0xFF, 10);
    memset(s + SETTINGS_CLIENTS, 0xFF, 10);
    s[SETTINGS_CLIENTS] = 0;
    s[SETTINGS_CLIENTS + 1] = 1;
    s[SETTINGS_LEVEL] = 41;
    s[SETTINGS_PLAYERS] = 2;
}

static void object_from(
    struct mp_client* c, int32_t from, int client, int type, int count, const uint8_t* data
) {
    uint8_t body[16 + GAME_SETTINGS_BYTES] = {0};

    body[1] = (uint8_t)(client + 1);
    body[3] = (uint8_t)count;
    body[7] = (uint8_t)type;
    body[11] = body[15] = (uint8_t)client;
    memcpy(body + 16, data, mp_object_bytes(type));
    arrive(c, from, RELAY_OBJECT, body, 16 + mp_object_bytes(type));
}

static void enter(struct mp_client* c, int host) {
    c->phase = MP_READY;
    c->session = 101;
    c->room = (struct mp_room){.in = 1, .count = 2, .capacity = 10, .host = host ? 101 : 100};
    c->room.member[0] = (struct mp_member){.session = 100, .client = 0, .typed = 1};
    c->room.member[1] = (struct mp_member){.session = 101, .client = 1, .typed = 1};
}

static void connect_and_join(void) {
    CHECK(func_01E9E360(BUFFER, WORD) == 0 && GREF(int32_t, WORD + 8) == MP_CONNECTION);
    CHECK(func_01E9E6B0(WORD, MP_CONNECTION) == 0 && GREF(int32_t, WORD) == 1);
    memset(G(BUFFER), 0, 80);
    GREF(gaddr, BUFFER + 0x20) = JOINED;
    GREF(gaddr, BUFFER + 0x28) = MEMBER;
    GREF(gaddr, BUFFER + 0x30) = HOST;
    CHECK(func_01E9EB08(BUFFER, WORD) == 0 && !game.joined);
}

/* Without the online entry nothing answers but "no". */
static void test_closed(void) {
    CHECK(!rac4_mp_client() && !mp_dme_joined());
    CHECK(func_0015DBB8() == 0 && func_01E9E798() == 12 && func_01E9DF88() == 0);
    CHECK(func_01E9E360(BUFFER, WORD) == 8 && func_01E9EB08(BUFFER, WORD) == 8);
    CHECK(func_01E9E6B0(WORD, 0) == 8 && func_01E9E5D0(WORD, 0) == 8);
    CHECK(func_01E9E270(0, 0, -1, 0, 0x1C, BUFFER) == 8);
    CHECK(func_01EC93E8(WORD, 1, 4, 0, 0, 0, 0, BUFFER, 0, 1) != 0);
    CHECK(func_01EC94C0(WORD, 77) == 0 && !GREF(gaddr, WORD));
    CHECK(func_01ED5B90(0, 0) < 0 && func_01ED5E08(0, 0, 0) < 0 && func_01ED7948(0, GONE, 0) < 0);
    CHECK(!game.gone);
    CHECK(func_01E9E630(WORD) == 0 && func_01E9E668(0, WORD) == 0 && func_01E9E668(0, 0) == 0x17);
    CHECK(func_0015ADA8() == 0);
    func_L00_006EC4C8(0);
    func_L00_006ED1F8(0);
    func_L00_006E8DC8(0);
    CHECK(game.updates == 4);

    /* Leaving what was never joined calls back at once, as the game waits for it. */
    memset(G(BUFFER), 0, 16);
    GREF(gaddr, BUFFER + 8) = GONE;
    CHECK(func_01E9E8C8(BUFFER) == 0 && game.gone == 1);
}

/* What 0x0015DDF0 and 0x0015E848 register. */
static void set_up_library(void) {
    CHECK(func_0015DBB8() == 0);

    for (int i = 0; i < MP_CHANNELS; i++) {
        CHECK(func_01E9E138(WORD, HANDLER) == 0 && GREF(int32_t, WORD) == i);
    }

    CHECK(func_01E9E138(WORD, HANDLER) != 0);
    strcpy(G(BUFFER), "PlayerData");
    CHECK(func_01EC9340(WORD, 0, 16, 6, 4, 0) == 0 && GREF(int32_t, WORD) == 0);
    CHECK(func_01EC9340(WORD, 0, 16, 6, 4, 0) == 0 && GREF(int32_t, WORD) == 1);
    CHECK(func_01EC95D0(WORD, BUFFER, 0xC0) == 0 && GREF(int32_t, WORD) == OBJECT_PLAYER_DATA);
    CHECK(func_01EC95D0(WORD, BUFFER, 0x1C4) == 0 && GREF(int32_t, WORD) == OBJECT_GAME_SETTINGS);
    CHECK(func_01EC95D0(WORD, BUFFER, 0x1C8) != 0 && func_01EC9640(2, 0, 0, 0) != 0);
    CHECK(func_01EC9640(OBJECT_PLAYER_DATA, CREATE, UPDATE, DESTROY) == 0);
    CHECK(func_01EC9640(OBJECT_GAME_SETTINGS, CREATE, UPDATE, DESTROY) == 0);
}

static void test_guest(void) {
    static uint8_t s[GAME_SETTINGS_BYTES], player[PLAYER_DATA_BYTES];
    struct mp_client* c = rac4_mp_client();

    CHECK(c && func_01E9E360(BUFFER, WORD) == 8); /* no room yet */
    enter(c, 0);
    connect_and_join();

    /* A record that came before the game was in its room is not kept: it is asked for again. */
    settings_fill(s);
    object_from(c, 100, 0, OBJECT_GAME_SETTINGS, 1, s);
    rac4_mp_pump();
    CHECK(!game.created);
    CHECK(func_01E9E798() == 0);
    CHECK(game.joined == 1 && game.result == 0 && game.members[0] == 1 && game.host == 0);
    CHECK(!game.members[1]); /* not itself */
    CHECK(func_01E9E5D0(WORD, MP_CONNECTION) == 0 && GREF(int32_t, WORD) == 1);
    CHECK(func_01EC9730(WORD, MP_CONNECTION) == 0 && GREF(int32_t, WORD) == 0);

    object_from(c, 100, 0, OBJECT_GAME_SETTINGS, 1, s);
    func_01E9E798();
    CHECK(game.created == 1 && c->slot_client[1] == 1);

    /* The room's messages go to their handler; a match's wait for the map, then for the hero. */
    message_from(c, 100, CHANNEL_MATCH_RULES, 0x58);
    func_01E9E798();
    CHECK(game.got == 1 && game.channel == CHANNEL_MATCH_RULES && game.client == 0);
    CHECK(game.body[0] == 1);
    message_from(c, 100, CHANNEL_PROXIMITY_TRIGGER, 3);
    func_01E9E798();
    CHECK(game.got == 1);
    in_level = 1;
    GREF(int32_t, CURRENT_LEVEL) = 41;
    func_01E9E798();
    CHECK(game.got == 1);
    GREF(gaddr, HERO_POINTERS) = 0x00300000u;
    GREF(gaddr, 0x00300000u + 0x2F28) = 0x00310000u;
    GREF(int32_t, 0x00310004u) = 1;
    func_01E9E798();
    CHECK(game.got == 2 && game.channel == CHANNEL_PROXIMITY_TRIGGER);

    /* A link to a moby past the map's table is refused, with this map's own table. */
    GREF(gaddr, 0x002213F4u) = 0x00400000u;
    GREF(gaddr, 0x00221410u) = 0x00400100u;
    message_from(c, 100, CHANNEL_OBJECT_LINK, 8);
    func_01E9E798();
    CHECK(game.got == 2);
    GREF(gaddr, 0x00221410u) = 0x00400200u;
    message_from(c, 100, CHANNEL_OBJECT_LINK, 8);
    func_01E9E798();
    CHECK(game.got == 3);

    /* Another player's data: each field is told, then only what changed. */
    game.fields = 0;
    object_from(c, 100, 0, OBJECT_PLAYER_DATA, 2, player);
    func_01E9E798();
    CHECK(game.created == 2 && game.fields == (1u << PLAYER_FIELDS) - 1);
    game.fields = 0;
    player[0x38] = 5;
    object_from(c, 100, 0, OBJECT_PLAYER_DATA, 2, player);
    func_01E9E798();
    CHECK(game.fields == 1u << 4);

    /* The game's own record of its player goes out, and is found by its id. */
    memset(G(BUFFER), 0, PLAYER_DATA_BYTES);
    GREF(int32_t, BUFFER + PLAYER_SLOT) = 1;
    c->out_len = 0;
    CHECK(func_01EC93E8(WORD, 1, 2, 0, 0, 0, 0, BUFFER, 0, OBJECT_PLAYER_DATA) == 0);
    const int32_t id = GREF(int32_t, WORD);
    CHECK(id && func_01EC94C0(WORD, id) == 0);
    const gaddr record = GREF(gaddr, WORD);
    CHECK(record && GREF(int32_t, record + 8) == 1);
    CHECK(GREF(int32_t, GREF(gaddr, record + 0x1C) + PLAYER_SLOT) == 1);
    CHECK(func_01EC93E8(WORD, 1, 4, 0, 0, 0, 0, BUFFER, 0, OBJECT_GAME_SETTINGS) != 0);

    /* The host goes: the game hears of the player, then his hero's record ends, the settings stay. */
    const int32_t before = game.destroyed;
    c->events.departed(NULL, 100, 0);
    CHECK(!game.members[0] && game.destroyed == before + 1);

    /* A match is over and the game leaves: every record ends, and the room stays for the next. */
    CHECK(func_01E9E838(MP_CONNECTION) == 0);
    CHECK(!mp_dme_joined() && game.destroyed == before + 3 && c->room.in);
    CHECK(func_01E9E270(0, MP_CONNECTION, -1, 0, 0x1C, BUFFER) == 8);
    game.joined = 0;
    connect_and_join();
    CHECK(func_01E9E798() == 0 && game.joined == 1);

    /* The link breaks for good: the game ends the match by its own flag. */
    GREF(uint8_t, NET_LINK_LOST) = 0;
    rac4_mp_close();
    CHECK(GREF(uint8_t, NET_LINK_LOST) == 1 && !rac4_mp_client());
    CHECK(func_01E9E798() == 12 && func_01E9E838(MP_CONNECTION) == 0 && !mp_dme_joined());
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    test_closed();
    set_up_library();
    CHECK(rac4_mp_open("server.example", "Player", 1));
    CHECK(!mp_dme_joined());
    game.gone = 0;
    test_guest();
    free(openrac_guest_base);
    printf("rac4_mp_net: ok\n");

    return 0;
}
