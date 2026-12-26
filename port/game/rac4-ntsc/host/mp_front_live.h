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
#include "openrac/mp_listing.h"

/* The version of the rooms' rules this game speaks: the first byte of their packets. */
#define RAC4_FRONT_POLICY 1

/* mp_front.c */

/* Whether the online screens are up, and what closes them: the title menu is under them. */
int rac4_front_is_open(void);
void rac4_front_close(void);
/* They begin with the co-op games the next time they open (title_coop.c). */
void rac4_front_want_coop(void);

/* mp_front_pictures.c */
int rac4_front_picture(int id, openrac_game_ui_image* out);
/* Forgets the pictures held, when another program came over the one they were read for. */
void rac4_front_pictures_reset(void);
/* Reads the file of the table's entry `entry`, in the group that starts at `start`: NULL when it has
 * not `least` bytes. The caller frees it. */
uint8_t* rac4_front_read_file(uint32_t start, uint32_t entry, uint32_t least);
/* The photo of map `map` as `rgba`, `side` pixels square, a half of its size or less. */
int rac4_front_photo_pixels(int map, int side, uint8_t* rgba);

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

/* mp_front_link.c: the server beyond the room, and the hub */

/* An open game and its room's rules, which say nothing on a server without filters. */
struct rac4_front_listed {
    struct mp_game game;
    openrac_listing rules;
};

/* Before a server is opened (rac4_mp_open). */
void rac4_front_link_opening(void);
/* Each frame, before and after the login. */
void rac4_front_link_tick(void);
/* The player leaves online play. */
void rac4_front_link_close(void);
/* Signs in at the hub under `name`, unless that is done or on its way. */
void rac4_front_hub_open(const char* name);
/* The address of the hub once it turned out to be a game server's, "" otherwise. */
const char* rac4_front_hub_direct(void);
/* Asks for the open games, and the last answer. */
void rac4_front_ask_games(void);
const struct rac4_front_listed* rac4_front_listed(int* count);
/* Whether one came since the login. */
int rac4_front_is_listed(void);

/* mp_front_person.c: whoever is on the server */

/* Fills what every list shows of the player with `session`: names, card, flags, powers. */
void rac4_front_person(openrac_front_person* out, int32_t session, const char* name);
/* The flags alone, for a line of chat. */
uint32_t rac4_front_person_flags(int32_t session);
/* Copies a name without the tag a server puts behind it. */
void rac4_front_bare_name(char* out, size_t size, const char* name);
/* Carries out a command about one player. Returns 0 when it is not one, or about somebody only the
 * launcher knows. */
int rac4_front_person_command(const openrac_front_command* command);
/* Tells the staff's acts and reasons to the state. */
void rac4_front_fill_staff(openrac_front_state* state);
/* The services of the port's own Multiplayer tab (mp_front_tab.c). */
void rac4_front_tab_open(void);

/* mp_front_state.c */

/* Fills the state from the client, the room and the launcher. */
void rac4_front_live(openrac_front_state* state);
uint64_t rac4_front_game_key(const char* code);
/* The number an invitation of this server has in a state. */
uint32_t rac4_front_invitation_id(uint64_t id);
/* The team a player goes to when the staff moves them. */
int rac4_front_next_team(int32_t session);
/* The slot of this console's player `seat` (0 or 1), -1 when it has none. */
int rac4_front_own_slot(const struct mp_client* c, int seat);
/* The map FIND GAME shows. */
void rac4_front_show_game(uint64_t key);
/* RESULTS are on show until the player leaves them. */
void rac4_front_results_seen(void);

/* mp_front_drive.c */
/* A box with a trouble, and one with something good to know. */
void rac4_front_tell(const char* title, const char* text);
void rac4_front_say_note(const char* title, const char* text);
/* Takes or refuses an invitation of a player of this server. */
int rac4_front_answer_invitation(uint64_t id, int accept);
/* Into the game of a player here. Returns 0 when the server is not asked. */
int rac4_front_follow(int32_t session);
void rac4_front_command(const openrac_front_command* command);
/* Each frame: what waits for the server. */
void rac4_front_tick(void);
void rac4_front_fill_messages(openrac_front_state* state);
/* Goes online, to the last server or the first of the list. */
void rac4_front_go_online(void);
/* The address of the server this player is on or on the way to, "" for none. */
const char* rac4_front_here(void);

#endif
