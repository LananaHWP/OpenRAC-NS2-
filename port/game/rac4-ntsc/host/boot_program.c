/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The loader's work at start-up. SCUS_974.65 is a small loader carrying the game WAD-compressed at
 * file offset 0x7080, as the records a level program is made of (Up Your Arsenal's two executables
 * are the same, rac3-pal/host/exec.c). The extractor unpacks them when the disc is set up
 * (tools/openrac_common/disc_files.py); here they are copied to their addresses. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "openrac/game_host.h"
#include "openrac/guest.h"

#define BOOT_RECORDS "programs/SCUS_974.65.records"
#define RAM_SIZE 0x02000000u
#define CRT0 0x001574E8u

/* Before a record's bytes: where they go, how many, what they are and the program's entry. */
typedef struct {
    uint32_t address, bytes, kind, entry;
} record_head;

/* The kinds of a record that go to memory; the others describe the program. */
enum { RECORD_BYTES = 1, RECORD_ZEROS = 8 };

void rac4_load_boot_program(void);

/* Says why the game cannot start and ends the port. */
static void cannot_start(const char* why) {
    fprintf(stderr, "rac4: %s %s: set the game up again\n", BOOT_RECORDS, why);
    exit(1);
}

/* Copies the boot program's records to their addresses. Ends the port without them. */
void rac4_load_boot_program(void) {
    const uint64_t length = openrac_disc_file_size(BOOT_RECORDS);

    /* A file larger than main memory is no program (nor is one that is not there). */
    if (length == 0 || length > RAM_SIZE) {
        cannot_start("is not among the disc's files");
    }

    const uint32_t size = (uint32_t)length;
    uint8_t* image = (uint8_t*)malloc(size);

    /* Read whole: the records say themselves where they end. */
    if (image == NULL || !openrac_disc_read_file(BOOT_RECORDS, image, length)) {
        cannot_start("cannot be read");
    }

    for (uint32_t at = 0; at + sizeof(record_head) <= size;) {
        record_head head;

        memcpy(&head, image + at, sizeof head);
        at += (uint32_t)sizeof head;

        /* A record cut short ends the program. */
        if (head.bytes > size - at) {
            break;
        }

        /* Only what fits in main memory is copied. */
        if ((head.kind == RECORD_BYTES || head.kind == RECORD_ZEROS) && head.address < RAM_SIZE
            && head.bytes <= RAM_SIZE - head.address) {
            memcpy(G(head.address), image + at, head.bytes);
        }

        at += head.bytes;
    }

    free(image);
    uint32_t first = 0;

    memcpy(&first, G(CRT0), sizeof first);

    /* The game's own entry has to be in place. */
    if (first == 0) {
        cannot_start("holds no game");
    }
}
