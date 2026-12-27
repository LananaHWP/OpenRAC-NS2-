/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The codes players pass each other to play together without a server (openrac/net_p2p.h's door).
 *
 * A join code names where the host may be reached and a secret, like a PIN: the IPv4 address and 2 bytes
 * of secret, with 2 bits of check, written as 10 letters of base32 without 0, O, 1 or I (2-9 and A-Z), in groups of five,
 * "ABCDE-FGHJK", when the host is on OPENRAC_CODE_PORT; on another port the port follows the address
 * (13 letters, 1 bit of check). The host takes only a few wrong guesses a minute (net_p2p.h's door).
 * A reply code is what a joiner whose knocks do not get through sends back: his own outside place and
 * 2 bits of a check that the code's secret makes, 10 letters.
 *
 * Reading forgives what people mistype: case, spaces and dashes, O for 0 and I or L for 1. */
#ifndef OPENRAC_NET_CODE_H
#define OPENRAC_NET_CODE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRAC_CODE_SECRET 2
/* The port a code names without writing it. */
#define OPENRAC_CODE_PORT 47340
/* Room for a code with its dashes and the end. */
#define OPENRAC_CODE_TEXT 32

/* `address` is in network order. */
void openrac_code_join(
    char out[OPENRAC_CODE_TEXT], uint32_t address, uint16_t port, const uint8_t secret[OPENRAC_CODE_SECRET]
);
/* Returns 0 for a text that is no join code (a letter wrong, or missing). */
int openrac_code_read_join(
    const char* text, uint32_t* address, uint16_t* port, uint8_t secret[OPENRAC_CODE_SECRET]
);

void openrac_code_reply(
    char out[OPENRAC_CODE_TEXT], uint32_t address, uint16_t port, const uint8_t secret[OPENRAC_CODE_SECRET]
);
/* Returns 0 for a text that is no reply code of this secret's game. */
int openrac_code_read_reply(
    const char* text, uint32_t* address, uint16_t* port, const uint8_t secret[OPENRAC_CODE_SECRET]
);

#ifdef __cplusplus
}
#endif

#endif
