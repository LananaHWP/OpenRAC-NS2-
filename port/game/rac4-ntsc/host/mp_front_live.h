/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * What the live front end's files share: mp_front.c opens and draws it, mp_front_state.c shows the
 * server and the room, mp_front_drive.c carries out commands, mp_front_servers.c keeps the servers. */
#ifndef OPENRAC_RAC4_MP_FRONT_LIVE_H
#define OPENRAC_RAC4_MP_FRONT_LIVE_H

#include "mp_client.h"
#include "mp_front.h"
#include "mp_front_parts.h"
#include "openrac/mp_front.h"

/* mp_front.c */

/* Whether the online screens are up, and what closes them: the title menu is under them. */
int rac4_front_is_open(void);
void rac4_front_close(void);

/* mp_front_pictures.c */
int rac4_front_picture(int id, openrac_game_ui_image* out);
/* Forgets the pictures held, when another program came over the one they were read for. */
void rac4_front_pictures_reset(void);

/* mp_front_servers.c */

/* Lists the servers this player knows, and the one OPENRAC_SERVER names. */
void rac4_front_fill_servers(openrac_front_state* state, const char* here);
/* Asks them all again; at most every five seconds. */
void rac4_front_ask_servers(void);
/* Writes the address of the server `key`, "" for none that is listed. */
void rac4_front_server_address(uint64_t key, char out[262]);
/* The first server of the list, "" when there is none. */
void rac4_front_first_server(char out[262]);
/* Adds one by address. Returns 0 for a bad address or a full list. */
int rac4_front_add_server(const char* text, char out[262]);
void rac4_front_remove_server(uint64_t key);
/* Splits an address of the list. Returns the port, 0 for a bad one. */
int rac4_front_split(const char* text, char host[254]);

/* mp_front_state.c */

/* Fills the state from the client, the room and the launcher. */
void rac4_front_live(openrac_front_state* state);
uint64_t rac4_front_game_key(const char* code);
/* The slot of this console's player `seat` (0 or 1), -1 when it has none. */
int rac4_front_own_slot(const struct mp_client* c, int seat);
/* The map FIND GAME shows. */
void rac4_front_show_game(uint64_t key);
/* RESULTS are on show until the player leaves them. */
void rac4_front_results_seen(void);

/* mp_front_drive.c */
void rac4_front_command(const openrac_front_command* command);
/* Each frame: what waits for the server. */
void rac4_front_tick(void);
void rac4_front_fill_messages(openrac_front_state* state);
/* Goes online, to the last server or the first of the list. */
void rac4_front_go_online(void);
/* The address of the server this player is on or on the way to, "" for none. */
const char* rac4_front_here(void);

#endif
