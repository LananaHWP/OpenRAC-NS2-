/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See mp_match.h. The game's own network functions do the work; what is replaced is the lobby's
 * screens and Medius between them. Read in the matched C; not seen in a running game. */
#include <stdio.h>
#include <string.h>

#include "mp_controls.h"
#include "mp_match.h"
#include "mp_net.h"
#include "mp_wide.h"
#include "openrac/net_hits.h"
#include "rac4_game.h"
#include "skin_model.h"

/* online_session_state, as online_session_create and 0x0076EDD8 fill it. */
#define NET_PHASE (NET_STATE + 0x00u) /* 5 library up, 7 connected, 10 in the session */
#define NET_CLIENT (NET_STATE + 0x10u)
#define NET_PLAYERS (NET_STATE + 0x14u)
#define NET_GUESTS (NET_STATE + 0x18u)
#define NET_ROOM_PLAYERS (NET_STATE + 0x20u)
#define NET_SLOTS (NET_STATE + 0x24u)
#define NET_TEAM (NET_STATE + 0x2Cu)
#define NET_SKIN (NET_STATE + 0x30u)
#define NET_ACCOUNT (NET_STATE + 0x34u)
#define NET_KEPT (NET_STATE + 0x3Cu)
#define NET_NAME (NET_STATE + 0xFEu)
#define NET_CLAN (NET_STATE + 0x144u)
#define NET_RANKS (NET_STATE + 0x164u)
#define NET_LEVEL (NET_STATE + 0x198u)
#define NET_CLOCK (NET_STATE + 0x218u)
#define NET_IS_HOST (NET_STATE + 0x250u)
#define NET_LOCAL_MATCH (NET_STATE + 0x25Cu)
#define NET_REJOINS (NET_STATE + 0x260u) /* and the two bytes after it */
#define NET_ASKED (NET_STATE + 0x634u)
#define NET_ANSWER (NET_STATE + 0x638u)
#define NET_FLAGS (NET_STATE + 0x7F8u)
#define PHASE_LIBRARY 5
#define PHASE_SESSION 10
#define NAME_BYTES 16
#define CLAN_BYTES 5

/* The mode and the rules of the next game (mp_game_options_apply). */
#define NEXT_MODE 0x0021DBC0u
#define NEXT_RULES 0x001737E8u
#define RULES_BYTES 0x58

/* How many players this console has in a level (hero_count_ptr). */
#define HERO_COUNT 0x0021DDA4u
/* Whether level 0's multiplayer data is in memory (0x00707778). A map's start uses up the skins'
 * models in it. The address is level 0's own, where nothing else is loaded when it is read. */
#define LOBBY_DATA 0x002209BCu
/* The pads of this console's players, which the disc's lobby hands to the match (0x00730A08). */
#define HERO_PADS 0x0021DDD8u
#define PAD_RECORDS 0x001EE600u
#define PAD_RECORD_BYTES 0x5C0u

/* The server address of 0x0015A170: 0x27 words, which the port has no use for. */
#define ADDRESS_BYTES 0x9C
/* 0x0076E838's request on CHANNEL_ROOM_JOIN_REQUEST. */
#define REQUEST_BYTES 0x58
#define SLOT_BYTES 0x20

/* A room, its settings or its host's answer: what the game itself gives a wait (0x0015A170). */
#define WAIT_MS 15000
/* From the host's start to the map. A start further away than the second is wrong. */
#define START_MS 4000
#define START_FAR_MS 6000
/* The longest a map loads before the server gives this console up, in seconds. */
#define MAP_LOAD_S 120
#define SPLIT_LEVELS 20
#define FIRST_SPLIT 0x3C

int func_0015D818(void);
int func_0015A170(gaddr address);
int func_0015AA58(void);
void func_0015B370(void);
void func_001608D0(int mode);
void func_0015F0D0(void);
void func_0045CA60(int level, int warp, int mission);
void func_L00_00707A98(void);
void func_L00_0075C110(void);

/* The last match: none, or whether its results were shown. */
enum {
    PLAYED = 1,
    PLAYED_AND_SEEN
};

static struct {
    enum mp_match_phase phase;
    int trouble, reason, played, hosting;
    int64_t since;
    struct mp_advert game;
    struct mp_match_player player;
} match;

