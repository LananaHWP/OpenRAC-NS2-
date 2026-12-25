# Deadlocked: online play

What the disc's net code does (NTSC-U, SCUS-974.65), what answers it in the port, and what is
missing. **C**: read in the matched C or the disc's data. **I**: inferred, with the reason. Nothing
here has been seen in a running game. Up Your Arsenal's study is
[MP_PROTOCOL.md](../../rac3-pal/docs/MP_PROTOCOL.md); its layers are the same, so only what differs is
written out.

## 1. The stack, against Up Your Arsenal's

| | Deadlocked | Up Your Arsenal | Port |
|---|---|---|---|
| Program | the net library is resident (`net.text` 0x01E9A000), the lobby is level 0, maps 41 to 54 **C** | an executable of its own, lobby level 39 | no second program to load |
| Libraries | SCE-RT 2.10 (build paths `scert_2.10_insomniac_branch`), DME, Medius client, rt_msg, rt_udp and rt_p2p, rt_crypt, plus rt_ssl and an HTTP, XML and web page client (SVO 2.11.0561) **C** | SCE-RT 2.7, no web client | answered above the libraries: no socket, cipher or DNAS |
| Servers | `ratchetdl-prod.pdonline.scea.com`, DNAS in both menus **C** | `randc3-master.online.scee.com` | the OpenRAC hub and game servers |
| Topology | client and server through a DME world; one console is host and owns the settings and the match **C** (0x0015A170 connects, 0x0015AA58 joins). Peer paths are in the library; whether the game takes them is not settled **I** | the same | every message is a relay of the game server |
| Players | ten slots, ten heroes, ten DME clients, two on one console **C** | eight | meant for 24 (section 9); ten until the game's tables are widened |
| Voice | the same Nellymoser codec for a USB headset, its transforms VU0 programs **C** | the same | the port's own voice; `host/voice.c` |
| Clans, buddies, ladders, news, files | Medius requests in `src/net/lobby`, one function per request (`net_send_request_CLASS_TYPE`) **C** | the same requests | Medius is never started (`host/mp_medius.c`); the port's own screens will ask the server |
| New requests | class 4: 0x1F, 0x23, 0x25, 0x28, 0x2A, 0x2D, 0x2F, 0x31, 0x33, 0x35, 0x37 **C**: 0x1F channel list, 0x23 chat text, 0x25 chat filter, 0x28 about clans, 0x2F create game, 0x31 clear and 0x33 set the game list's filter, 0x35 game information, 0x37 game list, from their callers; 0x2A has no caller, 0x2D (level 0, 0x0077CCD8) is not known | not there | nothing |

## 2. A room

`online_session_state` (0x00172160) is the net state block. Its +0 is the state: 5 library up, 6
connecting, 7 connected, 8 failed, 9 joining, 10 in the session **C**. +8 is the connection, +0x10 this
console's client, +0x14 and +0x18 its players and guests, +0x1C the clients present, +0x218 the
room's clock in ms, +0x250 set on the host, +0x254 the host's client, +0x258 set offline, +0x6C9
client to slot, +0x7F8 the send flags **C**. The time of a wait is 15 s (0x0015A170) **C**.

Joining **C**: connect, join DME's session, then channel 19 to the host (0x00160068). The host
answers on 21: 1 accepted, 2 full, 3 already in or not known to DME, 5 started, 7 refused account
(0x0015F368). It fills free slots and sends the whole settings object. Then channel 20 carries each
change of a slot. The state byte 7 and up is a match under way.

Rates **C** (0x0015ADA8): `dme_update` every frame; a game report every 15 s; the host counts as silent
after 1,200 ms; a keep-alive request once this client's stream is 1 s old. Up Your Arsenal's 1.5 s
is Deadlocked's 1 s. The movement stream goes out from 0x006E8DC8 as in Up Your Arsenal, four pad
samples to a message.

## 3. Net objects

Two types, as in Up Your Arsenal **C** (0x0015E848):

| Object | Bytes | Owner | Fields |
|---|---|---|---|
| `OBJECT_PLAYER_DATA` | 0xC0 | each player | 17 replicated fields (`rac4_mp_player_fields`); the slot at +0x54; +0xB4 the mask of changed fields, local |
| `OBJECT_GAME_SETTINGS` | 0x1C4 | the host | ten names (16) and clans (8), skins +0xF0, teams +0xFA, clients +0x104, states +0x10E, ranks +0x124 and +0x14C, accounts +0x174, start +0x19C, players +0x1A6, mode +0x1A9, talkers +0x1AC, seed +0x1BC; the handle at +0x1C0 is each console's own |

The rules of the match are a third block, `match_rules` (0x58 bytes), sent on channel 23.

## 4. Channels

All are DME class 2. 0x0015DDF0 registers 0 to 18 and 0x0015E848 the rest right after it (0x0015DD78),
so the numbers follow the order **C** (0x01E9E138 hands out the next number of the class, from 0).
Sizes are what each handler returns **C**.

