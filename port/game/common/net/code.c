/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See openrac/net_code.h. Bytes go into letters five bits at a time, the high bits first; the check
 * byte is a small hash of what comes before it (and of the secret for a reply). */
#include "openrac/net_code.h"

#include <string.h>

#define JOIN_SHORT 10 /* address, secret, check */
#define JOIN_LONG 12  /* address, port, secret, check */
#define REPLY_BYTES 7

static const char LETTERS[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static uint8_t check(const uint8_t* bytes, size_t size, const uint8_t* secret) {
    uint32_t h = 0x811C9DC5u;

    for (size_t i = 0; secret != NULL && i < OPENRAC_CODE_SECRET; i++) {
        h = (h ^ secret[i]) * 0x01000193u;
    }
    for (size_t i = 0; i < size; i++) {
        h = (h ^ bytes[i]) * 0x01000193u;
    }

    return (uint8_t)(h ^ h >> 8 ^ h >> 16 ^ h >> 24);
}

/* `size` bytes as letters, a dash after every four. */
static void write_letters(char* out, const uint8_t* bytes, size_t size) {
    const size_t letters = (size * 8 + 4) / 5;
    size_t at = 0;

    for (size_t n = 0; n < letters; n++) {
        unsigned value = 0;

        for (int b = 0; b < 5; b++) {
            const size_t bit = n * 5 + (size_t)b;

            value = value << 1 | (bit < size * 8 ? (unsigned)(bytes[bit / 8] >> (7 - bit % 8) & 1u) : 0u);
        }

        if (n > 0 && n % 4 == 0) {
            out[at++] = '-';
        }

        out[at++] = LETTERS[value];
    }

    out[at] = '\0';
}

static int letter_value(char c) {
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    if (c == 'O') {
        c = '0';
    } else if (c == 'I' || c == 'L') {
        c = '1';
    }

    const char* at = strchr(LETTERS, c);

    return c != '\0' && at != NULL ? (int)(at - LETTERS) : -1;
}

/* Reads exactly `size` bytes' letters; returns 0 for a wrong letter or another length. */
static int read_letters(const char* text, uint8_t* bytes, size_t size) {
    const size_t letters = (size * 8 + 4) / 5;
    size_t n = 0;

    memset(bytes, 0, size);

    for (; *text != '\0'; text++) {
        if (*text == '-' || *text == ' ' || *text == '\t') {
            continue;
        }

        const int value = letter_value(*text);

        if (value < 0 || n == letters) {
            return 0;
        }

        for (int b = 0; b < 5; b++) {
            const size_t bit = n * 5 + (size_t)b;

            if (bit < size * 8 && (value >> (4 - b) & 1)) {
                bytes[bit / 8] |= (uint8_t)(1u << (7 - bit % 8));
            }
        }

        n++;
    }

    return n == letters;
}

static void put_place(uint8_t* at, uint32_t address, uint16_t port) {
    memcpy(at, &address, 4); /* network order already */
    at[4] = (uint8_t)(port >> 8);
    at[5] = (uint8_t)port;
}

static void get_place(const uint8_t* at, uint32_t* address, uint16_t* port) {
    memcpy(address, at, 4);
    *port = (uint16_t)(at[4] << 8 | at[5]);
}

void openrac_code_join(
    char out[OPENRAC_CODE_TEXT], uint32_t address, uint16_t port, const uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[JOIN_LONG];
    const size_t size = port == OPENRAC_CODE_PORT ? JOIN_SHORT : JOIN_LONG;
    const size_t at = size == JOIN_SHORT ? 4 : 6;

    put_place(bytes, address, port);
    memcpy(bytes + at, secret, OPENRAC_CODE_SECRET);
    bytes[size - 1] = check(bytes, size - 1, NULL);
    write_letters(out, bytes, size);
}

int openrac_code_read_join(
    const char* text, uint32_t* address, uint16_t* port, uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[JOIN_LONG];

    if (text == NULL) {
        return 0;
    }
    if (read_letters(text, bytes, JOIN_SHORT) && bytes[JOIN_SHORT - 1] == check(bytes, JOIN_SHORT - 1, NULL)) {
        memcpy(address, bytes, 4);
        *port = OPENRAC_CODE_PORT;
        memcpy(secret, bytes + 4, OPENRAC_CODE_SECRET);
    } else if (read_letters(text, bytes, JOIN_LONG) && bytes[JOIN_LONG - 1] == check(bytes, JOIN_LONG - 1, NULL)) {
        get_place(bytes, address, port);
        memcpy(secret, bytes + 6, OPENRAC_CODE_SECRET);
    } else {
        return 0;
    }

    return *address != 0 && *port != 0;
}

void openrac_code_reply(
    char out[OPENRAC_CODE_TEXT], uint32_t address, uint16_t port, const uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[REPLY_BYTES];

    put_place(bytes, address, port);
    bytes[6] = check(bytes, 6, secret);
    write_letters(out, bytes, sizeof bytes);
}

int openrac_code_read_reply(
    const char* text, uint32_t* address, uint16_t* port, const uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[REPLY_BYTES];

    if (text == NULL || !read_letters(text, bytes, sizeof bytes) || bytes[6] != check(bytes, 6, secret)) {
        return 0;
    }

    get_place(bytes, address, port);

    return *address != 0 && *port != 0;
}
