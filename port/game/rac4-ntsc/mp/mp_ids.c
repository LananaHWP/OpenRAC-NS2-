/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See mp_ids.h. Up to 16 players the game's 4 bits are the player's own number. */
#include <string.h>

#include "mp_ids.h"
#include "mp_protocol.h"

/* Where a player hides in a message. */
enum form {
    FORM_NONE,
    FORM_UID,    /* the top 4 bits of a word that is -1 for nothing */
    FORM_NIBBLE, /* the low 4 bits of a byte */
    FORM_CLIENT, /* the same, and the whole byte is 0xFF for nobody */
    FORM_EVENT   /* bits 10 to 13 of a word: who made the event */
};

static const struct {
    uint8_t channel, form, offset;
} fields[] = {
    {CHANNEL_DAMAGE_EVENT, FORM_UID, 0x0C},
    {CHANNEL_DAMAGE_EVENT, FORM_UID, 0x10},
    {CHANNEL_DAMAGE_EVENT, FORM_UID, 0x14},
    {CHANNEL_VEHICLE_UPDATE, FORM_UID, 0x04},
    {CHANNEL_PLAYER_KILLED, FORM_UID, 0x08},
    {CHANNEL_GUBER_EVENT, FORM_EVENT, 0x00},
    {CHANNEL_GUBER_EVENT, FORM_UID, 0x08},
    {CHANNEL_WEAPON_FIRE, FORM_NIBBLE, 0x02},
    {CHANNEL_WEAPON_FIRE, FORM_UID, 0x08},
    {CHANNEL_KNOCKBACK, FORM_NIBBLE, 0x0D},
    {CHANNEL_JUGGERNAUT, FORM_CLIENT, 0x00},
    {CHANNEL_PLAY_ON_ALONE, FORM_CLIENT, 0x00},
};

#define FIELDS (sizeof fields / sizeof fields[0])

size_t mp_ids_count(int channel) {
    size_t n = 0;

    for (size_t i = 0; i < FIELDS; i++) {
        n += fields[i].channel == channel;
    }

    return n;
}

static int read_field(size_t i, const uint8_t* body) {
    const uint8_t* p = body + fields[i].offset;

    /* A mine's event has flags where a shot has its shooter, and its player in 16 bits. */
    if (fields[i].channel == CHANNEL_DAMAGE_EVENT && body[MINE_KIND] == KIND_MINE
        && fields[i].offset != MINE_GUBER) {
        return MP_NOBODY;
    }

    switch (fields[i].form) {
        case FORM_UID:
            return memcmp(p, "\xFF\xFF\xFF\xFF", 4) ? p[3] >> 4 : MP_NOBODY;
        case FORM_CLIENT:
            return *p == 0xFF ? MP_NOBODY : *p & 0x0F;
        case FORM_EVENT:
            return p[1] >> 2 & 0x0F;
        default:
            return *p & 0x0F;
    }
}

void mp_ids_write(int channel, const uint8_t* body, uint8_t* ids) {
    for (size_t i = 0; i < FIELDS; i++) {
        if (fields[i].channel == channel) {
            *ids++ = (uint8_t)read_field(i, body);
        }
    }
}

int mp_ids_valid(int channel, const uint8_t* body, const uint8_t* ids) {
    for (size_t i = 0; i < FIELDS; i++) {
        if (fields[i].channel != channel) {
            continue;
        }

        if (*ids != read_field(i, body) || (*ids != MP_NOBODY && *ids >= MP_ROOM_LIMIT)) {
            return 0;
        }

        ids++;
    }

    return 1;
}
