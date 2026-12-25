/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The game trusts its messages: it indexes its hero, slot and moby tables with bytes of them
 * (hero_by_player[data[0]], settings[message]), and copies names without an end. Every message of
 * another player is checked here first: its exact size, the ids it indexes with, whether its sender
 * may speak for them, and the numbers that go into positions. */
#include "mp_validate.h"

#include <string.h>

#include "mp_protocol.h"

static const struct rac4_mp_map maps[MP_MAPS] = {
    {41, "Battledome Tower"},
    {42, "Catacrom Graveyard"},
    {44, "Sarathos Swamp"},
    {45, "Dark Cathedral"},
    {46, "Temple of Shaar"},
    {47, "Valix Lighthouse"},
    {48, "Mining Facility"},
    {50, "Torval Ruins"},
    {51, "Tempus Station"},
    {53, "Maraxus Prison"},
    {54, "Ghost Station"},
};

/* The split-screen programs' distance from the maps' own. */
#define SPLIT_SCREEN 20

const struct rac4_mp_map* rac4_mp_map(int n) {
    return n >= 0 && n < MP_MAPS ? &maps[n] : NULL;
}

int rac4_mp_level(int level, int locals) {
    if (locals < 1 || locals > MP_LOCAL_MAX) {
        return 0;
    }

    for (int i = 0; i < MP_MAPS; i++) {
        if (maps[i].level == level) {
            return level + (locals > 1 ? SPLIT_SCREEN : 0);
        }
    }

    return 0;
}

