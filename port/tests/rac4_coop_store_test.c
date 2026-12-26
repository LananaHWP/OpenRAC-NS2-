/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_store.h"
#include "rac4_game.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "coop_store:%d: %s\n", __LINE__, #x); exit(1); } } while (0)

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = GUEST_RAM_SIZE;
gaddr openrac_relocate_low = 0x21E180, openrac_relocate_high = 0x780000;

gaddr openrac_relocate_data(gaddr at) {
    return at + 0x5C00;
}

/* A snapshot includes both the site map and these guest bytes. Put a canary at either end
 * of every allocation, including the records the host module uses internally. */
enum { ARENA = 0x1800000, ROOM = 0x10000, COUNT = 0x10000 };
struct Sites {
    uint64_t key[64];
    gaddr at[64];
    uint32_t size[64], used, end;
};
static struct Sites sites, saved;
static unsigned char checkpoint[ROOM];

gaddr openrac_guest_static_site(uint32_t size, uint64_t key, int* fresh) {
    for (unsigned i = 0; i < sites.used; ++i) {
        if (sites.key[i] == key) {
            CHECK(sites.size[i] == size);
            *fresh = 0;
            return sites.at[i];
        }
    }
    unsigned i = sites.used++;
    CHECK(i < 64);
    sites.key[i] = key;
    sites.size[i] = size;
    sites.at[i] = ARENA + sites.end + 16;
    sites.end += ((size + 15) & ~15u) + 32;
    CHECK(sites.end <= ROOM);
    *fresh = 1;
    return sites.at[i];
}

static void guards(void) {
    for (unsigned i = 0; i < sites.used; ++i) {
        CHECK(GREF(uint8_t, sites.at[i] - 1) == 0xDA);
        CHECK(GREF(uint8_t, sites.at[i] + sites.size[i]) == 0xDA);
    }
}

static void save(void) {
    guards();
    saved = sites;
    memcpy(checkpoint, G(ARENA), ROOM);
}

static void restore(void) {
    guards();
    memset(G(ARENA), 0xDA, ROOM);
    sites = saved;
    memcpy(G(ARENA), checkpoint, ROOM);
    guards();
}

static void start(int n) {
    memset(&sites, 0, sizeof sites);
    memset(G(ARENA), 0xDA, ROOM);
    GREF(gaddr, 0x21DDA4) = COUNT;
    GREF(int, COUNT) = n;
    RAC4_HERE(int, MULTIPLAYER) = 0;
    RAC4_HERE(int, COOPERATIVE) = n > 1;
    rac4_coop_store_install();
}

/* Check every byte in each row, the unused seat and the two neighboring objects. */
typedef gaddr (*Lookup)(gaddr, int);
static void rows(int n, Lookup lookup, gaddr base, unsigned stride) {
    unsigned char disc[0x540];
    const unsigned size = 2 * stride;
    CHECK(size <= sizeof disc);
    memset(G(base - 1), 0xBC, size + 2);
    for (int i = 0; i < n; ++i) {
        const gaddr at = lookup(base, i);
        if (i < 2) {
            CHECK(at == base + (unsigned)i * stride);
        } else {
            CHECK(at >= ARENA && at < ARENA + ROOM);
        }
        memset(G(at), 1 + i, stride);
    }
    memcpy(disc, G(base), size);
    save();
    for (int i = 0; i < n; ++i) {
        memset(G(lookup(base, i)), 0, stride);
    }
    for (int i = 0; i < n; ++i) {
        CHECK(GREF(uint8_t, lookup(base, i)) == 0);
    }
    memcpy(G(base), disc, size);
    restore();
    for (int i = 0; i < n; ++i) {
        for (unsigned j = 0; j < stride; ++j) {
            CHECK(GREF(uint8_t, lookup(base, i) + j) == 1 + i);
        }
    }
    CHECK(GREF(uint8_t, base - 1) == 0xBC && GREF(uint8_t, base + size) == 0xBC);
    if (n == 1) CHECK(GREF(uint8_t, base + stride) == 0xBC);
    if (n == 3) CHECK(GREF(uint8_t, lookup(base, 2) + stride) == 0);
    if (n > 2) CHECK(!lookup(base, n) && !lookup(base, -1));
}

