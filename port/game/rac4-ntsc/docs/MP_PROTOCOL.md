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
| Players | ten slots, ten heroes, ten DME clients, two on one console **C** | eight | ten, so no wide halves (rac3's `mp_wide.c`) |
| Voice | the same Nellymoser codec for a USB headset, its transforms VU0 programs **C** | the same | the port's own voice; `host/voice.c` |
| Clans, buddies, ladders, news, files | Medius requests in `src/net/lobby`, one function per request (`net_send_request_CLASS_TYPE`) **C** | the same requests | rac3's `mp_lobby.c`, `mp_stats.c`; not carried over yet |
| New requests | class 4: 0x1F, 0x23, 0x25, 0x28, 0x2A, 0x2D, 0x2F, 0x31, 0x33, 0x35, 0x37 **C**; what they ask **not studied** | not there | nothing |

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
| `OBJECT_PLAYER_DATA` | 0xC0 | each player | 18 replicated fields; the slot at +0x54; +0xB4 the mask of changed fields, local |
| `OBJECT_GAME_SETTINGS` | 0x1C4 | the host | ten names (16) and clans (8), skins +0xF0, teams +0xFA, clients +0x104, states +0x10E, ranks +0x124 and +0x14C, accounts +0x174, start +0x19C, players +0x1A6, mode +0x1A9, talkers +0x1AC, seed +0x1BC; the handle at +0x1C0 is each console's own |

The rules of the match are a third block, `match_rules` (0x58 bytes), sent on channel 23.

## 4. Channels

All are DME class 2. 0x0015DDF0 registers 0 to 18 and 0x0015E848 the rest right after it (0x0015DD78),
so the numbers follow the order **I** (the library hands out the next free id). Sizes are what each
handler returns **C**.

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

6, 7, 8 and 13 have receivers with no handler.

## 5. Modes and maps

Eleven maps, 41 to 54, each with a split-screen program 20 higher (22 programs) **C**; the table is in
`mp/mp_validate.c`. The mode is a number at settings +0x1A9; the code compares it with 0, 1 and 2.
Conquest 0, Capture the Flag 1, Deathmatch 2, King of the Hill 3, Juggernaut 4 are **I** and need a
look in the game. The lobby packs a game's options into words by a table of 70 rows of 16 bytes at
0x004B7210 of level 0 **C**; its columns are the word and the bits.

## 6. What stands

| Piece | File | State |
|---|---|---|
| The server's wire, frames, clock, keep-alive | `common/net`, shared with rac3 | tested |
| Link, login, list, create, join, seats, host change, kick, resume | `mp/mp_client.c` | tested against a server in memory, not against OpenRAC/Server |
| Checks of every message and object | `mp/mp_validate.c` | tested with broken and random input |
| Net objects | `mp/mp_objects.c` | tested with three consoles |
| No headset codec | `host/voice.c` | compiles; the game has not run with it |
| Binding to the game: `dme_*`, `func_01EC93E8` and its family, `net_send_message` | none | to do. The cuts are section 7 |
| Medius answers, clans, ladders, stats, results | none | to do |
| Online screens (`openrac/mp_front.h`), the game's message box, voice in the room and match | none | to do |

The server drops a client that said it resumes after 5 s of silence. So the keep-alive worker starts
with the login, before any load, and not with the room.

The game trusts what it receives: it indexes its hero, slot and moby tables with message bytes. The
checks cover indices, sizes, names, floats and who may speak. **Still open**: channel 4's fields and
the guber ids of channels 1, 3 and 12 are only size-checked, and channel 11's moby index needs the
map's count. The binding must check these before the game reads them.

## 7. Where the binding cuts

| Address | Function | Twin in rac3-pal/mp/libraries.tsv |
|---|---|---|
| 0x01E9E360, 0x01E9E6B0, 0x01E9E8C8 | `dme_connect`, `dme_connect_status`, `dme_disconnect` | func_0014ADD0, 0014B040, 0014B218 |
| 0x01E9EB08, 0x01E9E838 | `dme_join`, `dme_leave` | func_0014B448, 0014B1B8 |
| 0x01E9E798, 0x01E9E668, 0x01E9E630 | `dme_update`, `dme_get_time`, `dme_get_local_time` | func_0014B118, 0014B008 |
| 0x01E9E270, 0x01E9E198 | `dme_send_app`, `dme_send_message` | func_0014AD08, 0014CAB8 |
| 0x01E9E5D0, 0x01E9E0C0, 0x01E9DE38 | `dme_my_index`, `dme_set_timeouts`, `dme_initialize` | func_0014AF70, 0014AAB0 |
| 0x01EC95D0, 0x01EC9640 | object type and its callbacks | func_0016EE30, 0016EEB0 |
| 0x01EC93E8, 0x01EC94C0, 0x01EC96C0 | object create, find, send | func_0016EC18, 0016ED00, 0016EF40 |
| 0x01EC9530, 0x01EC9580, 0x01EC9730 | object functions not told apart yet | func_0016ED68, 0016EDD0 |
| 0x01ED5DD0, 0x01ED5E08 | `net_send_message` (Medius), `net_connect` | func_0017DFA8, 0017DFE0 |
| 0x01ED6098, 0x01ED6120, 0x01ED6218 | Medius update | func_0017E1A0, 0017E208, 0017E2D0 |
| 0x01E9A2B0 to 0x01E9A9A8 | `ez_net_*` | func_00136ED0 to 00137700 |

To switch it on: name the files of `mp/` in the game's host list, add the rows, and link
`openrac_transport` (Games.cmake does so for a host file called `mp_net.c`).

## 8. What the server needs (OpenRAC/Server)

No server was changed or asked. Each point is what this client sends or expects.

1. HELLO version `rac4-online-1`, and the family `rac4-60-1` with its own list, 2 to 10 players.
2. Width 10 in HELLO and seats 0 to 9 in `PARTY_SLOTS`.
3. Relay checks for the table in section 4, in place of rac3's: 19 and 20 are Deadlocked's join and
   slot channels, 5, 17, 21 and 23 are the host's alone, class 0 is nobody's.
4. Relay kinds 1, 2, 3, 8, 9 and 10. Kinds 4 to 7 never come. A settings record has 16 + 452 bytes
   and no trailer, a player's 16 + 192.
5. Movement: kind 10 with channel 9 and no bit of 0x50 may be thinned to the newest of each player
   (bit 25 of the body's word 0x14).
6. The advert: 126 bytes, version 1 (`mp_advert_write`). `PARTY_CREATE` and `PARTY_JOIN` go in their
   first form. A server that asks for CREATE2 and JOIN2 once the filters are negotiated needs those
   from the client first. **To confirm.**
7. `PARTY_RESUME` with the room's code, held session and token, for a client of extensions 0xA0
   (filters and rooms).
8. The hub: servers that list the family, and ladders and career bytes of Deadlocked's sizes.
9. Signed results: a schema for 0x4E8 byte tables of ten players and five modes.