static uint32_t le32(const uint8_t* p) {
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* Whether `count` floats at `p` are numbers: an exponent of all ones is infinity or none. */
static int finite(const uint8_t* p, int count) {
    for (int i = 0; i < count; i++) {
        if ((le32(p + 4 * i) & 0x7F800000u) == 0x7F800000u) {
            return 0;
        }
    }

    return 1;
}

static int terminated(const uint8_t* p, size_t size) {
    return memchr(p, 0, size) != NULL;
}

/* Whether the game slot is the sender's. */
static int owns(const struct mp_sender* from, unsigned slot) {
    return slot < MP_ROOM_MAX && (from->slots >> slot & 1);
}

/* Reads `count` bits, the highest first, as 0x006F7110 does. -1 past the end. */
static int take_bits(const uint8_t* p, size_t size, size_t* at, int count) {
    int value = 0;

    if (*at + (size_t)count > size * 8) {
        return -1;
    }

    while (count--) {
        value = value << 1 | (p[*at / 8] >> (7 - *at % 8) & 1);
        ++*at;
    }

    return value;
}

/* The walk of 0x006F75F0. Each of four button words that changed (a mask in the top four bits of
 * word 0x14) is up to three flips of 5 bits, the fifth saying it is the last, or the whole word in
 * the 19 bits from where the flips began. */
size_t mp_pad_bytes(const uint8_t* body, size_t size) {
    if (size < PLAYER_STREAM_HEAD + 8) {
        return 0;
    }

    const uint8_t* bits = body + PLAYER_STREAM_HEAD + 8;
    const size_t room = size - PLAYER_STREAM_HEAD - 8;
    const unsigned mask = le32(body + 0x14) >> 28;
    size_t at = 0;

    for (int word = 0; word < 4; word++) {
        if (!(mask >> word & 1)) {
            continue;
        }

        const size_t start = at;
        int last = 0;

        for (int flip = 0; flip < 3 && !last; flip++) {
            if (take_bits(bits, room, &at, 4) < 0 || (last = take_bits(bits, room, &at, 1)) < 0) {
                return 0;
            }
        }

        if (!last) {
            at = start + 19;
        }

        if (at > room * 8) {
            return 0;
        }
    }

    return 8 + (at + 7) / 8;
}

static int stream_valid(const uint8_t* body, size_t size) {
    const size_t pad = mp_pad_bytes(body, size);
    const size_t tail = pad && (le32(body + 0x14) & 0x01000000u) ? PLAYER_STREAM_EXTENSION : 0;

    return pad && size == PLAYER_STREAM_HEAD + pad + tail;
}

static int join_request_valid(const uint8_t* body, const struct mp_sender* from) {
    const uint32_t players = le32(body);

    /* 0x00160068 adds the two counts and writes a kept place for each of the second. */
    return !from->host && players >= 1 && players <= MP_LOCAL_MAX
           && le32(body + 0x0C) <= MP_ROOM_MAX - players && terminated(body + 0x30, 16)
           && terminated(body + 0x40, 16) && terminated(body + 0x50, 5);
}

static int slot_update_valid(const uint8_t* body, const struct mp_sender* from) {
    /* The host tells another console about its slot; anybody else speaks for a slot of their own. */
    return le32(body) < MP_ROOM_MAX && (from->host || owns(from, le32(body)))
           && body[6] <= SLOT_LOADED && terminated(body + 7, 16) && terminated(body + 0x17, 5);
}

static int join_answer_valid(const uint8_t* body, const struct mp_sender* from) {
    const uint32_t answer = le32(body);

    if (!from->host || answer < JOIN_ACCEPTED || answer > JOIN_REFUSED_ACCOUNT
        || body[4] >= MP_ROOM_MAX) {
        return 0;
    }

    for (int i = 0; i < MP_ROOM_MAX; i++) {
        if (!terminated(body + 5 + i * 16, 16) || !terminated(body + 0xA5 + i * 8, 8)) {
            return 0;
        }
    }

    return 1;
}

int mp_message_valid(int channel, const uint8_t* body, size_t size, const struct mp_sender* from) {
    if (from->client < 0 || from->client >= MP_ROOM_MAX || size == 0) {
        return 0;
    }

    switch (channel) {
        case CHANNEL_PLAYER_STATE_CHANGE:
            return size == 0x1C && owns(from, body[0]);
        case CHANNEL_DAMAGE_EVENT:
            return size == 0x1C;
        case CHANNEL_PROXIMITY_TRIGGER:
            return size == 3;
        case CHANNEL_VEHICLE_UPDATE:
            /* Another type of guber than the vehicles' is no vehicle's state. */
            return size == (body[0] & 4 ? 0x12u : 0x18u) && (body[7] & 0x0F) == 2;
        case CHANNEL_PLAYER_KILLED:
            return size == 0x18;
        case CHANNEL_MATCH_STATE:
            return size == MATCH_STATE_BYTES && from->host;
        case CHANNEL_PLAYER_STATE_STREAM:
            return stream_valid(body, size);
        case CHANNEL_PLAYER_SPAWN:
            return size == 0x20 && owns(from, body[0]);
        case CHANNEL_OBJECT_LINK:
            /* The binding also holds it against the map's mobys. */
            return size == 8 && le32(body) < 0x10000;
        case CHANNEL_GUBER_EVENT:
            return size >= 12 && size == 12 + (le32(body) >> 4 & 0x3F);
        case CHANNEL_WEAPON_FIRE:
            return size == 0x28 && owns(from, body[2] & 0x0F);
        case CHANNEL_KNOCKBACK:
            /* It names who is pushed, who need not be the sender's. */
            return size == 0x10 && (body[0x0D] & 0x0F) < MP_ROOM_MAX && finite(body, 3);
        case CHANNEL_JUGGERNAUT:
            return size == 1 && (body[0] == 0xFF || (body[0] & 0x0F) < MP_ROOM_MAX);
        case CHANNEL_PLAY_ON_ALONE:
            return size == 1 && from->host && (body[0] == 0xFF || (body[0] & 0x0F) < MP_ROOM_MAX);
        case CHANNEL_ROOM_JOIN_REQUEST:
            return size == 0x58 && join_request_valid(body, from);
        case CHANNEL_SLOT_UPDATE:
            return size == 0x20 && slot_update_valid(body, from);
        case CHANNEL_ROOM_JOIN_ANSWER:
            return size == 0xF8 && join_answer_valid(body, from);
        case CHANNEL_TALKING_FLAG:
            return size == 4 && le32(body) <= 1;
        case CHANNEL_MATCH_RULES:
            return size == 0x58 && from->host;
        default:
            return 0;
    }
}

static int settings_valid(const uint8_t* data) {
    for (int i = 0; i < MP_ROOM_MAX; i++) {
        const unsigned client = data[SETTINGS_CLIENTS + i];
        const unsigned team = data[SETTINGS_TEAMS + i];

        if (!terminated(data + SETTINGS_NAMES + i * 16, 16)
            || !terminated(data + SETTINGS_CLANS + i * 8, 8)
            || (client != 0xFF && client >= MP_ROOM_MAX) || (team != 0xFF && team >= MP_ROOM_MAX)
            || data[SETTINGS_STATES + i] > SLOT_LOADED) {
            return 0;
        }
    }

    return data[SETTINGS_PLAYERS] <= MP_ROOM_MAX && data[SETTINGS_MODE] < MP_MODES
           && finite(data + SETTINGS_RANKS, 2 * MP_ROOM_MAX);
}

int mp_object_valid(int type, const uint8_t* data, size_t size, const struct mp_sender* from) {
    if (type == OBJECT_GAME_SETTINGS) {
        return size == GAME_SETTINGS_BYTES && from->host && settings_valid(data);
    }

    return type == OBJECT_PLAYER_DATA && size == PLAYER_DATA_BYTES
           && owns(from, le32(data + PLAYER_SLOT));
}