static void enter(enum mp_match_phase phase) {
    match.phase = phase;
    match.since = openrac_net_ms();
}

static gaddr settings(void) {
    return GREF(gaddr, NET_SETTINGS);
}

/* A byte of a slot in the settings, to read or to write. */
#define slot_byte(table, slot) GREF(uint8_t, mp_wide_at(table, slot))

static int is_host(void) {
    return GREF(uint8_t, NET_IS_HOST) != 0;
}

/* The game leaves its session; the room of the server is another matter. */
static void game_out(void) {
    if (GREF(int32_t, NET_PHASE) == PHASE_SESSION) {
        func_0015B370();
    }
}

static void stop(int trouble, int reason) {
    game_out();

    if (rac4_mp_client() && rac4_mp_client()->room.in) {
        mp_client_leave(rac4_mp_client());
    }

    enter(MATCH_NONE);
    match.trouble = trouble;
    match.reason = reason;
}

static void copy_text(gaddr to, const char* from, size_t size) {
    memset(G(to), 0, size);
    memcpy(G(to), from, strnlen(from, size - 1));
}

/* The records 0x0015A170 and online_session_create read, then both. */
static int enter_session(void) {
    static gaddr address;
    const struct mp_client* c = rac4_mp_client();
    const struct mp_member* me = mp_client_member(c, c->session);

    if (!address) {
        address = openrac_guest_static(ADDRESS_BYTES);
    }

    if (GREF(int32_t, NET_PHASE) < PHASE_LIBRARY && func_0015D818() != 0) {
        return 0;
    }

    memset(G(address), 0, ADDRESS_BYTES);
    GREF(int32_t, NET_PLAYERS) = c->locals;
    GREF(int32_t, NET_GUESTS) = 0;
    GREF(int32_t, NET_ROOM_PLAYERS) = c->locals;
    GREF(int32_t, NET_SLOTS) = c->room.capacity;
    GREF(int32_t, NET_TEAM) = match.player.team;
    GREF(uint8_t, NET_SKIN) = (uint8_t)match.player.skin;
    GREF(int32_t, NET_ACCOUNT) = c->account ? c->account : c->session;
    GREF(int32_t, NET_KEPT) = 0;
    GREF(int32_t, NET_ALONE) = 0;
    GREF(int32_t, NET_LOCAL_MATCH) = 0;
    memset(G(NET_REJOINS), 0, 4);
    copy_text(NET_NAME, me ? me->name : c->name, NAME_BYTES);
    copy_text(NET_CLAN, "", CLAN_BYTES);
    GREF(uint16_t, NET_LEVEL) = (uint16_t)match.game.level;
    GREF(int32_t, NEXT_MODE) = match.game.mode;

    if (match.hosting) {
        memcpy(G(NEXT_RULES), match.game.rules, RULES_BYTES);
    }

    return func_0015A170(address) == 0 && func_0015AA58() == 0;
}

/* 0x0076E838: asks the host for the slots of this console's players. */
static void ask_for_slots(void) {
    static gaddr request;
    const struct mp_client* c = rac4_mp_client();
    char second[NAME_BYTES];

    if (!request) {
        request = openrac_guest_static(REQUEST_BYTES);
    }

    memset(G(request), 0, REQUEST_BYTES);
    GREF(int32_t, request) = c->locals;
    GREF(int32_t, request + 0x04) = GREF(int32_t, NET_ACCOUNT);
    GREF(int32_t, request + 0x08) = -1; /* no party keeps places for him */
    memcpy(G(request + 0x10), G(NET_RANKS), 0x18);

    for (gaddr i = 0; i < MP_LOCAL_MAX; i++) {
        GREF(int16_t, request + 0x28 + 2 * i) = (int16_t)match.player.team;
        GREF(uint8_t, request + 0x2C + 2 * i) = (uint8_t)match.player.skin;
    }

    memcpy(G(request + 0x30), G(NET_NAME), NAME_BYTES - 1);
    snprintf(second, sizeof second, "%.13s-2", (const char*)G(NET_NAME));
    memcpy(G(request + 0x40), second, sizeof second);
    memcpy(G(request + 0x50), G(NET_CLAN), CLAN_BYTES - 1);
    GREF(uint8_t, NET_ASKED) = 1;
    mp_client_send(
        rac4_mp_client(),
        GREF(uint8_t, NET_FLAGS) | MP_RELIABLE,
        mp_client_host(c),
        CHANNEL_ROOM_JOIN_REQUEST,
        G(request),
        REQUEST_BYTES
    );
}

