/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Checks of everything another player sends, before the game reads a byte of it. */
#ifndef OPENRAC_RAC4_MP_VALIDATE_H
#define OPENRAC_RAC4_MP_VALIDATE_H

#include <stddef.h>
#include <stdint.h>

/* Who sent a message, in the receiver's room. */
struct mp_sender {
    int client;     /* its DME client, 0 to MP_ROOM_MAX - 1 */
    int host;       /* it is the room's host */
    unsigned slots; /* the game slots that belong to it, a bit each */
};

/* Returns the bytes a packed pad takes after its head, 0 when `size` bytes do not hold it. */
size_t mp_pad_bytes(const uint8_t* body, size_t size);

/* Returns whether `size` bytes are one whole message of the game's `channel` that `from` may send. */
int mp_message_valid(int channel, const uint8_t* body, size_t size, const struct mp_sender* from);

/* The same for the data of a net object of `type`. */
int mp_object_valid(int type, const uint8_t* data, size_t size, const struct mp_sender* from);

#endif
