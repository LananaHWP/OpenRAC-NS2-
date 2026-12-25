/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's play calls, tools and saves with no disc: a hero, a moby table and a save written
 * here as the game's code lays them out, read by host/play.c, host/tools.c and save_format.h. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "../game/rac4-ntsc/host/rac4_game.h"
#include "../game/rac4-ntsc/host/save_format.h"

void rac4_play_host_install(void);
void rac4_play_install(void);
void rac4_tools_install(void);

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;
gaddr openrac_relocate_low, openrac_relocate_high;
const openrac_game_info openrac_game = {.frame_rate = 60};
const openrac_game_play* openrac_game_play_host;
const openrac_front_end* openrac_game_front_end;
const openrac_game_tools* openrac_game_tools_host;
int (*openrac_game_mode)(uint32_t* mode);
int (*openrac_game_skip_buttons)(void);
void (*openrac_game_skip)(void);
int (*openrac_game_hero_position)(float xyz[3]);
int (*openrac_game_hero)(float position[3], float rotation[3], int32_t* state);
int (*openrac_game_bolts)(void);
int (*openrac_game_flight)(void);
int (*openrac_game_loading_draws_world)(void);
void (*openrac_game_on_frame)(unsigned frame);
int (*openrac_game_touch)(const char** context, const char* hints[OPENRAC_TOUCH_HINTS_MAX]);

static int overlay = OPENRAC_OVERLAY_EXE;
static int asked = -1;
static gaddr killed;
static uint32_t loads;

static void check(int ok, int line) {
    if (!ok) {
        fprintf(stderr, "rac4 play check failed at line %d\n", line);
        exit(1);
    }
}

#define CHECK(value) check((value), __LINE__)

gaddr openrac_relocate_code(gaddr address) {
    return address;
}

gaddr openrac_relocate_data(gaddr address) {
    return address;
}
gaddr openrac_guest_static(uint32_t size) {
    (void)size;
    return 0x00900000u;
}
int openrac_game_loaded_overlay(void) {
    return overlay;
}
int rac4_touch(const char** context, const char* hints[OPENRAC_TOUCH_HINTS_MAX]);
int rac4_touch(const char** context, const char* hints[OPENRAC_TOUCH_HINTS_MAX]) {
    *context = "foot";
    hints[0] = NULL;
    return 0;
}
uint32_t rac4_program_loads(void) {
    return loads;
}
int rac4_start_level(int level) {
    asked = level;
    return 1;
}
void func_0046BDD0(gaddr moby) {
    killed = moby;
}

/* The inventory's own routines, in short. */
void func_00548DF8(int inventory, int item, int level, int keep_ammo, int unslotted) {
    (void)keep_ammo, (void)unslotted;
    GREF(int16_t, (gaddr)inventory + 0xA30u + 0x44u * (gaddr)item) = (int16_t)level;
}
void func_00547DC8(gaddr inventory, int item, int ammo) {
    GREF(int16_t, inventory + 0xA32u + 0x44u * (gaddr)item) = (int16_t)ammo;
}
short func_00547E30(int inventory, int item) {
    (void)inventory;
    return (short)(100 + item);
}
void func_0051FDC0(
    gaddr hero,
    gaddr position,
    gaddr rotation,
    int state,
    int reset_camera,
    int clear_pad,
    int extra,
    int drop
) {
    (void)state, (void)reset_camera, (void)clear_pad, (void)extra, (void)drop;
    memcpy(G(hero + HERO_POSITION), G(position), 16);
    memcpy(G(hero + HERO_ROTATION), G(rotation), 16);
}

#define HERO 0x00B00000u
#define INVENTORY 0x001D3F90u
#define MOBYS 0x00C00000u