/* 0x0075C2C8 without its screen: the skins' models out of level 0's pack, the
 * players' options, then the map. */
static void start_map(void) {
    const gaddr s = settings();
    const int locals = rac4_mp_client()->locals;
    int level = GREF(int16_t, s + SETTINGS_LEVEL);

    if (locals > 1 && level < FIRST_SPLIT) {
        level += SPLIT_LEVELS;
    }

    match.played = 0;
    openrac_net_hits_reset();
    mp_client_loading(rac4_mp_client(), MAP_LOAD_S);
    /* A page's models go while the level that made them is there: the loading picture lets go of what is
     * left of them, and would look for it for ever. */
    rac4_skin_close();
    func_L00_00707A98();
    func_L00_0075C110();
    GREF(uint8_t, s + 0x1A8) = GREF(uint8_t, s + SETTINGS_PLAYERS);
    GREF(int32_t, GREF(gaddr, HERO_COUNT)) = locals;
    GREF(gaddr, HERO_PADS) = PAD_RECORDS;
    GREF(gaddr, HERO_PADS + 4u) = locals > 1 ? PAD_RECORDS + PAD_RECORD_BYTES : 0;
    rac4_mp_controls_start(locals);
    rac4_skin_leave();
    func_0045CA60(level, 0, -1);
    enter(MATCH_PLAYING);
}

static void follow_start(void) {
    const gaddr s = settings();

    const int32_t at = GREF(int32_t, s + SETTINGS_MAP_AT);

    /* A host who leaves the room marks his slot as started (0x0015C2D8), with no time for it. */
    if (at == -1 && is_host()) {
        GREF(uint8_t, s + SETTINGS_STATES) %= SLOT_STARTED;
    }

    if (GREF(uint8_t, s + SETTINGS_STATES) < SLOT_STARTED || at == -1) {
        enter(MATCH_STAGING);
        return;
    }

    if (match.phase == MATCH_STAGING) {
        enter(MATCH_STARTING);
    }

    const int32_t left = at - GREF(int32_t, NET_CLOCK);

    if (left <= 0 || left > START_FAR_MS) {
        start_map();
    }
}

/* Whether the slots of this console, known by its client, are in the settings. */
static int has_slot(void) {
    for (int i = 0; i < mp_wide_slots(); i++) {
        if (slot_byte(WIDE_GS_CLIENTS, i) == GREF(int32_t, NET_CLIENT)) {
            return 1;
        }
    }

    return 0;
}

/* Whether these are still the settings of the match this console came back from. A guest who loads the
 * menu faster than the host is sent them once more: the match is on in them and he has his slot, so to
 * follow them would load its map again, for him alone. */
static int last_match(void) {
    return match.played && GREF(uint8_t, settings() + SETTINGS_STATES) >= SLOT_STARTED
           && has_slot();
}

