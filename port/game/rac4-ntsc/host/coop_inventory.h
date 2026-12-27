/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked online co-op: each player's own weapons, their levels, experience and mods.
 *
 * The campaign gives every hero the one inventory the save keeps (hero_init_inventory, 0x00527050:
 * weapon_inventories[0] at 0x001D3F90), while multiplayer gives each player his own of the ten
 * (weapon_inventories[player]). Online the campaign's heroes past the first get their own as well:
 * the first hero's is the host's save, as on the disc. Each player keeps his own beside his card
 * (coop-inventory.bin; a player with none starts from his own save's), sends it to the host, and the
 * host puts it in before a meeting, so every game gets the same bytes in the meeting's copy. As the
 * player plays, his file follows his hero's inventory. */
#ifndef OPENRAC_RAC4_COOP_INVENTORY_H
#define OPENRAC_RAC4_COOP_INVENTORY_H

#include <stddef.h>
#include <stdint.h>

#include "openrac/guest.h"

/* The first byte of the inventory's messages on COOP_CONTROL (beside coop.c's SAY_*). */
#define COOP_INVENTORY_SAY 0x71

/* Sends a message of COOP_CONTROL to a seat; 0 when it could not go. */
typedef int (*coop_inventory_say_fn)(int to, const uint8_t* bytes, size_t size);

/* A co-op game begins for seat `own`: reads this player's own inventory from `card_dir` (his own card,
 * not the co-op one); with `clear`, empties the inventories of the heroes past the first (a fresh
 * program has them empty). */
void coop_inventory_begin(int own, const char* card_dir, int clear);
/* A guest sends his inventory to the host until the host has it. Often. */
void coop_inventory_tick(int own, int host, coop_inventory_say_fn say);
/* A message of COOP_CONTROL: 0 when it is not the inventory's, 1 when it was, 2 when the host has a new
 * inventory whole (a meeting puts it in). */
int coop_inventory_message(int from, int own, int host, const uint8_t* bytes, size_t size, coop_inventory_say_fn say);
/* The host's: whether an inventory of `seats` waits for a meeting to put it in (its hero has one). */
int coop_inventory_waiting(unsigned seats);
/* The host at a meeting, before the copies: puts the new inventories of `seats` in. */
void coop_inventory_meet_as_host(unsigned seats, int own);
/* After a meeting: whether this player's own inventory is in the game, from which on it is kept. */
void coop_inventory_met(int own);
/* Writes this player's hero's inventory to his file when it changed (`last`: the game ends). */
void coop_inventory_keep(int own, int last);
/* hero_init_inventory's end: online a hero past the first gets his own. */
void coop_inventory_attach(gaddr hero);

#endif /* OPENRAC_RAC4_COOP_INVENTORY_H */