static void a_level(void) {
    overlay = 1;
    GREF(int32_t, CURRENT_LEVEL) = 21; /* the station for two, whose program is level 1's */
    GREF(int32_t, GAME_MODE) = MODE_PLAY;
    GREF(gaddr, HERO_POINTERS) = HERO;
    GREF(gaddr, HERO + HERO_INVENTORY) = INVENTORY;
    GREF(float, HERO + HERO_HEALTH) = 12.0f;
    GREF(float, HERO + HERO_MAX_HEALTH) = 50.0f;
    GREF(int32_t, HERO + HERO_HELD) = 5;

    /* Four mobys: two placed, one of them dead, the hero's and another the game made. */
    GREF(gaddr, 0x002213F4u) = MOBYS;
    GREF(gaddr, 0x0022140Cu) = MOBYS + 0x200u;
    GREF(gaddr, 0x00221410u) = MOBYS + 0x400u;
    GREF(int16_t, MOBYS + 0xB2u) = 40;
    GREF(uint8_t, MOBYS + 0x20u) = 0xFD;
    GREF(int16_t, MOBYS + 0x100u + 0xB2u) = 41;
    GREF(int16_t, MOBYS + 0x100u + MOBY_OCLASS) = 0x2075;
    GREF(gaddr, HERO + HERO_MOBY) = MOBYS + 0x200u;
    GREF(int16_t, MOBYS + 0x200u + 0xB2u) = 77;

    /* An inventory with nothing in it. */
    for (int i = 0; i < 32; ++i) {
        GREF(int16_t, INVENTORY + 0xA30u + 0x44u * (gaddr)i) = -1;
    }
}

static void test_play(void) {
    const openrac_game_play* p = openrac_game_play_host;
    int32_t level = 9;

    CHECK(p->phase(&level) == OPENRAC_GAME_PHASE_FRONT_END && level == -1);
    CHECK(p->mobys(NULL, 0) == 0 && p->hero_moby() == 0);
    CHECK(!p->travel(2));
    CHECK(p->start(0, NULL, 0) && asked == 1);
    CHECK(!p->start(3, NULL, 0) && !p->start(42, NULL, 0));

    /* On the way to a level. */
    GREF(int32_t, CHANGE_PENDING) = 1;
    GREF(int32_t, CHANGE_TO) = 5;
    CHECK(p->phase(&level) == OPENRAC_GAME_PHASE_LOADING && level == 5);
    GREF(int32_t, CHANGE_PENDING) = 0;

    a_level();
    CHECK(p->phase(&level) == OPENRAC_GAME_PHASE_PLAYING && level == 21);
    GREF(int32_t, GAME_MODE) = MODE_SCENE;
    CHECK(openrac_game_skip_buttons() == 0x0008);
    CHECK(p->phase(NULL) == OPENRAC_GAME_PHASE_SCENE);
    GREF(int32_t, GAME_MODE) = MODE_PAUSE;
    CHECK(openrac_game_skip_buttons() == 0);
    CHECK(p->phase(NULL) == OPENRAC_GAME_PHASE_MENU);
    GREF(int32_t, GAME_MODE) = MODE_PLAY;
    CHECK(p->travel(4) && asked == 4);
    CHECK(!p->travel(41));

    openrac_game_moby_state states[4];

    CHECK(p->mobys(states, 4) == 3);
    CHECK(states[0].slot == 1 && states[0].key == 41 && states[0].oclass == 0x2075);
    CHECK(states[1].slot == 2 && states[1].key == -1);
    CHECK(p->moby_slot(41) == 1 && p->moby_slot(40) == -1 && p->moby_slot(77) == -1);
    CHECK(p->moby_at(0) == 0 && p->moby_at(1) == MOBYS + 0x100u && p->moby_at(4) == 0);
    CHECK(p->moby_at(0x7FFFFFFF) == 0 && p->hero_slot() == 2);
    p->moby_kill(MOBYS + 0x200u);
    CHECK(killed == 0);
    p->moby_kill(MOBYS + 0x100u);
    CHECK(killed == MOBYS + 0x100u);

    /* A step of 1/60 unit a frame is a unit a second. */
    openrac_game_pose pose;

    openrac_game_on_frame(0);
    GREF(float, MOBYS + 0x200u + 0x10u) += 1.0f / 60.0f;
    openrac_game_on_frame(1);
    CHECK(p->hero_pose(&pose) && pose.velocity[0] > 0.99f && pose.velocity[0] < 1.01f);
    CHECK(pose.health == 12 && pose.item == 5 && pose.level == 21);
}