void rac4_mp_match_update(void) {
    struct mp_client* c = rac4_mp_client();
    const int late = openrac_net_ms() - match.since > WAIT_MS;

    if (match.phase == MATCH_NONE) {
        return;
    }

    if (GREF(int32_t, CURRENT_LEVEL) != 0) {
        /* The map is up: the server may count this console as present again. */
        if (match.phase == MATCH_PLAYING && !match.played && rac4_in_level() && c) {
            mp_client_loading(c, 0);
            match.played = PLAYED;
        }

        return;
    }

    if (!c || (!c->room.in && match.phase > MATCH_ENTERING)) {
        stop(match.trouble ? match.trouble : TROUBLE_LINK, 0);
        return;
    }

    /* An invitation led into a campaign, whose room is another's (coop_room.c). */
    if (c->room.campaign) {
        enter(MATCH_NONE);
        return;
    }

    switch (match.phase) {
        case MATCH_PLAYING:
            /* Level 0 again. The change to the map takes some frames, so it is known by the match
             * having been played. Until the lobby's data is in, the next map would start without
             * models for its heroes. */
            if (match.played && !GREF(int32_t, OPENRAC_DATA(CHANGE_PENDING))
                && GREF(uint8_t, LOBBY_DATA)) {
                game_out();
                match.hosting = c->room.host == c->session;

                if (match.hosting) {
                    mp_client_started(c, 0);
                }

                enter(MATCH_ENTERING);
            }

            break;
        case MATCH_ENTERING:
            if (c->room.in && mp_client_index(c) >= 0) {
                enter(MATCH_SETTINGS);

                if (!enter_session()) {
                    stop(TROUBLE_LINK, 0);
                }
            } else if (late) {
                stop(TROUBLE_NO_ANSWER, 0);
            }

            break;
        case MATCH_SETTINGS:
            if (settings()) {
                if (last_match()) {
                    /* The host is still in the match or on his way back: his next settings count, however
                     * long he loads. The server puts out a host who never comes. */
                    match.since = openrac_net_ms();

                    if (!is_host()) {
                        break;
                    }

                    /* He has gone, and the room is this console's. */
                    GREF(uint8_t, settings() + SETTINGS_STATES) %= SLOT_STARTED;
                    GREF(int32_t, settings() + SETTINGS_MAP_AT) = -1;
                    mp_client_started(c, 0);
                }

                if (is_host() || has_slot()) {
                    enter(MATCH_STAGING);
                } else {
                    ask_for_slots();
                    enter(MATCH_ASKING);
                }
            } else if (late) {
                stop(TROUBLE_NO_ANSWER, 0);
            }

            break;
        case MATCH_ASKING: {
            const int answer = GREF(int32_t, NET_ANSWER);

            if (GREF(uint8_t, NET_ASKED) && !late) {
                break;
            }

            if (GREF(uint8_t, NET_ASKED)) {
                GREF(uint8_t, NET_ASKED) = 0;
                stop(TROUBLE_NO_ANSWER, 0);
            } else if (answer == JOIN_ACCEPTED) {
                enter(MATCH_STAGING);
            } else {
                stop(answer, 0);
            }

            break;
        }
        case MATCH_STAGING:
        case MATCH_STARTING:
            if (settings()) {
                follow_start();
            } else {
                stop(TROUBLE_LINK, 0);
            }

            break;
        default:
            break;
    }
}

static int free_to_enter(void) {
    const struct mp_client* c = rac4_mp_client();

    return c && c->phase == MP_READY && !c->room.in && match.phase == MATCH_NONE;
}

void rac4_mp_match_rules(int mode, uint8_t rules[RULES_BYTES]) {
    func_001608D0(mode);
    memcpy(rules, G(NEXT_RULES), RULES_BYTES);
}

/* A guest's map, mode and rules come with the host's settings. */
static int entering(const struct mp_match_player* player, int hosting) {
    match.player = *player;
    match.hosting = hosting;
    match.trouble = match.reason = match.played = 0;
    enter(MATCH_ENTERING);

    return 1;
}

int rac4_mp_match_create(const struct mp_advert* game, const struct mp_match_player* player) {
    if (!free_to_enter() || !mp_client_create(rac4_mp_client(), game)) {
        return 0;
    }

    match.game = *game;

    return entering(player, 1);
}

int rac4_mp_match_create2(
    const struct mp_advert* game,
    const struct mp_match_player* player,
    const uint8_t* rest,
    size_t size
) {
    if (!free_to_enter() || !mp_client_create2(rac4_mp_client(), game, rest, size)) {
        return 0;
    }

    match.game = *game;

    return entering(player, 1);
}

int rac4_mp_match_join(const char* code, const struct mp_match_player* player) {
    if (!free_to_enter() || !mp_client_join(rac4_mp_client(), code)) {
        return 0;
    }

    match.game = (struct mp_advert){0};

    return entering(player, 0);
}

int rac4_mp_match_join2(const struct mp_match_player* player, const uint8_t* rest, size_t size) {
    if (!free_to_enter() || !mp_client_join2(rac4_mp_client(), rest, size)) {
        return 0;
    }

    match.game = (struct mp_advert){0};

    return entering(player, 0);
}

int rac4_mp_match_invited(const struct mp_match_player* player) {
    if (!free_to_enter() || !mp_client_invited(rac4_mp_client())) {
        return 0;
    }

    match.game = (struct mp_advert){0};

    return entering(player, 0);
}

void rac4_mp_match_leave(void) {
    if (match.phase != MATCH_NONE) {
        stop(TROUBLE_NONE, 0);
    }
}

