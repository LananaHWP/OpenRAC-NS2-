/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (c) 2026 the OpenRAC contributors */

/*
 * LoadExecPS2 (game/common/lib/load_exec.c, game/rac4-ntsc/host/exec.c): Deadlocked asks for itself with
 * two arguments; the entry gets the jump, clean memory with the program in it and crt0's argument block
 * with the path and the arguments. The disc's network settings are not started. No byte of the game. */
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/common/lib/load_exec.h"
#include "openrac/guest.h"

void func_0012D9D8(gaddr path, int argc, gaddr argv);
void rac4_exec_reload(void);

#define BLOCK 0x001BD300u
#define PATH 0x00171830u
#define ARGV 0x00200000u
#define STRINGS 0x00200100u

static uint8_t memory[0x02000000];
uint8_t* openrac_guest_base = memory;

static int resets, overlay = 7;

#define CHECK(ok)                                                                                  \
    do {                                                                                           \
        if (!(ok)) {                                                                               \
            fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #ok);                               \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

void openrac_game_program_replaced(void) {
    ++resets;
}
void openrac_game_kernel_reset(void) {
    ++resets;
}
void rac4_sound_reset(void) {
    ++resets;
}
void openrac_game_restore_overlay(int number) {
    overlay = number;
}
/* The program, copied after the memory is cleared. */
void rac4_load_boot_program(void) {
    CHECK(GREF(uint32_t, ARGV) == 0);
    memcpy(G(0x001574E8u), "crt0", 4);
}

static const char* argument(int k) {
    return (const char*)G(GREF(gaddr, BLOCK + 4u + 4u * (gaddr)k));
}

int main(void) {
    static volatile int asked;

    /* Nothing asked for yet: no arguments. */
    openrac_load_exec_write_arguments(BLOCK);
    CHECK(GREF(int32_t, BLOCK) == 0);

    if (setjmp(*openrac_load_exec_jump()) == 0) {
        strcpy((char*)G(STRINGS), "multi");
        strcpy((char*)G(STRINGS + 16u), "BOPT=0102");
        GREF(gaddr, ARGV) = STRINGS;
        GREF(gaddr, ARGV + 4u) = STRINGS + 16u;

        /* The network settings: the game goes on. */
        strcpy((char*)G(PATH), "cdrom0:\\NETGUI\\NTGUI.ELF;1");
        func_0012D9D8(PATH, 2, ARGV);

        asked = 1;
        strcpy((char*)G(PATH), "cdrom0:\\SCUS_974.65;1");
        func_0012D9D8(PATH, 2, ARGV);
        CHECK(!"the program that asked came back");
    }

    CHECK(asked == 1);
    rac4_exec_reload();
    CHECK(resets == 3 && overlay == OPENRAC_OVERLAY_EXE);
    CHECK(memcmp(G(0x001574E8u), "crt0", 4) == 0);
    CHECK(GREF(int32_t, BLOCK) == 3);
    CHECK(strcmp(argument(0), "cdrom0:\\SCUS_974.65;1") == 0);
    CHECK(strcmp(argument(1), "multi") == 0 && strcmp(argument(2), "BOPT=0102") == 0);
    return 0;
}
