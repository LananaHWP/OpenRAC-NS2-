/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * The player's keys replace button icons in Deadlocked's texts and sprites. The other games paint
 * over the font's picture (common/key_prompts.h). That does not carry over: this game's
 * icons are all in one tiled picture with a palette for each, with no empty tab among them to letter.
 * So the key is drawn where the icon was, a dark tab with a light upper edge like the shoulder
 * buttons', lettered with the glyphs of the font in use, sharp at any size as the text beside it.
 * Nothing of the game's is changed.
 *
 * On another make of pad (game_button_glyphs, the Switch's by default on the console) the icons
 * without a key show that pad's buttons the same way: A, B, X and Y as round buttons, the shoulders
 * and the sticks as tabs.
 */
#include <math.h>
#include <string.h>

#include "draw_state.h"
#include "menu_font.h"
#include "openrac/game_host.h"
#include "openrac/ui.h"
#include "textures.h"

/* The font in use: its header (+0x10 a page's picture and palette, +0x40 the pictures' formats, +0x50
 * their sizes) and glyphs, and the places of its pictures and palettes. */
#define FONT_HEADER 0x0021DE88u
#define FONT_GLYPHS 0x0021DE8Cu
#define FONT_PICTURES 0x0021ECE4u
#define FONT_PALETTES 0x0021ECE8u
/* The longest label: two lines of five letters. */
#define LABEL_BYTES 12
#define LINES 2
/* The key's edge and the room its letters keep from it, in parts of the key's height. */
#define EDGE 0.06f
#define MARGIN 0.14f
/* The most a letter is as tall as, in parts of the key: one line of one or two letters, else. */
#define TALL 0.62f
#define SMALL 0.46f
#define TWO_LINES 0.34f

unsigned long long func_00449350(int picture, int palette, int width, int height, int format);

static char s_labels[RAC4_ICONS][LABEL_BYTES];

void openrac_rac4_key_icons(const char* const labels[RAC4_ICONS]) {
    memset(s_labels, 0, sizeof s_labels);

    for (int i = 0; labels != NULL && i < RAC4_ICONS; ++i) {
        if (labels[i] != NULL) {
            strncpy(s_labels[i], labels[i], LABEL_BYTES - 1);
        }
    }
}

/* A box of one colour. */
static void box(float x0, float y0, float x1, float y1, uint32_t rgba) {
    const float rect[4] = {x0, y0, x1, y1};
    const uint32_t colours[4] = {rgba, rgba, rgba, rgba};

    openrac_ui_draw_rect(NULL, rect, NULL, colours, OPENRAC_UI_FLAT | rac4_quad_flags(0));
}

/* The glyph of a letter: its cell in its page's picture. */
typedef struct {
    int page, u, v, w, h;
} letter_cell;

/* Reads a letter or button from the current font (seen in game code: func_00454A70). */
static letter_cell letter(char c) {
    const gaddr glyph = RAC4_WORD(gaddr, FONT_GLYPHS) + 8u * (uint8_t)c;
    const uint32_t place = GREF(uint32_t, glyph), size = GREF(uint32_t, glyph + 4u);

    return (letter_cell){
        (int)(place & 0xFu),
        (int)((place >> 16) & 0x1FFu),
        (int)(size & 0x1FFu),
        (int)((size >> 23) & 0x3Fu),
        (int)((size >> 17) & 0x3Fu)
    };
}

/* Returns the handle of a font page, including its palette (seen in game code: func_00454A70). */
static uint64_t page_texture(int page) {
    const gaddr font = RAC4_WORD(gaddr, FONT_HEADER);
    const gaddr pictures = RAC4_WORD(gaddr, FONT_PICTURES);
    const gaddr palettes = RAC4_WORD(gaddr, FONT_PALETTES);

    /* Sprites can precede the font upload. Its header and two tables have 16 slots each
     * (seen in game code: func_00454060). */
    if (!font || font > GUEST_RAM_SIZE - 0x90u || !pictures || pictures > GUEST_RAM_SIZE - 0x40u
        || !palettes || palettes > GUEST_RAM_SIZE - 0x40u) {
        return 0;
    }

    const gaddr image = GREF(uint8_t, font + 0x10u + 2u * (gaddr)page);
    const gaddr palette = GREF(uint8_t, font + 0x11u + 2u * (gaddr)page);

    /* Both indices must fit those tables. */
    if (image >= 16 || palette >= 16) {
        return 0;
    }

    return func_00449350(
        GREF(int32_t, pictures + 4u * image),
        GREF(int32_t, palettes + 4u * palette),
        GREF(int16_t, font + 0x50u + 4u * image),
        GREF(int16_t, font + 0x52u + 4u * image),
        GREF(uint8_t, font + 0x40u + image)
    );
}

/* Draws a letter under the same mask as its key. Only rectangles carry the mask flags. */
static void draw_letter(openrac_ui_glyph* glyph, int page) {
    const uint32_t flags = rac4_quad_flags(1);
    const uint64_t texture = page_texture(page);

    /* The font has to have sent this page. */
    if (!texture || !rac4_texture_image(texture, &glyph->page)) {
        return;
    }

    /* A masked print uses the page's texels directly, like draw_cell in ui2d.c. */
    if ((flags & (OPENRAC_UI_SHAPE | OPENRAC_UI_OUTSIDE)) != 0) {
        openrac_ui_draw_rect(&glyph->page, glyph->rect, glyph->cell, glyph->rgba, flags);
        return;
    }

    openrac_ui_draw_glyph(glyph);
}

/* Letters `text`, `count` of them, in the middle of `area`, at most `tall` high. */
static void line(const char* text, int count, const float area[4], float tall, uint32_t rgba) {
    float width = 0.0f, height = 1.0f;

    for (int i = 0; i < count; ++i) {
        const letter_cell cell = letter(text[i]);

        width += (float)cell.w;
        height = (float)cell.h > height ? (float)cell.h : height;
    }

    /* As tall as it may be, narrower when the line is too long for the key. */
    const float scale_y = tall / height;
    const float room = area[2] - area[0];
    const float scale_x = width * scale_y > room ? room / width : scale_y;
    const float top = 0.5f * (area[1] + area[3] - tall);
    float x = 0.5f * (area[0] + area[2] - width * scale_x);

    for (int i = 0; i < count; ++i) {
        const letter_cell cell = letter(text[i]);
        /* A sign lower than the letters (a comma) stands on their foot. */
        const float down = (height - (float)cell.h) * scale_y;
        openrac_ui_glyph glyph = {
            .cell = {(float)cell.u, (float)cell.v, (float)(cell.u + cell.w), (float)(cell.v + cell.h)},
            .rect = {x, top + down, x + (float)cell.w * scale_x, top + tall},
            .rgba = {rgba, rgba, rgba, rgba},
        };

        x = glyph.rect[2];

        /* Spaces advance the pen without drawing. */
        if (cell.w != 0) {
            draw_letter(&glyph, cell.page);
        }
    }
}

/* A pad's own names for the icons, by glyph code from RAC4_FIRST_ICON (Cross, Circle, Triangle,
 * Square, L1, R1, L2, R2, the sticks); the d-pad's keep the game's. The foot's and the right's trade
 * places in a menu that has them traded. */
static const char* pad_label(int icon, int style) {
    static const char* const LETTERS[10] = {"A", "B", "Y", "X", "LB", "RB", "LT", "RT", "LS", "RS"};
    static const char* const SWITCH[10] = {"B", "A", "X", "Y", "L", "R", "ZL", "ZR", "LS", "RS"};
    const char* const* names = (style & 3) == 2 ? SWITCH : (style & 3) == 1 ? LETTERS : NULL;

    if (names == NULL || icon < 0 || icon >= 10) {
        return NULL;
    }
    if ((style & 4) != 0 && (icon == 0 || icon == 1)) {
        icon = 1 - icon;
    }

    return names[icon];
}

/* Finds a bound button by its complete cell. Other sprites can share its texture coordinates.
 * `round` is set for a pad's face button. */
static const char* button_label(uint64_t texture, const float cell[4], int* round) {
    const int style = openrac_game_button_style();

    const gaddr glyphs = RAC4_WORD(gaddr, FONT_GLYPHS);

    /* Each one-byte code in a label or a button selects two words. */
    if (!glyphs || glyphs > GUEST_RAM_SIZE - 8u * (UINT8_MAX + 1u)) {
        return NULL;
    }

    /* Only bound buttons, or another make of pad's, can replace the picture. */
    for (int i = 0; i < RAC4_ICONS; ++i) {
        const char* const pad = s_labels[i][0] == '\0' ? pad_label(i, style) : NULL;

        /* An empty label keeps the pad icon. */
        if (s_labels[i][0] == '\0' && pad == NULL) {
            continue;
        }

        const letter_cell icon = letter((char)(RAC4_FIRST_ICON + i));

        /* Check the page last so unrelated pictures need no handle lookup. */
        if (cell[0] == icon.u && cell[1] == icon.v && cell[2] == icon.u + icon.w
            && cell[3] == icon.v + icon.h && icon.w && icon.h
            && page_texture(icon.page) == texture) {
            *round = pad != NULL && i < 4;
            return pad != NULL ? pad : s_labels[i];
        }
    }

    return NULL;
}

/* A disc of one colour, in rows. */
static void disc(float cx, float cy, float radius, uint32_t rgba) {
    const int rows = 12;

    for (int i = 0; i < rows; ++i) {
        const float y0 = cy - radius + 2.0f * radius * (float)i / (float)rows;
        const float y1 = cy - radius + 2.0f * radius * (float)(i + 1) / (float)rows;
        const float dy = 0.5f * (y0 + y1) - cy;
        const float half = sqrtf(radius * radius - dy * dy > 0.0f ? radius * radius - dy * dy : 0.0f);

        box(cx - half, y0, cx + half, y1, rgba);
    }
}

int rac4_key_cap(uint64_t texture, const float cell[4], const float rect[4], uint32_t alpha) {
    int round = 0;
    const char* label = button_label(texture, cell, &round);

    /* Leave the original picture when it has no key. */
    if (label == NULL) {
        return 0;
    }

    /* A pad's face button: a dark round button with a light rim and its letter. */
    if (round) {
        const float height = rect[3] - rect[1];
        const float cx = 0.5f * (rect[0] + rect[2]), cy = 0.5f * (rect[1] + rect[3]);
        const float radius = 0.5f * height;
        const float area[4] = {cx - radius, rect[1], cx + radius, rect[3]};

        alpha &= 0xFFu;
        disc(cx, cy, radius, alpha << 24 | 0x9A9A9Au);
        disc(cx, cy, radius * 0.86f, alpha << 24 | 0x1C1C1Cu);
        line(label, (int)strlen(label), area, height * 0.58f, alpha << 24 | 0xF0F0F0u);
        return 1;
    }

    /* The sticks' icons are twice as wide: the key takes the middle. */
    const float height = rect[3] - rect[1];
    const float wide = rect[2] - rect[0] > 1.5f * height ? 1.5f * height : rect[2] - rect[0];
    const float x0 = 0.5f * (rect[0] + rect[2] - wide), x1 = x0 + wide;
    const float y0 = rect[1], y1 = rect[3];
    const float edge = EDGE * height, margin = MARGIN * height;

    alpha &= 0xFFu;
    box(x0, y0, x1, y1, alpha << 24 | 0x505050u);
    box(x0 + edge, y0 + edge, x1, y1, alpha << 24 | 0x080808u);

    const char* const second = strchr(label, '\n');
    const int first = (int)(second != NULL ? second - label : (long)strlen(label));
    const float middle = 0.5f * (y0 + y1);
    const uint32_t white = alpha << 24 | 0xE0E0E0u;

    if (second == NULL) {
        const float area[4] = {x0 + margin, y0, x1 - 0.5f * margin, y1};

        line(label, first, area, height * (first <= LINES ? TALL : SMALL), white);
        return 1;
    }

    const float upper[4] = {x0 + margin, y0 + edge, x1 - 0.5f * margin, middle + 0.5f * edge};
    const float lower[4] = {x0 + margin, middle, x1 - 0.5f * margin, y1 - edge};

    line(label, first, upper, height * TWO_LINES, white);
    line(second + 1, (int)strlen(second + 1), lower, height * TWO_LINES, white);
    return 1;
}