int rac4_mp_match_change(int slot, int team, int skin, int ready) {
    uint8_t body[SLOT_BYTES] = {0};

    if (match.phase != MATCH_STAGING || slot < 0 || slot >= mp_wide_slots() || skin < 0
        || skin >= MP_SKINS || team < 0 || team >= mp_wide_slots()
        || slot_byte(WIDE_GS_CLIENTS, slot) != GREF(int32_t, NET_CLIENT)) {
        return 0;
    }

    match.player.team = team;
    match.player.skin = skin;

    if (is_host()) {
        slot_byte(WIDE_GS_TEAMS, slot) = (uint8_t)team;
        slot_byte(WIDE_GS_SKINS, slot) = (uint8_t)skin;
        slot_byte(WIDE_GS_STATES, slot) = ready ? SLOT_READY : SLOT_JOINED;
        return 1;
    }

    body[0] = (uint8_t)slot;
    body[4] = (uint8_t)team;
    body[5] = (uint8_t)skin;
    memcpy(body + 7, G(mp_wide_at(WIDE_GS_NAMES, slot)), NAME_BYTES - 1);
    memcpy(body + 0x17, G(mp_wide_at(WIDE_GS_CLANS, slot)), CLAN_BYTES - 1);

    /* The host takes the names and colours with any state but ready (0x0015FE78). */
    const int to = mp_client_host(rac4_mp_client());
    const int flags = GREF(uint8_t, NET_FLAGS) | MP_RELIABLE;

    mp_client_send(rac4_mp_client(), flags, to, CHANNEL_SLOT_UPDATE, body, sizeof body);

    if (ready) {
        body[6] = SLOT_READY;
        mp_client_send(rac4_mp_client(), flags, to, CHANNEL_SLOT_UPDATE, body, sizeof body);
    }

    return 1;
}

/* Every guest is ready, and there is one. */
int rac4_mp_match_can_start(void) {
    const gaddr s = settings();
    int others = 0;

    if (match.phase != MATCH_STAGING || !s || !is_host()) {
        return 0;
    }

    for (int i = 0; i < mp_wide_slots(); i++) {
        const int client = slot_byte(WIDE_GS_CLIENTS, i);

        if (client != 0xFF && client != GREF(int32_t, NET_CLIENT)) {
            others++;

            if (slot_byte(WIDE_GS_STATES, i) != SLOT_READY) {
                return 0;
            }
        }
    }

    return others > 0;
}

int rac4_mp_match_start(void) {
    if (!rac4_mp_match_can_start()) {
        return 0;
    }

    const gaddr s = settings();

    /* The server closes the room first, so that nobody comes in between. */
    if (!mp_client_started(rac4_mp_client(), 1)) {
        return 0;
    }

    GREF(int32_t, s + SETTINGS_MAP_AT) = GREF(int32_t, NET_CLOCK) + START_MS;
    GREF(uint8_t, s + SETTINGS_STATES) = SLOT_STARTED;
    func_0015F0D0();

    return 1;
}

enum mp_match_phase rac4_mp_match_phase(void) {
    return match.phase;
}

int rac4_mp_match_trouble(void) {
    const int trouble = match.trouble;

    match.trouble = 0;

    return trouble;
}

int rac4_mp_match_reason(void) {
    return match.reason;
}

int rac4_mp_match_countdown(void) {
    if (match.phase != MATCH_STARTING || !settings()) {
        return -1;
    }

    const int left = GREF(int32_t, settings() + SETTINGS_MAP_AT) - GREF(int32_t, NET_CLOCK);

    return left <= 0 ? 0 : (left + 999) / 1000;
}

int rac4_mp_match_played(int seen) {
    const int fresh = match.played == PLAYED && GREF(int32_t, CURRENT_LEVEL) == 0;

    if (fresh && seen) {
        match.played = PLAYED_AND_SEEN;
    }

    return fresh;
}

void rac4_mp_match_refused(int reason) {
    if (match.phase == MATCH_ENTERING) {
        stop(TROUBLE_REQUEST, reason);
    }
}

void rac4_mp_match_out(int kicked) {
    if (match.phase != MATCH_NONE && kicked) {
        match.trouble = TROUBLE_KICKED;
    }
}
