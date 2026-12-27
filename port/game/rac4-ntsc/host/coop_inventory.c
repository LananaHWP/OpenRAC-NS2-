/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See coop_inventory.h. An inventory (the decompilation's GadgetBox, 0x12B0 bytes): +1 a level, +0x21
 * eight counts of the alpha mods not on a weapon, +0x2A the post-effect mod, +0x30 the weapons' events
 * (pointers into itself: never copied between inventories), +0xA30 32 weapons of 0x44 bytes: a short
 * level (-1: not had, 0 for V1), a short of ammo, a word of experience, the frame of the last action
 * (not kept), the active post-effect and weapon mods, ten alpha mods and two weapon mods.
 *
 * What travels and is kept, a "pack": the level, the eight counts and the post-effect mod (11 bytes), then
 * each weapon's 0x44 bytes less its action frame (64). */
#include "coop_inventory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop.h"
#include "coop_step.h"
#include "openrac/net_frame.h"
#include "rac4_game.h"
#include "rac4_version.h"
#include "save_format.h"

void func_0054A8B0(gaddr inventory); /* inventory_reset */

#define SAY(...) fprintf(stderr, "[info] rac4: co-op: " __VA_ARGS__)

#define INVENTORIES 0x001D3F90u /* weapon_inventories[10] */
#define INVENTORY_BYTES 0x12B0u
#define INVENTORY_LEVEL 0x1u
#define INVENTORY_MODS 0x21u
#define INVENTORY_POST 0x2Au
#define WEAPONS_AT 0xA30u
#define WEAPON_BYTES 0x44u
#define WEAPONS 32
#define WEAPON_ACTION 0x8u /* the 4 bytes not kept */
#define HERO_INVENTORY 0x26E4u
#define HERO_PLAYER 0x2F10u
/* The save's chunk of the first inventory. */
#define SAVE_CHUNK_INVENTORY 7008

#define HEAD_BYTES 11u
#define KEPT_BYTES (WEAPON_BYTES - 4u)
#define PACK_BYTES (HEAD_BYTES + WEAPONS * KEPT_BYTES)
/* A message carries a part of the weapons; the first part the head too. */
#define PARTS 4
#define PART_WEAPONS (WEAPONS / PARTS)
#define PART 1  /* u8 part, u32 stamp, (head), the part's weapons */
#define HAVE 2  /* host: u32 stamp: the inventory is here whole */
#define AGAIN_MS 1000
#define FILE_MAGIC "OCIV"
#define FILE_VERSION 1u

static struct {
    int begun;
    /* This player's. */
    int have;
    uint8_t own[PACK_BYTES];
    uint32_t stamp;
    int acked; /* the host who has it; -1 for none */
    int64_t sent;
    int in;             /* his own is in the game: from here on the game's is his */
    uint8_t kept[PACK_BYTES];
    char path[1024];
    /* The host's: the inventories that came. */
    struct {
        uint8_t pack[PACK_BYTES];
        uint32_t stamp;
        unsigned parts;
        int whole, put;
    } seat[COOP_SEATS];
} v;

static gaddr inventory_of(int index) {
    return INVENTORIES + (gaddr)index * INVENTORY_BYTES;
}

static void pack_bytes(const uint8_t* inventory, uint8_t out[PACK_BYTES]) {
    out[0] = inventory[INVENTORY_LEVEL];
    memcpy(out + 1, inventory + INVENTORY_MODS, 8);
    memcpy(out + 9, inventory + INVENTORY_POST, 2);

    for (int w = 0; w < WEAPONS; w++) {
        const uint8_t* weapon = inventory + WEAPONS_AT + (size_t)w * WEAPON_BYTES;
        uint8_t* to = out + HEAD_BYTES + (size_t)w * KEPT_BYTES;

        memcpy(to, weapon, WEAPON_ACTION);
        memcpy(to + WEAPON_ACTION, weapon + WEAPON_ACTION + 4, WEAPON_BYTES - WEAPON_ACTION - 4);
    }
}

static int16_t level_in(const uint8_t* pack, int w) {
    const uint8_t* p = pack + HEAD_BYTES + (size_t)w * KEPT_BYTES;

    return (int16_t)(p[0] | p[1] << 8);
}

/* Puts `pack` in the inventory at `to`: its head, and each weapon he has that the first hero's has too
 * (the host's story has it, so the level has what it needs). Others stay as they are. */
static void put(gaddr to, const uint8_t pack[PACK_BYTES]) {
    uint8_t* inventory = (uint8_t*)G(to);
    const uint8_t* first = (const uint8_t*)G(inventory_of(0));

    inventory[INVENTORY_LEVEL] = pack[0];
    memcpy(inventory + INVENTORY_MODS, pack + 1, 8);
    memcpy(inventory + INVENTORY_POST, pack + 9, 2);

    for (int w = 0; w < WEAPONS; w++) {
        uint8_t* weapon = inventory + WEAPONS_AT + (size_t)w * WEAPON_BYTES;
        const uint8_t* from = pack + HEAD_BYTES + (size_t)w * KEPT_BYTES;
        const int16_t story = (int16_t)(first[WEAPONS_AT + (size_t)w * WEAPON_BYTES]
                                        | first[WEAPONS_AT + (size_t)w * WEAPON_BYTES + 1] << 8);
        const int16_t level = level_in(pack, w);

        /* A level of the weapon outside V1 to V10, or one the story has not given yet, is not taken. */
        if (story < 0 || level < 0 || level > 9) {
            continue;
        }

        memcpy(weapon, from, WEAPON_ACTION);
        memcpy(weapon + WEAPON_ACTION + 4, from + WEAPON_ACTION, WEAPON_BYTES - WEAPON_ACTION - 4);
    }
}

/* What the file keeps: the game's, and for a weapon the game does not have now, the file's. */
static void merge(const uint8_t game[PACK_BYTES], const uint8_t old[PACK_BYTES], int had, uint8_t out[PACK_BYTES]) {
    memcpy(out, game, PACK_BYTES);

    for (int w = 0; had && w < WEAPONS; w++) {
        if (level_in(game, w) < 0 && level_in(old, w) >= 0) {
            memcpy(out + HEAD_BYTES + (size_t)w * KEPT_BYTES, old + HEAD_BYTES + (size_t)w * KEPT_BYTES, KEPT_BYTES);
        }
    }
}

/* ---- The player's file ---- */

static int read_file(const char* path, uint8_t out[PACK_BYTES]) {
    uint8_t head[8];
    FILE* file = fopen(path, "rb");
    int ok = 0;

    if (file != NULL) {
        ok = fread(head, 1, 8, file) == 8 && memcmp(head, FILE_MAGIC, 4) == 0
             && (uint32_t)(head[4] | head[5] << 8 | head[6] << 16 | (uint32_t)head[7] << 24) == FILE_VERSION
             && fread(out, 1, PACK_BYTES, file) == PACK_BYTES;
        fclose(file);
    }

    return ok;
}

static void write_file(const char* path, const uint8_t pack[PACK_BYTES]) {
    char part[1100];
    const uint8_t head[8] = {'O', 'C', 'I', 'V', FILE_VERSION, 0, 0, 0};

    if (snprintf(part, sizeof part, "%s.new", path) >= (int)sizeof part) {
        return;
    }

    FILE* file = fopen(part, "wb");

    if (file == NULL) {
        return;
    }

    const int ok = fwrite(head, 1, 8, file) == 8 && fwrite(pack, 1, PACK_BYTES, file) == PACK_BYTES;

    if (fclose(file) != 0 || !ok) {
        remove(part);
        return;
    }

    remove(path);
    rename(part, path);
}

/* The inventory of the player's own save that has been played longest, as a pack. */
static int from_saves(const char* dir, uint8_t out[PACK_BYTES]) {
    uint8_t* save = malloc(RAC4_SAVE_SIZE);
    int32_t best = -1;

    for (int slot = 0; save != NULL && slot < RAC4_SAVE_SLOTS; slot++) {
        char path[1100];
        int32_t level, bolts, seconds;
        uint32_t size = 0, bytes = 0;

        snprintf(path, sizeof path, "%s/%s/save%d.bin", dir, RAC4_SAVE_FOLDER, slot);
        FILE* file = fopen(path, "rb");

        if (file != NULL) {
            size = (uint32_t)fread(save, 1, RAC4_SAVE_SIZE, file);
            fclose(file);
        }
        if (!rac4_save_info(save, size, &level, &bolts, &seconds) || seconds <= best) {
            continue;
        }

        const uint8_t* chunk = openrac_save_chunk(save + 8, RAC4_SAVE_GLOBAL_SIZE, SAVE_CHUNK_INVENTORY, &bytes);

        if (chunk != NULL && bytes == INVENTORY_BYTES && chunk[0] != 0) {
            pack_bytes(chunk, out);
            best = seconds;
        }
    }

    free(save);
    return best >= 0;
}

/* ---- The game ---- */

void coop_inventory_begin(int own, const char* card_dir, int clear) {
    memset(&v, 0, sizeof v);
    v.begun = 1;
    v.acked = -1;
    v.stamp = (uint32_t)openrac_net_ms() * 2246822519u ^ (uint32_t)own * 3266489917u;
    v.stamp |= 1u;

    /* The heroes past the first start from the first's at their level's start, then get their own. */
    for (int i = 1; clear && i < COOP_SEATS; i++) {
        GREF(uint8_t, inventory_of(i)) = 0;
    }

    if (card_dir == NULL || snprintf(v.path, sizeof v.path, "%s/coop-inventory.bin", card_dir) >= (int)sizeof v.path) {
        v.path[0] = 0;
        return;
    }

    v.have = read_file(v.path, v.own) || from_saves(card_dir, v.own);
    memcpy(v.kept, v.own, sizeof v.kept);
    SAY("inventory: seat %d %s\n", own, v.have ? "brings his own" : "has none of his own yet");
}

static void send_parts(int host, coop_inventory_say_fn say) {
    for (int part = 0; part < PARTS; part++) {
        uint8_t message[2 + 4 + HEAD_BYTES + PART_WEAPONS * KEPT_BYTES + 1];
        size_t size = 0;

        message[size++] = COOP_INVENTORY_SAY;
        message[size++] = PART;
        message[size++] = (uint8_t)part;
        memcpy(message + size, &v.stamp, 4);
        size += 4;

        if (part == 0) {
            memcpy(message + size, v.own, HEAD_BYTES);
            size += HEAD_BYTES;
        }

        memcpy(message + size, v.own + HEAD_BYTES + (size_t)part * PART_WEAPONS * KEPT_BYTES, PART_WEAPONS * KEPT_BYTES);
        size += PART_WEAPONS * KEPT_BYTES;
        say(host, message, size);
    }
}

void coop_inventory_tick(int own, int host, coop_inventory_say_fn say) {
    const int64_t now = openrac_net_ms();

    /* Seat 0's hero has the save's, and a player with none of his own plays with what he gets. */
    if (!v.begun || !v.have || own <= 0 || own >= COOP_SEATS) {
        return;
    }
    /* A host past the first seat puts his own in himself. */
    if (own == host) {
        if (!v.seat[own].whole || v.seat[own].stamp != v.stamp) {
            memcpy(v.seat[own].pack, v.own, PACK_BYTES);
            v.seat[own].stamp = v.stamp;
            v.seat[own].whole = 1;
            v.seat[own].put = 0;
        }
        return;
    }
    if (v.acked == host || now - v.sent < AGAIN_MS) {
        return;
    }

    v.sent = now;
    send_parts(host, say);
}

int coop_inventory_message(int from, int own, int host, const uint8_t* p, size_t size, coop_inventory_say_fn say) {
    if (size < 2 || p[0] != COOP_INVENTORY_SAY) {
        return 0;
    }

    uint32_t stamp;

    if (p[1] == HAVE && size == 6 && from == host) {
        memcpy(&stamp, p + 2, 4);
        v.acked = stamp == v.stamp ? host : v.acked;
        return 1;
    }

    const size_t weapons = PART_WEAPONS * KEPT_BYTES;

    /* Only the host takes them, and only for a seat past the first. */
    if (p[1] != PART || size < 7 || own != host || from <= 0 || from >= COOP_SEATS || p[2] >= PARTS
        || size != 7 + (p[2] == 0 ? HEAD_BYTES : 0) + weapons) {
        return 1;
    }

    memcpy(&stamp, p + 3, 4);

    if (v.seat[from].stamp != stamp) {
        v.seat[from].stamp = stamp;
        v.seat[from].parts = 0;
        v.seat[from].whole = v.seat[from].put = 0;
    }

    const uint8_t* body = p + 7;

    if (p[2] == 0) {
        memcpy(v.seat[from].pack, body, HEAD_BYTES);
        body += HEAD_BYTES;
    }

    memcpy(v.seat[from].pack + HEAD_BYTES + (size_t)p[2] * weapons, body, weapons);
    v.seat[from].parts |= 1u << p[2];

    if (v.seat[from].parts != (1u << PARTS) - 1u) {
        return 1;
    }

    uint8_t have[6] = {COOP_INVENTORY_SAY, HAVE};

    memcpy(have + 2, &stamp, 4);
    say(from, have, sizeof have);

    if (v.seat[from].whole) {
        return 1;
    }

    v.seat[from].whole = 1;
    SAY("inventory: seat %d's is here\n", from);
    return 2;
}

int coop_inventory_waiting(unsigned seats) {
    for (int i = 1; i < COOP_SEATS; i++) {
        if ((seats >> i & 1u) && v.seat[i].whole && !v.seat[i].put && GREF(uint8_t, inventory_of(i)) != 0) {
            return 1;
        }
    }

    return 0;
}

void coop_inventory_meet_as_host(unsigned seats, int own) {
    (void)own;

    for (int i = 1; i < COOP_SEATS; i++) {
        /* A seat whose inventory is here and not in yet, and whose hero's is his own. */
        if (!(seats >> i & 1u) || !v.seat[i].whole || v.seat[i].put || GREF(uint8_t, inventory_of(i)) == 0) {
            continue;
        }

        put(inventory_of(i), v.seat[i].pack);
        v.seat[i].put = 1;
        SAY("inventory: seat %d's own is in\n", i);
    }
}

/* Whether this player's own is what the game has: each weapon he brings, as he brought it. */
static int own_is_in(int own) {
    uint8_t game[PACK_BYTES];
    const uint8_t* first = (const uint8_t*)G(inventory_of(0));

    pack_bytes((const uint8_t*)G(inventory_of(own)), game);

    for (int w = 0; w < WEAPONS; w++) {
        const int16_t story = (int16_t)(first[WEAPONS_AT + (size_t)w * WEAPON_BYTES]
                                        | first[WEAPONS_AT + (size_t)w * WEAPON_BYTES + 1] << 8);
        const int16_t level = level_in(v.own, w);
        const size_t at = HEAD_BYTES + (size_t)w * KEPT_BYTES;

        if (story >= 0 && level >= 0 && level <= 9 && memcmp(game + at, v.own + at, KEPT_BYTES) != 0) {
            return 0;
        }
    }

    return 1;
}

void coop_inventory_met(int own) {
    if (!v.begun || v.in || own <= 0 || own >= COOP_SEATS || GREF(uint8_t, inventory_of(own)) == 0) {
        return;
    }

    /* Without one of his own, the one he plays with from now on becomes his. */
    v.in = !v.have || own_is_in(own);

    if (v.in) {
        SAY("inventory: seat %d plays with his own\n", own);
    }
}

void coop_inventory_keep(int own, int last) {
    uint8_t game[PACK_BYTES], keep[PACK_BYTES];

    if (!v.in || v.path[0] == 0 || own <= 0 || own >= COOP_SEATS || !rac4_coop_on()
        || GREF(uint8_t, inventory_of(own)) == 0) {
        return;
    }

    pack_bytes((const uint8_t*)G(inventory_of(own)), game);
    merge(game, v.kept, v.have, keep);

    if (memcmp(keep, v.kept, PACK_BYTES) == 0 && v.have) {
        return;
    }

    write_file(v.path, keep);
    memcpy(v.kept, keep, PACK_BYTES);
    SAY("inventory: seat %d's file follows his hero%s\n", own, last ? " (the game ends)" : "");
    v.have = 1;
}

void coop_inventory_attach(gaddr hero) {
    if (!rac4_coop_on() || hero == 0) {
        return;
    }

    const int32_t index = GREF(int32_t, hero + HERO_PLAYER);

    if (index < 1 || index >= COOP_SEATS) {
        return;
    }

    const gaddr inventory = inventory_of(index);

    /* A new one: emptied as the game empties one (its events point into itself), then the first hero's
     * weapons, which the save gave. */
    if (GREF(uint8_t, inventory) == 0) {
        uint8_t first[PACK_BYTES];

        func_0054A8B0(inventory);
        pack_bytes((const uint8_t*)G(inventory_of(0)), first);
        put(inventory, first);
        GREF(uint8_t, inventory) = 1;
        SAY("inventory: hero %d gets an inventory of his own\n", (int)index);
    }

    GREF(gaddr, hero + HERO_INVENTORY) = inventory;
}

/* 0x00527050: hero_init_inventory. */
void func_00527050__hooked(gaddr hero);

void func_00527050(gaddr hero) {
    func_00527050__hooked(hero);
    coop_inventory_attach(hero);
}
