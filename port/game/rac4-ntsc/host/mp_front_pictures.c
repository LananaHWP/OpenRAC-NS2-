/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The online screens' pictures. The maps' are the disc's own loading screens (0x0054B378): 512
 * square, 32 bits a pixel, after a header of 16 bytes with the sides. They are read at half their
 * size, which is more than any place here shows. The strips, the plans and the red art are those of
 * the disc's multiplayer menus: one file of 73 pictures, each compressed. The weapons' symbols are
 * the HUD's, which the game holds in memory. */
#include <stdlib.h>
#include <string.h>

#include "mp_front_live.h"
#include "openrac/frame.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "openrac/ui.h"
#include "textures.h"

/* The disc's table of contents, resident: a group's first sector, then its files' (sector, sectors). */
#define CONTENTS 0x001C2040u
#define SCREENS_START (CONTENTS + 0xC3CCu)
#define ART_FILE (CONTENTS + 0xC3D0u)
#define SCREENS (CONTENTS + 0xC3D8u)
#define SECTOR 2048u

#define SCREEN_HEADER 16u
#define SCREEN_SIDE 512
#define PHOTO_SIDE (SCREEN_SIDE / 2)
#define PHOTO_BYTES (4u * PHOTO_SIDE * PHOTO_SIDE)

/* The arena behind the menus: the photo of its map, so small that it comes out of focus. */
#define BACKDROP_SIDE 64
#define BACKDROP_BYTES (4u * BACKDROP_SIDE * BACKDROP_SIDE)
#define BACKDROP_MAP 0

#define ART_PICTURES 73
#define ART_PLACES 8u /* in the file: where each starts and how long it is */
#define PICTURE_HEADER 0x20u
#define PALETTE_BYTES 0x400u
#define ART_BYTES (PALETTE_BYTES + 0x10000u) /* the largest: 256 by 256 or 512 by 128 */
#define FORMAT_256_COLOURS 0x13u
/* The most one screen shows. */
#define ART_SLOTS 6

/* The room has the photo, the backdrop, then the art. */
#define BACKDROP_AT PHOTO_BYTES
#define ART_AT (BACKDROP_AT + BACKDROP_BYTES)
#define ROOM_BYTES (ART_AT + ART_SLOTS * ART_BYTES)

/* The HUD's numbers of the weapons, in the create screen's order (0x004EE678 of level 0). */
static const int WEAPON_ICONS[RAC4_WEAPONS] = {
    95549, 95553, 95552, 95554, 95550, 95546, 95547, 95548
};

int func_0045EB60(int icon, int frame);
unsigned long long func_0045EC28(int number);

uint32_t openrac_lib_wad_decompress(const uint8_t* src, uint8_t* dst, uint32_t capacity);

/* A picture read from the disc. One it does not give is remembered too, with no width. */
struct picture {
    int id;
    unsigned used;
    openrac_game_ui_image image;
};

static struct picture g_photo, g_backdrop, g_art[ART_SLOTS];
static unsigned g_clock;

void rac4_front_pictures_reset(void) {
    memset(&g_photo, 0, sizeof g_photo);
    memset(&g_backdrop, 0, sizeof g_backdrop);
    memset(g_art, 0, sizeof g_art);
}

/* Reads the file of the table's entry `entry`, in the group that starts at `start`. The caller frees
 * it. */
static uint8_t* read_file(gaddr start, gaddr entry, uint32_t least) {
    const uint64_t sector = (uint64_t)GREF(uint32_t, start) + GREF(uint32_t, entry);
    const uint32_t bytes = GREF(uint32_t, entry + 4u) * SECTOR;
    uint8_t* file = bytes >= least && bytes <= 0x200000u ? malloc(bytes) : NULL;

    if (file != NULL && !openrac_disc_read(sector * SECTOR, file, bytes)) {
        free(file);
        file = NULL;
    }

    return file;
}

/* Reads the photo of map `map` at `side` pixels, a half of its size or less, to `at`. */
static int read_photo(int map, int side, uint32_t at, openrac_game_ui_image* out) {
    uint8_t* file = read_file(
        SCREENS_START, SCREENS + 8u * (gaddr)map, SCREEN_HEADER + 4u * SCREEN_SIDE * SCREEN_SIDE
    );
    int32_t sides[2] = {0, 0};

    if (file == NULL) {
        return 0;
    }

    memcpy(sides, file, sizeof sides);

    if (sides[0] != SCREEN_SIDE || sides[1] != SCREEN_SIDE) {
        free(file);
        return 0;
    }

    static uint8_t small[PHOTO_BYTES];
    const uint8_t* from = file + SCREEN_HEADER;
    const int by = SCREEN_SIDE / side;

    for (int y = 0; y < side; y++) {
        for (int x = 0; x < side; x++) {
            for (int k = 0; k < 3; k++) {
                int sum = by * by / 2;

                for (int n = 0; n < by * by; n++) {
                    sum += from[4 * ((y * by + n / by) * SCREEN_SIDE + x * by + n % by) + k];
                }

                small[4 * (y * side + x) + k] = (uint8_t)(sum / (by * by));
            }
            small[4 * (y * side + x) + 3] = 0x80;
        }
    }

    free(file);
    openrac_front_hand_over(at, small, 4u * (uint32_t)(side * side));
    *out = (openrac_game_ui_image
    ){.pixels = at, .width = (uint16_t)side, .height = (uint16_t)side, .bits = 32};

    return 1;
}