static void history(int n) {
    const gaddr base = OPENRAC_DATA(0x242080);
    rows(n, game_coop_history, base, 0x110);
    for (int i = 0; i < n; ++i) {
        CHECK(rac4_coop_history(i) == game_coop_history(base, i));
    }
    game_coop_level();
    if (n > 2) CHECK(GREF(int, rac4_coop_history(n - 1) + 0x104) == 0);
    CHECK(GREF(uint8_t, base + 0x220) == 0xBC);
}

static void weapons(int n) {
    const gaddr words = 0x220690, starts = PROGRESS + 0x27;
    rows(n, game_coop_weapon, words, 4);
    rows(n, game_coop_start, starts, 1);
    GREF(uint32_t, starts + 2) = 0x06050403;
    for (int i = 0; i < n; ++i) {
        GREF(int, game_coop_weapon(words, i)) = 3 + i;
        GREF(uint8_t, game_coop_start(starts, i)) = 3 + i;
    }
    CHECK(game_coop_limit(10) == (n > 2 ? n : 10));
    save();
    CHECK(game_coop_forget(words, starts, n + 2) == (n > 2));
    if (n > 2) {
        CHECK(GREF(int, game_coop_weapon(words, n - 1)) == 2);
        CHECK(GREF(uint8_t, game_coop_start(starts, n - 1)) == 2);
    }
    game_coop_progress();
    if (n > 2) CHECK(!GREF(int, game_coop_weapon(words, 2)) && !GREF(uint8_t, game_coop_start(starts, 2)));
    CHECK(GREF(uint32_t, starts + 2) == 0x06050403);
    restore();
    CHECK(GREF(int, game_coop_weapon(words, n - 1)) == n + 2);
    CHECK(GREF(uint8_t, game_coop_start(starts, n - 1)) == n + 2);
}

static void stats(int n) {
    const gaddr base = 0x20B480;
    rows(n, game_coop_stats, base, 0x2A0);
    CHECK(game_coop_stat_slot(n - 1));
    CHECK(!game_coop_stat_slot(4));
    if (n > 2) CHECK(!game_coop_stat_slot(-1) && !game_coop_stat_slot(n));
    game_coop_compare();
    CHECK(!game_coop_changed(0, 0));
    save();
    if (n > 2) {
        const gaddr last = game_coop_stats(base, n - 1);
        GREF(int, last + 0xB4)++;
        GREF(int, last + 0x218)++;
        CHECK(game_coop_changed(0xB4, 0xB4));
        CHECK(game_coop_changed(0x21C, 0x218));
        CHECK(!game_coop_changed(0x218, 0x21C));
        CHECK(!game_coop_changed(0, 0));
        game_coop_compare();
        CHECK(!game_coop_changed(0xB4, 0xB4));
    }
    restore();
    CHECK(!game_coop_changed(0xB4, 0xB4));
    for (int i = 0; i < n; ++i) GREF(int, game_coop_stats(base, i) + 0xBC) = i;
    const int sum = n == 4 ? 5 : n == 3 ? 2 : 0;
    CHECK(game_coop_sum(base + 0xBC) == sum);
    game_coop_backup(0);
    game_coop_progress();
    CHECK(game_coop_sum(base + 0xBC) == 0);
    game_coop_backup(1);
    CHECK(game_coop_sum(base + 0xBC) == sum);
    CHECK(GREF(uint8_t, base + 0x540) == 0xBC);
    CHECK(GREF(uint8_t, game_coop_start(PROGRESS + 0x27, n - 1)) == n + 2);
}

int main(void) {
    openrac_guest_base = calloc(1, GUEST_RAM_SIZE);
    CHECK(openrac_guest_base);
    for (int n = 1; n <= 4; ++n) {
        start(n);
        history(n);
        weapons(n);
        stats(n);
        guards();
        if (n <= 2) CHECK(!sites.used);
        RAC4_HERE(int, MULTIPLAYER) = 1;
        CHECK(game_coop_history(0x4000, 3) == 0x4330);
    }
    free(openrac_guest_base);
    puts("rac4 coop store ok");
    return 0;
}
