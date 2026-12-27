/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See openrac/net_code.h. Bytes go into letters five bits at a time, the high bits first; the check
 * byte is a small hash of what comes before it (and of the secret for a reply). */
#include "openrac/net_code.h"

#include <string.h>

/* The bytes before the check, and the letters they are written in with the check's high bits. */
#define JOIN_SHORT 6 /* address, secret: 10 letters, 2 bits of check */
#define JOIN_LONG 8  /* address, port, secret: 13 letters, 1 bit */
#define REPLY_BYTES 6 /* address, port: 10 letters, 2 bits */
#define LETTERS_OF(bytes) (((bytes) * 8 + 4) / 5)
#define CHECK_BITS(bytes) (LETTERS_OF(bytes) * 5 - (bytes) * 8)

/* No 0, O, 1 or I: none of them can be taken for another. */
static const char LETTERS[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";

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

/* The first `letters` * 5 bits of `size` bytes as letters, a dash after every five. */
static void write_letters(char* out, const uint8_t* bytes, size_t size, size_t letters) {
    size_t at = 0;

    for (size_t n = 0; n < letters; n++) {
        unsigned value = 0;

        for (int b = 0; b < 5; b++) {
            const size_t bit = n * 5 + (size_t)b;

            value = value << 1 | (bit < size * 8 ? (unsigned)(bytes[bit / 8] >> (7 - bit % 8) & 1u) : 0u);
        }

        if (n > 0 && n % 5 == 0) {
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
    /* An I or a 1 typed for the L. */
    if (c == 'I' || c == '1') {
        c = 'L';
    }

    const char* at = strchr(LETTERS, c);

    return c != '\0' && at != NULL ? (int)(at - LETTERS) : -1;
}

/* Reads exactly `letters` letters into `size` bytes; returns 0 for a wrong letter or another length. */
static int read_letters(const char* text, uint8_t* bytes, size_t size, size_t letters) {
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

/* Writes `size` bytes and the high bits of their check that the letters have room for. */
static void write_checked(char* out, uint8_t* bytes, size_t size, const uint8_t* secret) {
    bytes[size] = check(bytes, size, secret);
    write_letters(out, bytes, size + 1, LETTERS_OF(size));
}

/* Reads `size` bytes and checks the high bits of their check. */
static int read_checked(const char* text, uint8_t* bytes, size_t size, const uint8_t* secret) {
    const unsigned bits = CHECK_BITS(size);
    const uint8_t mask = (uint8_t)(0xFFu << (8 - bits));

    return read_letters(text, bytes, size + 1, LETTERS_OF(size))
           && (bytes[size] & mask) == (check(bytes, size, secret) & mask);
}

void openrac_code_join(
    char out[OPENRAC_CODE_TEXT], uint32_t address, uint16_t port, const uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[JOIN_LONG + 1];
    const size_t size = port == OPENRAC_CODE_PORT ? JOIN_SHORT : JOIN_LONG;

    put_place(bytes, address, port);
    memcpy(bytes + size - OPENRAC_CODE_SECRET, secret, OPENRAC_CODE_SECRET);
    write_checked(out, bytes, size, NULL);
}

int openrac_code_read_join(
    const char* text, uint32_t* address, uint16_t* port, uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[JOIN_LONG + 1];
    size_t size;

    if (text == NULL) {
        return 0;
    }
    if (read_checked(text, bytes, JOIN_SHORT, NULL)) {
        size = JOIN_SHORT;
        memcpy(address, bytes, 4);
        *port = OPENRAC_CODE_PORT;
    } else if (read_checked(text, bytes, JOIN_LONG, NULL)) {
        size = JOIN_LONG;
        get_place(bytes, address, port);
    } else {
        return 0;
    }

    memcpy(secret, bytes + size - OPENRAC_CODE_SECRET, OPENRAC_CODE_SECRET);
    return *address != 0 && *port != 0;
}

void openrac_code_reply(
    char out[OPENRAC_CODE_TEXT], uint32_t address, uint16_t port, const uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[REPLY_BYTES + 1];

    put_place(bytes, address, port);
    write_checked(out, bytes, REPLY_BYTES, secret);
}

int openrac_code_read_reply(
    const char* text, uint32_t* address, uint16_t* port, const uint8_t secret[OPENRAC_CODE_SECRET]
) {
    uint8_t bytes[REPLY_BYTES + 1];

    if (text == NULL || !read_checked(text, bytes, REPLY_BYTES, secret)) {
        return 0;
    }

    get_place(bytes, address, port);
    return *address != 0 && *port != 0;
}