static void test_tools(void) {
    const openrac_game_tools* t = openrac_game_tools_host;
    const float there[3] = {10.0f, 20.0f, 30.0f};
    float xyz[3];
    char text[1024];

    CHECK(t->teleport(there) && openrac_game_hero_position(xyz) && xyz[2] == 30.0f);
    t->heal();
    CHECK(GREF(float, HERO + HERO_HEALTH) == 50.0f);
    CHECK(t->give("bolts:1234") == 1 && openrac_game_bolts() == 1234);
    CHECK(t->give("3") == 1 && t->give("3") == 0 && t->give("99") == -1 && t->give("x") == -1);
    CHECK(t->give("all") == 9);
    CHECK(GREF(int16_t, INVENTORY + 0xA32u + 0x44u * 10u) == 110);
    CHECK(t->state_json(text, sizeof text) == (int)strlen(text));
    CHECK(strstr(text, "\"held_item\":5") != NULL && strstr(text, "\"15\":[1,115]") != NULL);
    /* However small the room, the text ends inside it. */
    for (int size = 1; size < 400; ++size) {
        memset(text, 'x', sizeof text);
        CHECK(t->state_json(text, size) <= size - 1 && memchr(text, 0, (size_t)size) != NULL);
        CHECK(text[size] == 'x');
    }

    /* The hero's own mobys: his body, then what he holds, once each. */
    gaddr found[4];

    GREF(gaddr, HERO + HERO_SLOTS) = MOBYS + 0x100u;
    GREF(gaddr, HERO + HERO_SLOTS + 0x50u) = MOBYS + 0x100u;
    CHECK(openrac_game_front_end->hero_mobys(found, 4) == 2);
    CHECK(found[0] == MOBYS + 0x200u && found[1] == MOBYS + 0x100u);
}

/* A loading screen draws its pack's world, but for the pictures; play draws the level. */
static void test_loading_world(void) {
    const gaddr pack = 0x001DFC4Eu;

    GREF(int16_t, pack) = 1;
    CHECK(openrac_game_flight() < 0);
    GREF(int32_t, GAME_MODE) = 6;
    CHECK(openrac_game_flight() == 0 && openrac_game_loading_draws_world());
    GREF(int16_t, pack) = 3;
    CHECK(openrac_game_flight() == 0 && !openrac_game_loading_draws_world());
    GREF(int16_t, pack) = -1;
    CHECK(openrac_game_flight() < 0);
    GREF(int32_t, GAME_MODE) = MODE_PLAY;
}

/* ---- The save ---- */

static uint8_t save[RAC4_SAVE_SIZE + 4];

static void put(uint8_t* at, uint32_t v) {
    memcpy(at, &v, sizeof v);
}

/* The tables' chunks, {id, size}, in the order the game packs them (0x003D80F0). */
static const int32_t chunks[][2] = {
    {0, 0x4},       {39, 0x3C},      {3, 0x4},       {4, 0x8},      {1003, 0x4},   {7016, 0x4},
    {5, 0xC},       {7, 0xE},        {37, 0xE},      {8, 0x3C},     {7008, 0x12B0}, {16, 0x61D4},
    {17, 0xC0},     {18, 0xF0},      {38, 0xC4},     {7015, 0x28},  {43, 0x100},   {1005, 0x4},
    {1010, 0x1068}, {1011, 0x4},     {7010, 0x14},   {7011, 0x11},  {7012, 0x4},   {7013, 0x9},
    {7014, 0x28},   {7017, 0x540},   {7018, 0x8},    {7019, 0xF0},  {7020, 0x30},
};

static void seal(uint8_t* section, uint32_t size) {
    put(section, size - 8u);
    put(section + 4, openrac_save_crc16(section + 8, size - 8u, RAC4_SAVE_GLOBAL_SIZE));
}

static void a_save(int32_t level) {
    uint8_t* at = save;

    memset(save, 0, sizeof save);
    put(at, RAC4_SAVE_GLOBAL_SIZE);
    put(at + 4, RAC4_SAVE_LEVEL_SIZE);
    at += 16;

    for (unsigned i = 0; i < sizeof chunks / sizeof chunks[0]; ++i) {
        put(at, (uint32_t)chunks[i][0]);
        put(at + 4, (uint32_t)chunks[i][1]);

        if (chunks[i][0] == RAC4_SAVE_CHUNK_LEVEL) {
            put(at + 8, (uint32_t)level);
        } else if (chunks[i][0] == RAC4_SAVE_CHUNK_PROGRESS) {
            put(at + 8, 54321);
        } else if (chunks[i][0] == RAC4_SAVE_CHUNK_TIME) {
            put(at + 8, 7200u * 60u);
        }

        at += 8 + ((chunks[i][1] + 3) & ~3);
    }

    put(at, (uint32_t)-1);
    CHECK(at + 8 == save + 8 + RAC4_SAVE_GLOBAL_SIZE);
    seal(save + 8, RAC4_SAVE_GLOBAL_SIZE);

    for (unsigned i = 0; i < RAC4_SAVE_LEVELS; ++i) {
        at = save + 8 + RAC4_SAVE_GLOBAL_SIZE + i * RAC4_SAVE_LEVEL_SIZE;
        put(at + 8, 7009);
        put(at + 12, 0x304);
        put(at + 16 + 0x304, (uint32_t)-1);
        seal(at, RAC4_SAVE_LEVEL_SIZE);
    }
}