| Id | Name | Bytes | Against Up Your Arsenal |
|---|---|---|---|
| 0 | `CHANNEL_PLAYER_STATE_CHANGE` | 0x1C | same |
| 1 | `CHANNEL_DAMAGE_EVENT` | 0x1C | 0x20 there; the aim is packed in three shorts |
| 2 | `CHANNEL_PROXIMITY_TRIGGER` | 3 | same |
| 3 | `CHANNEL_VEHICLE_UPDATE` | 0x18, 0x12 with bit 2 of byte 0 | 0x24 |
| 4 | `CHANNEL_PLAYER_KILLED` | 0x18 | 0xC |
| 5 | `CHANNEL_MATCH_STATE` | 0x4E8 | 0x68: here the state and every score table go together |
| 9 | `CHANNEL_PLAYER_STATE_STREAM` | 0x18 + 8 + packed bits, 0x11 more with bit 24 of word 0x14 | the same packing |
| 10 | `CHANNEL_PLAYER_SPAWN` | 0x20 | same |
| 11 | `CHANNEL_OBJECT_LINK` | 8 | same; no sender found |
| 12 | `CHANNEL_GUBER_EVENT` | 12 + bits 4 to 9 of word 0 | replaces channel 7's unit messages too |
| 14 | `CHANNEL_WEAPON_FIRE` | 0x28 | 0x24 |
| 15 | `CHANNEL_KNOCKBACK` | 0x10 | same |
| 16 | `CHANNEL_JUGGERNAUT` | 1 | new |
| 17 | `CHANNEL_PLAY_ON_ALONE` | 1 | new: the client named plays on offline with copies of its objects (0x00703588) |
| 18 | `CHANNEL_UNUSED_18` | 0x100 | new; no sender found |
| 19 to 22 | join request, slot update, join answer, talking flag | 0x58, 0x20, 0xF8, 4 | the answer is 4 bytes there; here it brings every name |
| 23 | `CHANNEL_MATCH_RULES` | 0x58 | new |

6, 7, 8 and 13 have receivers with no handler. The port uses 13 for its own hit claims, as Up Your
Arsenal's does.

## 5. Modes and maps

Eleven maps, 41 to 54, each with a split-screen program 20 higher (22 programs) **C**; the table is in
`host/mp_validate.c`. The mode is a number at settings +0x1A9: Conquest 0, Capture the Flag 1,
Deathmatch 2, King of the Hill 3, Juggernaut 4 **C** (the create screen's texts, in the order that
`mp_game_options_apply` turns into the number). The lobby packs a game's options into words by a table of 70 rows of 16 bytes at
0x004B7210 of level 0 **C**; its columns are the word and the bits.

## 6. What stands

Nothing here has run in the game or against a server.

| Piece | File | State |
|---|---|---|
| The server's wire, frames, clock, keep-alive; movement's repeats, playback; resends | `common/net` | tested; rac3 has its own copies until a later step |
| Link, login, list, create, join, seats, host change, kick, resume, movement over UDP | `host/mp_client.c` | tested against a server in memory with a third of the datagrams lost |
| Checks of every message and object, against the loaded map's own counts | `host/mp_validate.c`, `mp_ids.c` | tested with broken and random input |
| Net objects | `host/mp_objects.c`, `mp_netobj.c` | tested with three consoles, and through the game's calls |
| DME | `host/mp_dme.c`, `mp_net.c` | tested through the game's calls, on a room written in the test |
| Medius, the network adaptor | `host/mp_medius.c` | never started |
| No headset codec | `host/voice.c` | compiles |
| Hub, match start from the port's screens, results, ladders, clans, chat, voice | none | to do |
| Online screens (`openrac/mp_front.h`), the game's message box | none | to do |

The server drops a client that said it resumes after 5 s of silence. So the keep-alive worker starts
with the login, before any load, and not with the room.

## 7. Where the binding cuts

`libraries.tsv` names each function, at the end of the file. Until `rac4_mp_open` they answer that
there is no network, and a match with no network runs as on the disc.

- **Order.** The port's screens log in and enter the room. Then the game's own 0x0015D818 (start),
  0x0015A170 (connect) and 0x0015AA58 (join) run and find it done. `dme_update` calls the game back:
  joined, each client, the host. On the host 0x0015B498 then makes the settings object.
- **After a match** the game leaves (0x0015B370) and joins again. The server's room stays, so the
  players do not part. What another console sends in between waits, and objects are asked for again.
- **A lost link** sets the byte `online_session_state` + 0x1681 once the seat cannot be had back. The
  game then ends the match with its own message. The settings stay readable until it leaves.
- **Callbacks of objects** look their object up with `net_object_get_data` and some leave the id out
  (0x0015F110, 0x0015F1D0, 0x0015F228), so the port gives them the object the callback is about.
