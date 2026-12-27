/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The campaign online with no server: the players join by a code (openrac/net_code.h) and talk over
 * direct links (openrac/net_p2p.h). The host is the hub: every message of the control and state channels
 * goes to him and on from him, each hop in order and sent again until it is answered; the pads go
 * straight from player to player wherever the two can reach each other, through the host where they
 * cannot. The host's game is seat 0; he gives the joiners theirs.
 *
 * One at a time, this player's. Game thread only. */
#ifndef OPENRAC_RAC4_COOP_LINK_CODE_H
#define OPENRAC_RAC4_COOP_LINK_CODE_H

#include <stddef.h>
#include <stdint.h>

#include "coop_link.h"
#include "openrac/net_code.h"

enum coop_code_phase {
    COOP_CODE_OFF,
    COOP_CODE_HOSTING, /* the host, or a joiner who took his place: his code is up, players may join */
    COOP_CODE_KNOCKING, /* a joiner: waiting for the host's answer */
    COOP_CODE_SEATED,   /* a joiner with a seat */
    COOP_CODE_LOST      /* the host never answered (a seated joiner takes over from a host who left) */
};

/* Hosts a game for `most` players at the most (his own seat 0 is one). `port` 0 takes the usual one.
 * NULL when no socket could be had. */
const struct coop_link* coop_link_code_host(int most, int port);
/* Joins the game of a join code. NULL for a code that cannot be read. */
const struct coop_link* coop_link_code_join(const char* code);
/* Closes it all: the others are told. */
void coop_link_code_close(void);

/* Reads, answers and sends what is due. Each frame while no game runs; the link does it itself while
 * one does. */
void coop_link_code_tick(void);
int coop_link_code_phase(void);
/* This player's seat, -1 while he has none. */
int coop_link_code_seat(void);
/* The host's code, "" until it is known where he may be reached. */
const char* coop_link_code_text(void);
/* Whether the code names his outside address (a STUN server answered): otherwise only this network
 * reaches him. */
int coop_link_code_outside(void);
/* A joiner's reply code, for a host his knocks do not reach: "" until it is known. */
const char* coop_link_code_reply(void);
/* The host takes a joiner's reply code. Returns 0 for one of another game, or no code. */
int coop_link_code_take_reply(const char* reply);
/* Whether `seat` is reached directly from here (the host always is, for a joiner with a seat). */
int coop_link_code_direct(int seat);

/* `reached` 1: this player reached a movie (a level's first cutscene); 0: he goes to a new level, whose
 * movie is still to come (the host's 0 is everybody's). The others hear it. */
void coop_link_code_movie(int reached);
/* Of `seats` (those in the game), the ones this player's movie should wait for: heard, and not at
 * their movie yet, so that a level's first cutscene starts for all at once. 0 outside a code game. */
unsigned coop_link_code_movie_waits(unsigned seats);

/* This player's name for the others, from the next host or join on. */
void coop_link_code_name(const char* name);
/* The session of `seat`'s player (new for each who sits there), 0 for nobody, with his name. */
int32_t coop_link_code_member(int seat, char name[33]);
/* Whether `seat` keeps his seat but is not heard. */
int coop_link_code_away(int seat);
/* The game's number, the same in every program of it; 0 with no link. */
uint32_t coop_link_code_room(void);
/* The most players (the host's choice; a joiner knows only the seats). */
int coop_link_code_most(void);
/* The seat that leads the game: the host's, 0, until he left and another took his place. */
int coop_link_code_hub(void);

#endif