static void test_save(void) {
    const openrac_game_play* p = openrac_game_play_host;
    int32_t level, bolts, gold, seconds;

    CHECK(RAC4_SAVE_SIZE == 49080);
    a_save(6);
    CHECK(p->save_check(save, RAC4_SAVE_SIZE));
    CHECK(p->save_info(save, RAC4_SAVE_SIZE, &level, &bolts, &gold, &seconds));
    CHECK(level == 6 && bolts == 54321 && seconds == 7200);
    CHECK(!p->save_check(save, RAC4_SAVE_SIZE + 4) && !p->save_check(save, RAC4_SAVE_SIZE - 4));
    save[100] ^= 1;
    CHECK(!p->save_check(save, RAC4_SAVE_SIZE));
    a_save(3); /* a number with no level */
    CHECK(!p->save_check(save, RAC4_SAVE_SIZE));
    a_save(6);
    save[RAC4_SAVE_SIZE - 20] ^= 1; /* the last level's section */
    CHECK(!p->save_check(save, RAC4_SAVE_SIZE));
}

/* ---- The save page's marks ---- */

void func_004CAA50(int slot);
void func_004CAA50__game(int slot);
int func_004CAF30(int slot);

/* The game writes the bolts; the second slot is empty and keeps what it had. */
void func_004CAA50__game(int slot) {
    if (slot != 1) {
        strcpy((char*)G(0x0030E5C8u + 0x104u * (gaddr)slot), "77 Bolts");
    }
}
int func_004CAF30(int slot) {
    return slot != 1;
}
void openrac_game_save_marks_follow(int* marks, int slots, int* draws_left) {
    (void)draws_left;
    CHECK(slots == 4);
    marks[0] = marks[1] = 1;
}

static void test_marks(void) {
    const char* first = (const char*)G(0x0030E5C8u);

    /* Refreshed twice, marked once. */
    for (int i = 0; i < 8; ++i) {
        func_004CAA50(i % 4);
    }

    CHECK(strcmp(first, "77 Bolts  MODS") == 0);
    CHECK(first[0x104] == 0 && strcmp(first + 0x208, "77 Bolts") == 0);
}

int func_004F3800(int loaded);

/* The flight as the game has it: its approach starts at the end of a lap with the files read, and
 * ends it. */
static int told_loaded;

int func_004F3800__game(int loaded) {
    const gaddr tick = 0x00237000u + 0x74u, approach = 0x003289E8u + 0x51u;

    told_loaded = loaded;

    if (++GREF(int32_t, tick) <= GREF(int16_t, 0x00237000u + 0x80u)) {
        return 0;
    }

    GREF(int32_t, tick) = 0;

    if (GREF(uint8_t, approach) != 0) {
        GREF(uint8_t, approach) = 0;
        return 1;
    }

    GREF(uint8_t, approach) = loaded != 0;
    return 0;
}

const char* openrac_env_string(const char* name) {
    CHECK(strcmp(name, "OPENRAC_RAC4_LOAD_SECONDS") == 0);
    return NULL;
}

/* Runs a change whose files are read in its fifth pass, Start held from pass `skip` on; its length
 * in passes. */
static int change(int skip) {
    for (int pass = 1; pass < 5000; ++pass) {
        if (pass >= skip) {
            openrac_game_skip();
        }

        if (func_004F3800(pass >= 5)) {
            return pass;
        }
    }

    return 0;
}

/* The flight between levels is held for 8 seconds, then ends its lap and plays the approach; Start
 * ends both; any other change plays as it comes. */
static void test_loading(void) {
    GREF(int16_t, 0x00237000u + 0x80u) = 99;
    GREF(gaddr, 0x00220938u) = 0x004F5B50u;
    CHECK(change(5000) == 600);
    CHECK(change(20) == 21);
    CHECK(change(5000) == 600);
    GREF(gaddr, 0x00220938u) = 0x0054C250u;
    CHECK(change(5000) == 200 && told_loaded);
    openrac_game_skip();
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    rac4_play_host_install();
    rac4_play_install();
    rac4_tools_install();
    test_play();
    test_tools();
    test_loading_world();
    test_save();
    test_marks();
    test_loading();
    free(openrac_guest_base);
    return 0;
}
