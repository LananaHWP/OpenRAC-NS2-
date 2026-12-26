/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The online screens' pictures. The maps' are the disc's own loading screens (0x0054B378): 512
 * square, 32 bits a pixel, after a header of 16 bytes with the sides. They are read at half their
 * size, which is more than any place here shows. The strip behind the titles is one of the menus'
 * pictures, and the weapons' symbols are the HUD's, which the game holds in memory. */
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
#define MENU_START (CONTENTS + 0xB444u)
#define MENU_BANNER (CONTENTS + 0xBAD8u)
#define MENU_BACKDROP (CONTENTS + 0xBAF8u)
#define SCREENS_START (CONTENTS + 0xC3CCu)
#define SCREENS (CONTENTS + 0xC3D8u)
#define SECTOR 2048u

#define SCREEN_HEADER 16u
#define SCREEN_SIDE 512
#define PHOTO_SIDE (SCREEN_SIDE / 2)
#define PHOTO_BYTES (4u * PHOTO_SIDE * PHOTO_SIDE)
/* CREATE GAME and STAGING show one; the last stays while the next comes. */
#define PHOTOS 2

#define PICTURE_HEADER 0x20u
#define PALETTE_BYTES 0x400u
#define BANNER_WIDE 512
#define BANNER_HIGH 64
#define BANNER_BYTES (PALETTE_BYTES + BANNER_WIDE * BANNER_HIGH)
#define BACKDROP_SIDE 256
#define BACKDROP_BYTES (PALETTE_BYTES + BACKDROP_SIDE * BACKDROP_SIDE)
#define FORMAT_256_COLOURS 0x13u

/* The HUD's numbers of the weapons, in the create screen's order (0x004EE678 of level 0). */
static const int WEAPON_ICONS[RAC4_WEAPONS] = {
    95549, 95553, 95552, 95554, 95550, 95546, 95547, 95548
};

int func_0045EB60(int icon, int frame);
unsigned long long func_0045EC28(int number);

static struct {
    int id;
    unsigned used;
    openrac_game_ui_image image;
} g_photo[PHOTOS];

/* One of the menus' pictures: read once, and not asked for again when the disc does not give it. */
struct menu_picture {
    int asked;
    openrac_game_ui_image image;
};

static struct menu_picture g_banner, g_backdrop;
static unsigned g_clock;

