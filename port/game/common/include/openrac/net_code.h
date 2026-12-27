/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The codes players pass each other to play together without a server (openrac/net_p2p.h's door).
 *
 * A join code names where the host may be reached and a secret: 15 bytes (the IPv4 address, the port,
 * 8 bytes of secret and a check) written as 24 letters of Crockford's base32 in groups of four,
 * "ABCD-EFGH-JKMN-PQRS-TVWX-YZ01". A reply code is what a joiner whose knocks do not get through sends
 * back: his own outside place and a check that only the code's secret makes, 12 letters.
 *
 * Reading forgives what people mistype: case, spaces and dashes, O for 0 and I or L for 1. */
#ifndef OPENRAC_NET_CODE_H
#define OPENRAC_NET_CODE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OPENRAC_CODE_SECRET 8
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