- **The host gives the settings up** when a match starts (0x0015F0D0). The port keeps them the host's
  and passes them on when he leaves.
- **Starting a match**: state 7 in slot 0, `settings` + 0x1A0 = the clock and 4 s, 0x0015F0D0, then the
  level through 0x0045CA60. Mode 15 of the frame loop waits for every player.

## 8. What the server needs (OpenRAC/Server)

No server was changed or asked. Each point is what this client sends or expects.

1. HELLO version `rac4-online-1`, and the family `rac4-60-1` with its own list.
2. Extensions in HELLO: `EXT_SECURE_UDP`, `EXT_RELAY_STATE`, `EXT_FILTERS`, `EXT_ROOMS` and
   `EXT_STATE_REPEAT`, with their meaning for Up Your Arsenal: packet 20's grant, movement in
   `PACKET_RELAY_STATE` over UDP or TCP, bundles with acknowledgements, a new generation with each
   change of the roster.
3. HELLO's width byte: the players this build can show, 10 now and 24 once section 9 is done. The
   ids have Up Your Arsenal's form (`mp_ids.h`): a room of 16 or fewer has the game's own bytes.
4. Relay checks for the table in section 4 in place of rac3's: 19 and 20 are the join and slot
   channels, 5, 17, 21 and 23 are the host's alone, class 0 is nobody's. Channel 13 is the port's
   hit claim, 52 bytes.
5. Relay kinds 1, 2, 3, 8, 9 and 10. Kinds 4 to 7 never come. A settings record has 16 + 452 bytes
   and no trailer, a player's 16 + 192.
6. Samples: channel 9 without a bit of 0x50, whole or its first ticks (bits 0x0C of body byte 0x17 are
   0x08), and copies of channels 0, 1, 3, 13, 14 and 15, which also go over TCP.
7. The advert: 126 bytes, version 1 (`mp_advert_write`). `PARTY_CREATE` and `PARTY_JOIN` go in their
   first form. A server that asks for CREATE2 and JOIN2 once the filters are negotiated needs those
   from the client first. **To confirm.**
8. `PARTY_RESUME` with the room's code, held session and token, and the count of frames that came; its
   answer ends with the server's count, and each side sends the rest again.
9. The hub: servers that list the family, and ladders and career bytes of Deadlocked's sizes.
10. Signed results: a schema for 0x4E8 byte tables of ten players and five modes, wider with 24.

## 9. Past ten players

Rooms are for 24. The wire, the ids and the port's rows are; the game's own memory is not, so
`MP_ROOM_LIMIT` is 10 until each row below is done as rac3's `mp_wide.c` does it.

Ids of 4 bits **C**:

| Where | What | Past 16 |
|---|---|---|
| 0x00511318 `guber_make_id` | creator << 28, category << 24, a use count in bits 12 to 23, the slot | bit 23 is the creator's fifth bit, the count 11 bits |
| 0x0015C6E8 | a shot's or a player's id: client << 28, type << 24, a count from 1 | the same bit |
| 0x0043BB28, 0x00446848 (level 41) | `id >> 28` against this client | `mp_uid_creator` |
| `guber_type7_elect_client` | `id >> 28` in a hash, the same on every console | stays |
| 0x0053C920 | an event's sender, bits 10 to 13 of its head | the relay's sender; `guber_type7_handle_control_event` takes the owner from it |
| 0x00703320, channel 14 | byte 2, `& 0xF` | bit 0x10 is free; the sender writes the whole number |
| 0x006EA9C8, 0x005198B8, 0x007034B8, channel 15 | byte 13, the high half is the kick | byte 15 has the whole slot; the game leaves it unset |
| 0x0054AFB8, 0x00703588, channels 16 and 17 | a byte cut to 4 bits | the whole byte |
| 0x00512748 | a moby's team, bits 11 to 14 | **to study** |
| settings +0x1AC | who talks, 16 bits | the port's own voice does not use it |

An id made by nobody (-1) has 15 there, and 31 with the fifth bit, which no client of 24 has.

Tables of ten rows **C**:

| Table | Rows |
|---|---|
| Settings object (0x1C4) | names, clans, skins, teams, clients, states, ranks, accounts |
| Join answer (channel 21, 0xF8) | names and clans |
| Match state (channel 5, 0x4E8) | every mode's score columns |
| `online_session_state` | clients present, client to slot, last heard, kept names, teams and values |
| 0x01F31380 | the players' network records, 0xAD0 each |
| `hero_list` and the heroes | ten of 0x31F0 bytes |
| 0x002121A0, `match_results` | copies for going on alone, results |

About 86 functions run to ten over them: 26 in the core and network files, 22 of level 0's screens
(which the port replaces), 15 of the game, the rest in the maps. The ids inside channel 12's events
are whole words, so bit 23 serves them.