void rac4_front_pictures_reset(void) {
    memset(g_photo, 0, sizeof g_photo);
    memset(&g_banner, 0, sizeof g_banner);
    memset(&g_backdrop, 0, sizeof g_backdrop);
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

/* Reads the photo of map `map` to `at`. */
static int read_photo(int map, uint32_t at, openrac_game_ui_image* out) {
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

    static uint8_t half[PHOTO_BYTES];
    const uint8_t* from = file + SCREEN_HEADER;

    for (int y = 0; y < PHOTO_SIDE; y++) {
        for (int x = 0; x < PHOTO_SIDE; x++) {
            const uint8_t* four = from + 4 * (2 * y * SCREEN_SIDE + 2 * x);

            for (int k = 0; k < 4; k++) {
                half[4 * (y * PHOTO_SIDE + x) + k] = (uint8_t)((four[k] + four[4 + k]
                                                               + four[4 * SCREEN_SIDE + k]
                                                               + four[4 * SCREEN_SIDE + 4 + k] + 2)
                                                              / 4);
            }
            half[4 * (y * PHOTO_SIDE + x) + 3] = 0x80;
        }
    }

    free(file);
    openrac_front_hand_over(at, half, sizeof half);
    *out = (openrac_game_ui_image){.pixels = at, .width = PHOTO_SIDE, .height = PHOTO_SIDE, .bits = 32};

    return 1;
}

static int photo(int id, uint32_t room, openrac_game_ui_image* out) {
    int oldest = 0;

    g_clock++;

    for (int n = 0; n < PHOTOS; n++) {
        if (g_photo[n].id == id) {
            g_photo[n].used = g_clock;
            *out = g_photo[n].image;

            return out->width != 0;
        }
        if (g_photo[n].used < g_photo[oldest].used) {
            oldest = n;
        }
    }

    /* One the disc does not give is remembered too, with no width. */
    memset(&g_photo[oldest], 0, sizeof g_photo[oldest]);
    g_photo[oldest].id = id;
    g_photo[oldest].used = g_clock;

    const int read =
        read_photo(id - RAC4_FRONT_MAP_PHOTO, room + (uint32_t)oldest * PHOTO_BYTES, out);

    if (read) {
        g_photo[oldest].image = *out;
    }

    return read;
}

/* Reads the menus' picture of the table's entry `entry`, `wide` by `high`, to `at`. */
static int menu_picture(
    struct menu_picture* picture, gaddr entry, int wide, int high, uint32_t at,
    openrac_game_ui_image* out
) {
    if (!picture->asked) {
        const uint32_t pixels = (uint32_t)(wide * high);
        uint8_t* file = read_file(MENU_START, entry, PICTURE_HEADER + PALETTE_BYTES + pixels);
        uint32_t head[3] = {0, 0, 0};

        picture->asked = 1;

        if (file != NULL) {
            memcpy(head, file + 8, sizeof head);
        }

        if (file != NULL && memcmp(file, "2FIP", 4) == 0 && head[0] == (uint32_t)wide
            && head[1] == (uint32_t)high && head[2] == FORMAT_256_COLOURS) {
            openrac_front_hand_over(at, file + PICTURE_HEADER, PALETTE_BYTES);
            openrac_front_hand_over(
                at + PALETTE_BYTES, file + PICTURE_HEADER + PALETTE_BYTES, pixels
            );
            picture->image = (openrac_game_ui_image){.palette = at,
                                                     .pixels = at + PALETTE_BYTES,
                                                     .width = wide,
                                                     .height = high,
                                                     .bits = 8,
                                                     .swizzled = OPENRAC_UI_IMAGE_PALETTE_ORDER};
        }

        free(file);
    }

    *out = picture->image;

    return out->width != 0;
}

/* The menus' red picture over the whole window, however wide. The disc has it, but no program loads
 * it: it is read here. */
void rac4_front_backdrop(void) {
    static const uint32_t PLAIN[4] = {0x80808080u, 0x80808080u, 0x80808080u, 0x80808080u};
    const float cell[4] = {0.0f, 0.0f, BACKDROP_SIDE, BACKDROP_SIDE};
    float screen[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    openrac_game_ui_image image;
    uint32_t bytes;
    const uint32_t at = openrac_front_image_room(&bytes) + PHOTOS * PHOTO_BYTES + BANNER_BYTES;

    if (bytes < PHOTOS * PHOTO_BYTES + BANNER_BYTES + BACKDROP_BYTES
        || !menu_picture(&g_backdrop, MENU_BACKDROP, BACKDROP_SIDE, BACKDROP_SIDE, at, &image)) {
        return;
    }

    openrac_ui_screen(&screen[2], &screen[3]);
    openrac_frame_wide(1);
    openrac_ui_draw_rect(&image, screen, cell, PLAIN, 0);
    openrac_frame_wide(0);
}

int rac4_front_picture(int id, openrac_game_ui_image* out) {
    uint32_t bytes;
    const uint32_t room = openrac_front_image_room(&bytes);

    if (bytes < PHOTOS * PHOTO_BYTES + BANNER_BYTES) {
        return 0;
    }
    if (id == OPENRAC_FRONT_BANNER) {
        return menu_picture(
            &g_banner, MENU_BANNER, BANNER_WIDE, BANNER_HIGH, room + PHOTOS * PHOTO_BYTES, out
        );
    }
    if (id >= RAC4_FRONT_WEAPON && id < RAC4_FRONT_WEAPON + RAC4_WEAPONS) {
        return rac4_texture_image(
            func_0045EC28(func_0045EB60(WEAPON_ICONS[id - RAC4_FRONT_WEAPON], 0)), out
        );
    }

    return id >= RAC4_FRONT_MAP_PHOTO && id < RAC4_FRONT_MAP_PHOTO + MP_MAPS && photo(id, room, out);
}