/* Reads picture `number` of the menus' art to `at`. */
static int read_art(int number, uint32_t at, openrac_game_ui_image* out) {
    static uint8_t picture[PICTURE_HEADER + ART_BYTES];
    const uint64_t file =
        ((uint64_t)GREF(uint32_t, SCREENS_START) + GREF(uint32_t, ART_FILE)) * SECTOR;
    uint32_t place[2] = {0, 0}, packed = 0, head[3] = {0, 0, 0};

    if (!openrac_disc_read(file + ART_PLACES + 8u * (unsigned)number, place, sizeof place)
        || place[1] < 16u || place[1] > sizeof picture) {
        return 0;
    }

    uint8_t* const data = malloc(place[1]);

    if (data == NULL) {
        return 0;
    }

    /* A compressed file tells its own length after the three letters. */
    if (openrac_disc_read(file + place[0], data, place[1])) {
        memcpy(&packed, data + 3, sizeof packed);
    }

    const uint32_t bytes = packed != 0 && packed <= place[1]
                               ? openrac_lib_wad_decompress(data, picture, sizeof picture)
                               : 0;

    free(data);

    if (bytes < PICTURE_HEADER + PALETTE_BYTES || memcmp(picture, "2FIP", 4) != 0) {
        return 0;
    }

    memcpy(head, picture + 8, sizeof head);

    if (head[0] > 512u || head[1] > 512u || head[2] != FORMAT_256_COLOURS
        || PICTURE_HEADER + PALETTE_BYTES + head[0] * head[1] > bytes) {
        return 0;
    }

    openrac_front_hand_over(at, picture + PICTURE_HEADER, PALETTE_BYTES);
    openrac_front_hand_over(
        at + PALETTE_BYTES, picture + PICTURE_HEADER + PALETTE_BYTES, head[0] * head[1]
    );
    *out = (openrac_game_ui_image){.palette = at,
                                   .pixels = at + PALETTE_BYTES,
                                   .width = (uint16_t)head[0],
                                   .height = (uint16_t)head[1],
                                   .bits = 8,
                                   .swizzled = OPENRAC_UI_IMAGE_PALETTE_ORDER};

    return 1;
}

static int photo(int id, uint32_t room, openrac_game_ui_image* out) {
    if (g_photo.id != id) {
        memset(&g_photo, 0, sizeof g_photo);
        g_photo.id = id;
        read_photo(id - RAC4_FRONT_MAP_PHOTO, PHOTO_SIDE, room, &g_photo.image);
    }

    *out = g_photo.image;

    return out->width != 0;
}

/* The picture not shown for the longest time makes room for a new one. */
static int art(int id, uint32_t room, openrac_game_ui_image* out) {
    struct picture* slot = &g_art[0];

    g_clock++;

    for (int n = 0; n < ART_SLOTS; n++) {
        if (g_art[n].id == id) {
            slot = &g_art[n];
            break;
        }
        if (g_art[n].used < slot->used) {
            slot = &g_art[n];
        }
    }

    if (slot->id != id) {
        memset(slot, 0, sizeof *slot);
        slot->id = id;
        read_art(
            id - OPENRAC_FRONT_ART, room + ART_AT + (uint32_t)(slot - g_art) * ART_BYTES, &slot->image
        );
    }

    slot->used = g_clock;
    *out = slot->image;

    return out->width != 0;
}

/* The arena over the whole window, however wide, dark and out of focus: the scene the title stands
 * before. */
void rac4_front_backdrop(void) {
    /* From the top to the bottom, 0x80 for as bright as the photo. */
    static const uint32_t DARK[4] = {0x80282428u, 0x80282428u, 0x800C0A10u, 0x800C0A10u};
    const float cell[4] = {0.0f, 6.0f, BACKDROP_SIDE, BACKDROP_SIDE - 10.0f};
    float screen[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t bytes;
    const uint32_t room = openrac_front_image_room(&bytes);

    if (bytes < ROOM_BYTES) {
        return;
    }
    if (g_backdrop.id == 0) {
        g_backdrop.id = 1;
        read_photo(BACKDROP_MAP, BACKDROP_SIDE, room + BACKDROP_AT, &g_backdrop.image);
    }
    if (g_backdrop.image.width == 0) {
        return;
    }

    openrac_ui_screen(&screen[2], &screen[3]);
    openrac_frame_wide(1);
    openrac_ui_draw_rect(&g_backdrop.image, screen, cell, DARK, 0);
    openrac_frame_wide(0);
}

int rac4_front_picture(int id, openrac_game_ui_image* out) {
    uint32_t bytes;
    const uint32_t room = openrac_front_image_room(&bytes);

    if (bytes < ROOM_BYTES) {
        return 0;
    }
    if (id >= OPENRAC_FRONT_ART && id < OPENRAC_FRONT_ART + ART_PICTURES) {
        return art(id, room, out);
    }
    if (id >= RAC4_FRONT_WEAPON && id < RAC4_FRONT_WEAPON + RAC4_WEAPONS) {
        return rac4_texture_image(
            func_0045EC28(func_0045EB60(WEAPON_ICONS[id - RAC4_FRONT_WEAPON], 0)), out
        );
    }

    return id >= RAC4_FRONT_MAP_PHOTO && id < RAC4_FRONT_MAP_PHOTO + MP_MAPS && photo(id, room, out);
}
