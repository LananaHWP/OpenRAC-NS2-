/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Deadlocked's online play without a disc or a network: the checks of every message, and consoles
 * that log in, list, host, join, share net objects, play, lose their link and change host against a
 * small server in memory, whose links are slow, cut frames into pieces and drop movement. */
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The test's clock stands in for the host's: every wait passes at once. */
#include "openrac/net_frame.h"
static int64_t now_ms = 1000;
#define openrac_net_ms() now_ms
#include "../game/rac4-ntsc/mp/mp_client.c"
#include "../game/rac4-ntsc/mp/mp_objects.c"
#undef openrac_net_ms
#include "openrac/game_host.h"

#define CONSOLES 3
#define LATENCY 180

/* ---- The server ---- */

struct piece {
    struct piece* next;
    int64_t due;
    size_t size, at;
    uint8_t bytes[];
};

struct pipe {
    struct piece *first, *last;
};

struct openrac_transport {
    int open, broken;
    int32_t session;
    struct pipe up, down;
    uint8_t in[MP_FRAME_MAX * 4];
    size_t in_len;
    char name[33];
};

static struct {
    struct openrac_transport links[16];
    int count, down; /* `down`: takes no connection */
    int32_t next_session, host, epoch;
    int in_room, members, capacity;
    struct {
        int32_t session;
        int link, seat;
        char name[33];
    } member[MP_ROOM_MAX];
    uint8_t advert[512];
    size_t advert_size;
    int relayed, thinned, resumes;
} server;

static void pipe_put(struct pipe* p, const uint8_t* bytes, size_t size) {
    struct piece* piece = malloc(sizeof *piece + size);

    *piece = (struct piece){.due = now_ms + LATENCY / 2, .size = size};
    memcpy(piece->bytes, bytes, size);
    *(p->last ? &p->last->next : &p->first) = piece;
    p->last = piece;
}

/* At most `size` bytes that are due, in pieces of seven or 900 bytes to cut frames anywhere. */
static size_t pipe_take(struct pipe* p, uint8_t* out, size_t size) {
    struct piece* piece = p->first;
    static unsigned turn;

    if (!piece || piece->due > now_ms) {
        return 0;
    }

    size_t n = piece->size - piece->at;
    const size_t cut = turn++ % 3 ? 900 : 7;

    n = n < size ? n : size;
    n = n < cut ? n : cut;
    memcpy(out, piece->bytes + piece->at, n);
    piece->at += n;

    if (piece->at == piece->size) {
        p->first = piece->next;
        p->last = p->first ? p->last : NULL;
        free(piece);
    }

    return n;
}

openrac_transport* openrac_transport_connect(
    const char* host, const char* port, int wait, const char* plain, openrac_ticket** ticket
) {
    (void)wait, (void)plain, (void)ticket;
    assert(!strcmp(host, "play.example") && !strcmp(port, "7200"));

    if (server.down) {
        return NULL;
    }

    struct openrac_transport* t = &server.links[server.count++];

    memset(t, 0, sizeof *t);
    t->open = 1;

    return t;
}

int openrac_transport_write(openrac_transport* t, const uint8_t* data, size_t size) {
    if (t->broken) {
        return 0;
    }

    /* The socket takes part of a large batch. */
    size = size > 700 ? 700 : size;
    pipe_put(&t->up, data, size);
    return (int)size;
}

int openrac_transport_read(openrac_transport* t, uint8_t* data, size_t size) {
    const size_t n = pipe_take(&t->down, data, size);

    return n ? (int)n : t->broken ? 0 : -1;
}

static const char key[] = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
static char expected[65];

void openrac_transport_close(openrac_transport* t) {
    t->open = 0;
}
void openrac_transport_forget(openrac_ticket** ticket) {
    *ticket = NULL;
}
void openrac_transport_expect_key(openrac_transport* t, const char* k) {
    (void)t;
    snprintf(expected, sizeof expected, "%s", k);
}
const char* openrac_transport_peer_key(const openrac_transport* t) {
    (void)t;
    return key;
}
int openrac_transport_secure(const openrac_transport* t) {
    (void)t;
    return 1;
}
const char* openrac_env_string(const char* name) {
    (void)name;
    return NULL;
}
const char* openrac_build_commit(void) {
    return "test";
}
struct openrac_online_mod openrac_game_online_mod(unsigned index) {
    (void)index;
    return (struct openrac_online_mod){0};
}
enum openrac_login_result openrac_player_answer(
    int hub, const char* challenge, size_t length, char* answer, size_t capacity
) {
    assert(!hub && length == 5 && !memcmp(challenge, "prove", 5));
    snprintf(answer, capacity, "proof");
    return OPENRAC_LOGIN_PLAYER;
}

static uint8_t frame[MP_FRAME_MAX];
static size_t frame_len;

static void s_begin(int packet) {
    frame_len = 4;
    openrac_net_put_u8(frame, &frame_len, packet);
}
static void s_u8(int v) {
    openrac_net_put_u8(frame, &frame_len, v);
}
static void s_i32(int32_t v) {
    openrac_net_put_i32(frame, &frame_len, v);
}
static void s_text(const char* s) {
    openrac_net_put_text(frame, &frame_len, s);
}
static void s_bytes(const void* p, size_t n) {
    openrac_net_put_bytes(frame, &frame_len, p, n);
}
static void s_send(int link) {
    openrac_net_put_length(frame, 0, frame_len);

    if (!server.links[link].broken) {
        pipe_put(&server.links[link].down, frame, frame_len);
    }
}
static void s_room(void) {
    for (int i = 0; i < server.members; i++) {
        s_send(server.member[i].link);
    }
}

static void s_offer(int link) {
    s_begin(PACKET_UDP);
    s_i32(0), s_i32(0), s_i32(7200);
    s_u8(FEATURE_KEYS | FEATURE_KICK);
    s_bytes("TOKEN123", 8);
    s_u8(OFFER_CHAT | OFFER_FILTERS | OFFER_ROOMS | OFFER_RECONNECT);
    s_send(link);
}

static void s_info(int link) {
    s_begin(PACKET_PARTY);
    s_u8(PARTY_INFO), s_text("ABCD"), s_i32(server.host), s_u8(server.members);

    for (int i = 0; i < server.members; i++) {
        s_i32(server.member[i].session), s_text(server.member[i].name);
    }

    s_text(""), s_i32(server.epoch), s_u8(0);
    s_send(link);
}

static void s_slots(void) {
    s_begin(PACKET_PARTY);
    s_u8(PARTY_SLOTS), s_u8(server.members);

    for (int i = 0; i < server.members; i++) {
        s_i32(server.member[i].session), s_u8(server.member[i].seat);
    }

    s_u8(server.capacity);
    s_room();
}

static void s_enter(int link) {
    int seat = 0;

    for (int i = 0; i < server.members; i++) {
        if (server.member[i].seat == seat) {
            seat++;
            i = -1;
        }
    }

    server.member[server.members].session = server.links[link].session;
    server.member[server.members].link = link;
    server.member[server.members].seat = seat;
    memcpy(server.member[server.members++].name, server.links[link].name, 33);
}

static void s_drop(int32_t session) {
    for (int i = 0; i < server.members; i++) {
        if (server.member[i].session == session) {
            server.members--;
            memmove(
                &server.member[i],
                &server.member[i + 1],
                (size_t)(server.members - i) * sizeof server.member[0]
            );
            break;
        }
    }

    if (session == server.host && server.members) {
        server.host = server.member[0].session;
        s_begin(PACKET_PARTY);
        s_u8(PARTY_HOST_CHANGED), s_i32(server.host), s_i32(++server.epoch);
        s_room();
    }

    s_begin(PACKET_PARTY);
    s_u8(PARTY_LEFT), s_i32(session);
    s_room();
}

static void s_frame(int link, int packet, openrac_net_reader r) {
    struct openrac_transport* t = &server.links[link];
    char text[64];

    if (packet == PACKET_HELLO) {
        assert(openrac_net_read_field(&r, text, sizeof text) && !strcmp(text, MP_VERSION));
        assert(openrac_net_read_field(&r, t->name, sizeof t->name));
        t->session = ++server.next_session;
        s_begin(PACKET_HELLO), s_i32(t->session), s_send(link);
        s_offer(link);
    } else if (packet == PACKET_ACCOUNT) {
        const int op = openrac_net_read_u8(&r);

        s_begin(PACKET_ACCOUNT);

        if (op == ACCOUNT_BEGIN) {
            s_u8(ACCOUNT_CHALLENGE), s_text("prove");
        } else {
            assert(op == ACCOUNT_PROOF);
            s_u8(ACCOUNT_LOGGED_IN), s_i32(0), s_i32(100 + t->session), s_text(t->name);
            s_text(""), s_u8(0);
        }

        s_send(link);
    } else if (packet == PACKET_TIME && r.n == 8) {
        s_begin(PACKET_TIME), s_bytes(r.p, 8);
        s_i32((int32_t)((now_ms + 50000) >> 32)), s_i32((int32_t)(now_ms + 50000));
        s_send(link);
    } else if (packet == PACKET_RELAY) {
        const int32_t target = openrac_net_read_i32(&r);

        server.relayed++;

        /* The server thins movement: every third sample is lost. */
        if (r.p[0] == RELAY_TYPED && !(r.p[1] & MP_RELIABLE) && ++server.thinned % 3 == 0) {
            return;
        }

        for (int i = 0; i < server.members; i++) {
            if (server.member[i].session != t->session
                && (!target || server.member[i].session == target)) {
                s_begin(PACKET_RELAY), s_i32(t->session), s_bytes(r.p, r.n);
                s_send(server.member[i].link);
            }
        }
    } else if (packet == PACKET_PARTY) {
        switch (openrac_net_read_u8(&r)) {
            case PARTY_CREATE:
                openrac_net_read_field(&r, text, sizeof text);
                assert(openrac_net_read_field(&r, text, sizeof text) && !strcmp(text, MP_FAMILY));
                openrac_net_read_u8(&r);
                server.capacity = openrac_net_read_u8(&r);
                server.host = t->session;
                server.epoch = 1;
                server.in_room = 1;
                s_enter(link), s_info(link), s_slots();
                break;
            case PARTY_ADVERT:
                memcpy(server.advert, r.p, r.n);
                server.advert_size = r.n;
                break;
            case PARTY_LIST:
                s_begin(PACKET_PARTY), s_u8(PARTY_LIST), s_u8(1);
                s_text("ABCD"), s_text("Host"), s_u8(server.members), s_u8(server.capacity);
                s_text("");
                s_u8((int)(server.advert_size >> 8)), s_u8((int)server.advert_size);
                s_bytes(server.advert, server.advert_size);
                s_send(link);
                break;
            case PARTY_JOIN:
                openrac_net_read_field(&r, text, sizeof text);

                if (strcmp(text, "ABCD") || server.members >= server.capacity) {
                    s_begin(PACKET_ERROR), s_u8(ERROR_PARTY_NOT_FOUND), s_send(link);
                    break;
                }

                for (int i = 0; i < server.members; i++) {
                    s_begin(PACKET_PARTY), s_u8(PARTY_JOINED), s_i32(t->session), s_text(t->name);
                    s_send(server.member[i].link);
                }

                s_enter(link), s_info(link), s_slots();
                break;
            case PARTY_LEAVE:
                s_drop(t->session);
                break;
            case PARTY_RESUME: {
                openrac_net_read_field(&r, text, sizeof text);
                const int32_t held = openrac_net_read_i32(&r);

                assert(r.n == 8 && !memcmp(r.p, "TOKEN123", 8));
                server.resumes++;
                t->session = held;

                for (int i = 0; i < server.members; i++) {
                    if (server.member[i].session == held) {
                        server.member[i].link = link;
                    }
                }

                s_begin(PACKET_HELLO), s_i32(held), s_send(link);
                s_offer(link), s_info(link), s_slots();
                break;
            }
            default:
                break;
        }
    }
}

static void s_run(void) {
    for (int i = 0; i < server.count; i++) {
        struct openrac_transport* t = &server.links[i];
        size_t n;

        while (!t->broken && (n = pipe_take(&t->up, t->in + t->in_len, 1024))) {
            t->in_len += n;

            while (t->in_len >= 4) {
                openrac_net_reader r = {t->in, 4};
                const size_t size = (size_t)openrac_net_read_i32(&r);

                if (t->in_len < size + 4) {
                    break;
                }

                s_frame(i, t->in[4], (openrac_net_reader){t->in + 5, size - 1});
                memmove(t->in, t->in + size + 4, t->in_len - size - 4);
                t->in_len -= size + 4;
            }
        }
    }
}

/* ---- The consoles ---- */

struct console {
    struct mp_client client;
    struct mp_objects objects;
    uint8_t memory[MP_OBJECTS][GAME_SETTINGS_BYTES];
    int ready, closed, refused, listed, entered, left, kicked, departed, host_now;
    int created, destroyed, messages, moves, last_channel;
    unsigned last_move;
};

static struct console console[CONSOLES];

static void on_ready(void* u) {
    ((struct console*)u)->ready++;
}
static void on_closed(void* u, int reason) {
    ((struct console*)u)->closed = reason;
}
static void on_refused(void* u, int reason) {
    ((struct console*)u)->refused = reason + 1;
}
static void on_listed(void* u) {
    ((struct console*)u)->listed++;
}
static void on_entered(void* u) {
    ((struct console*)u)->entered++;
}
static void on_left_room(void* u, int kicked) {
    struct console* c = u;
    c->left++;
    c->kicked = kicked;
    mp_objects_reset(&c->objects);
}
static void on_departed(void* u, int32_t session, int client) {
    struct console* c = u;
    (void)session;
    c->departed++;
    mp_objects_departed(&c->objects, client);
}
static void on_host_changed(void* u, int before, int now) {
    struct console* c = u;
    (void)before;
    c->host_now = now;
    mp_objects_host(&c->objects, now);
}
static void on_message(void* u, int client, int channel, const uint8_t* body, size_t size) {
    struct console* c = u;
    (void)client;
    assert(size);
    c->messages++;
    c->last_channel = channel;

    if (channel == CHANNEL_PLAYER_STATE_STREAM) {
        /* Never backwards, whatever was lost. */
        assert(body[0] > c->last_move);
        c->last_move = body[0];
        c->moves++;
    }
}
static void on_object(void* u, int32_t session, int kind, openrac_net_reader body) {
    mp_objects_receive(&((struct console*)u)->objects, session, kind, body);
}
static uint8_t* memory_of(void* u, int row, int type) {
    (void)type;
    return ((struct console*)u)->memory[row];
}
static void on_created(void* u, int row, const struct mp_object* o) {
    (void)row, (void)o;
    ((struct console*)u)->created++;
}
static void on_updated(void* u, int row, const struct mp_object* o, int field) {
    (void)u, (void)row, (void)o, (void)field;
}
static void on_destroyed(void* u, int row, const struct mp_object* o) {
    (void)row, (void)o;
    ((struct console*)u)->destroyed++;
}

static void console_init(struct console* c) {
    memset(c, 0, sizeof *c);
    c->host_now = -1;
    const struct mp_events events = {.user = c, .ready = on_ready, .closed = on_closed,
        .refused = on_refused, .listed = on_listed, .entered = on_entered, .left = on_left_room,
        .departed = on_departed, .host = on_host_changed, .message = on_message,
        .object = on_object};
    const struct mp_object_host host = {c, memory_of, on_created, on_updated, on_destroyed};

    mp_client_init(&c->client, &events);
    mp_objects_init(&c->objects, &c->client, &host);
}

/* `ms` pass in frames of 16. */
static void run(int ms) {
    for (int64_t until = now_ms + ms; now_ms < until; now_ms += 16) {
        s_run();

        for (int i = 0; i < CONSOLES; i++) {
            if (console[i].client.events.user) {
                mp_client_pump(&console[i].client);
                mp_client_deliver(&console[i].client);
                mp_objects_send(&console[i].objects);
            }
        }
    }
}

static void run_loading(int ms) {
    for (int64_t until = now_ms + ms; now_ms < until; now_ms += 16) {
        s_run();
    }
}

static int row_of(const struct console* c, int type, int client) {
    for (int i = 0; i < MP_OBJECTS; i++) {
        const struct mp_object* o = &c->objects.row[i];

        if (o->id && o->type == type && (client < 0 || o->owner == client)) {
            return i;
        }
    }

    return -1;
}

static void put_le32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)(v >> 8 * i);
    }
}

static void settings_fill(uint8_t* d, int players) {
    for (int i = 0; i < MP_ROOM_MAX; i++) {
        d[SETTINGS_CLIENTS + i] = (uint8_t)(i < players ? i : 0xFF);
        d[SETTINGS_TEAMS + i] = (uint8_t)(i < players ? i & 1 : 0xFF);
    }

    d[SETTINGS_PLAYERS] = (uint8_t)players;
    d[SETTINGS_MODE] = MODE_DEATHMATCH;
}

static void player_make(struct console* c, int slot) {
    const int row = mp_objects_create(&c->objects, OBJECT_PLAYER_DATA);

    assert(row >= 0);
    put_le32(c->memory[row] + PLAYER_SLOT, (uint32_t)slot);
    c->memory[row][0x10] = (uint8_t)(0x40 + slot);
}

/* ---- The tests ---- */

static size_t pad_body(uint8_t body[64], unsigned sequence, unsigned mask, const uint8_t* bits, size_t n) {
    memset(body, 0, 64);
    body[0] = (uint8_t)sequence;
    put_le32(body + 0x14, mask << 28);
    memcpy(body + 0x20, bits, n);
    return 0x20 + n;
}

static void test_checks(void) {
    const struct mp_sender me = {.client = 1, .slots = 1u << 1}, host = {.client = 0, .host = 1, .slots = 1};
    const struct mp_sender nobody = {.client = -1};
    static uint8_t b[0x600];

    /* One size each, and every other size refused, for a zeroed body of the sender's own slot. */
    static const struct { int channel; size_t size; } sizes[] = {
        {CHANNEL_DAMAGE_EVENT, 0x1C}, {CHANNEL_PROXIMITY_TRIGGER, 3}, {CHANNEL_PLAYER_KILLED, 0x18},
        {CHANNEL_MATCH_STATE, 0x4E8}, {CHANNEL_OBJECT_LINK, 8}, {CHANNEL_GUBER_EVENT, 12},
        {CHANNEL_KNOCKBACK, 0x10}, {CHANNEL_JUGGERNAUT, 1}, {CHANNEL_PLAY_ON_ALONE, 1},
        {CHANNEL_TALKING_FLAG, 4}, {CHANNEL_MATCH_RULES, 0x58}, {CHANNEL_SLOT_UPDATE, 0x20},
        {CHANNEL_PLAYER_STATE_CHANGE, 0x1C}, {CHANNEL_PLAYER_SPAWN, 0x20}, {CHANNEL_WEAPON_FIRE, 0x28},
    };

    for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
        for (size_t n = 0; n < sizeof b; n++) {
            assert(mp_message_valid(sizes[i].channel, b, n, &host) == (n == sizes[i].size));
        }

        assert(!mp_message_valid(sizes[i].channel, b, sizes[i].size, &nobody));
    }

    /* Only the host speaks for the match; a player only for their own slot. */
    assert(!mp_message_valid(CHANNEL_MATCH_STATE, b, 0x4E8, &me));
    assert(!mp_message_valid(CHANNEL_MATCH_RULES, b, 0x58, &me));
    assert(!mp_message_valid(CHANNEL_PLAY_ON_ALONE, b, 1, &me));
    assert(!mp_message_valid(CHANNEL_PLAYER_SPAWN, b, 0x20, &me));
    b[0] = 1;
    assert(mp_message_valid(CHANNEL_PLAYER_SPAWN, b, 0x20, &me));
    b[0] = 200;
    assert(!mp_message_valid(CHANNEL_PLAYER_SPAWN, b, 0x20, &host));
    b[0] = 4; /* the short vehicle state */
    b[7] = 2;
    assert(mp_message_valid(CHANNEL_VEHICLE_UPDATE, b, 0x12, &me));
    assert(!mp_message_valid(CHANNEL_VEHICLE_UPDATE, b, 0x18, &me));
    memset(b, 0, 16);
    put_le32(b, 5 << 4);
    assert(mp_message_valid(CHANNEL_GUBER_EVENT, b, 17, &me));
    assert(!mp_message_valid(CHANNEL_GUBER_EVENT, b, 16, &me));
    memset(b, 0, 16);
    put_le32(b + 4, 0x7FC00000);
    assert(!mp_message_valid(CHANNEL_KNOCKBACK, b, 16, &me));
    memset(b, 0, 16);
    b[0x0D] = 0x0A;
    assert(!mp_message_valid(CHANNEL_KNOCKBACK, b, 16, &me));
    b[0x0D] = 0;

    /* Names without an end, and slots past the table. */
    memset(b, 0, 0x20);
    b[0] = 1;
    assert(mp_message_valid(CHANNEL_SLOT_UPDATE, b, 0x20, &me));
    memset(b + 7, 'A', 16);
    assert(!mp_message_valid(CHANNEL_SLOT_UPDATE, b, 0x20, &me));
    memset(b, 0, 0x20);
    put_le32(b, 10);
    assert(!mp_message_valid(CHANNEL_SLOT_UPDATE, b, 0x20, &host));
    put_le32(b, 0xFFFFFFFF);
    assert(!mp_message_valid(CHANNEL_SLOT_UPDATE, b, 0x20, &host));
    memset(b, 0, sizeof b);
    put_le32(b, 1);
    assert(mp_message_valid(CHANNEL_ROOM_JOIN_REQUEST, b, 0x58, &me));
    put_le32(b + 0x0C, 0x7FFFFFFF); /* kept places past the table */
    assert(!mp_message_valid(CHANNEL_ROOM_JOIN_REQUEST, b, 0x58, &me));
    put_le32(b + 0x0C, 0);
    put_le32(b, 3);
    assert(!mp_message_valid(CHANNEL_ROOM_JOIN_REQUEST, b, 0x58, &me));
    put_le32(b, 1);
    assert(mp_message_valid(CHANNEL_ROOM_JOIN_ANSWER, b, 0xF8, &host));
    memset(b + 5, 'A', 16);
    assert(!mp_message_valid(CHANNEL_ROOM_JOIN_ANSWER, b, 0xF8, &host));

    /* The pad: no change, one flip, three flips, a whole word, cut short, with the 17 bytes. */
    static const uint8_t flips[] = {0x08, 0x00, 0x00}; /* 0000 1 */
    static const uint8_t open_flips[] = {0x00, 0x00, 0x00, 0x00};
    uint8_t pad[64];
    size_t n = pad_body(pad, 1, 0, flips, 0);

    assert(mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n, &me));
    assert(!mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n + 1, &me));
    n = pad_body(pad, 1, 1, flips, 1);
    assert(mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n, &me));
    assert(!mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n - 1, &me));
    n = pad_body(pad, 1, 1, open_flips, 3); /* 19 bits */
    assert(mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n, &me));
    assert(!mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n - 1, &me));
    pad[0x17] |= 1;
    assert(mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n + 17, &me));
    assert(!mp_message_valid(CHANNEL_PLAYER_STATE_STREAM, pad, n, &me));

    /* Random bytes at every channel: no read outside (the sanitizer's word) and no odd channel. */
    srand(4);

    for (int round = 0; round < 200000; round++) {
        const size_t size = (size_t)rand() % 0x60;
        uint8_t* exact = malloc(size + !size);

        for (size_t i = 0; i < size; i++) {
            exact[i] = (uint8_t)rand();
        }

        const int channel = rand() % 40 - 4;
        const int valid = mp_message_valid(channel, exact, size, &host);

        assert(!valid || (channel >= 0 && channel < MP_CHANNELS));
        mp_object_valid(rand() % 4, exact, size, &host);
        struct mp_advert a;
        mp_advert_read(&a, exact, size);
        free(exact);
    }

    /* The settings. */
    static uint8_t s[GAME_SETTINGS_BYTES];

    settings_fill(s, 2);
    assert(mp_object_valid(OBJECT_GAME_SETTINGS, s, sizeof s, &host));
    assert(!mp_object_valid(OBJECT_GAME_SETTINGS, s, sizeof s, &me));
    assert(!mp_object_valid(OBJECT_GAME_SETTINGS, s, sizeof s - 1, &host));
    s[SETTINGS_CLIENTS] = 10;
    assert(!mp_object_valid(OBJECT_GAME_SETTINGS, s, sizeof s, &host));
    s[SETTINGS_CLIENTS] = 0;
    memset(s, 'A', 16);
    assert(!mp_object_valid(OBJECT_GAME_SETTINGS, s, sizeof s, &host));

    /* The maps, split screen and what is no online map. */
    assert(rac4_mp_level(41, 1) == 41 && rac4_mp_level(54, 2) == 74);
    assert(!rac4_mp_level(43, 1) && !rac4_mp_level(41, 3) && !rac4_mp_map(MP_MAPS));
}

/* What a hostile server or player sends straight into the client. */
static void test_broken_frames(void) {
    struct console* c = &console[0];

    srand(9);

    for (int round = 0; round < 30000; round++) {
        console_init(c);
        c->client.stream = &server.links[15];
        c->client.phase = round % 5 ? MP_READY : (enum mp_phase)(round / 5 % 7);
        c->client.session = 1;
        c->client.entering = rand() & 1;

        for (int i = 0; i < 6; i++) {
            const size_t size = (size_t)rand() % 80;
            uint8_t* body = malloc(size + 1);

            for (size_t k = 0; k < size; k++) {
                body[k] = (uint8_t)(rand() & 3 ? rand() % 12 : rand());
            }

            if (c->client.stream) {
                on_frame(&c->client, rand() % 34, (openrac_net_reader){body, size});
            }

            mp_client_deliver(&c->client);
            assert(c->client.room.count <= MP_ROOM_MAX && c->client.game_count <= MP_GAMES);
            free(body);
        }

        mp_client_close(&c->client);
    }

    console_init(c);
    c->client.events.user = NULL;
}

static void test_play(void) {
    struct console *a = &console[0], *b = &console[1], *d = &console[2];
    struct mp_advert game = {.mode = MODE_DEATHMATCH, .level = 44, .players = 1, .capacity = 3,
                             .name = "Swamp night"};

    memset(&server, 0, sizeof server);
    console_init(a), console_init(b), console_init(d);
    d->client.events.user = NULL;
    assert(!mp_client_open(&a->client, "play.example:99999", "Al", 1));
    assert(mp_client_open(&a->client, "play.example:7200", "Al", 1));
    assert(mp_client_open(&b->client, "play.example:7200", "Bea", 1));
    run(2000);
    assert(a->ready == 1 && b->ready == 1 && a->client.account > 0);
    assert(a->client.pulse.running); /* before any load */
    assert(a->client.clock.known);
    assert(llabs(mp_client_time(&a->client) - (now_ms + 50000)) < LATENCY);

    /* A game nobody could list is not made. */
    game.level = 43;
    assert(!mp_client_create(&a->client, &game));
    game.level = 44;
    assert(mp_client_create(&a->client, &game));
    assert(!mp_client_create(&a->client, &game));
    run(500);
    assert(a->entered == 1 && mp_client_index(&a->client) == 0 && mp_client_host(&a->client) == 0);

    const int settings = mp_objects_create(&a->objects, OBJECT_GAME_SETTINGS);

    settings_fill(a->memory[settings], 1);
    player_make(a, 0);

    assert(mp_client_list(&b->client));
    run(500);
    assert(b->client.game_count == 1 && !strcmp(b->client.games[0].advert.name, "Swamp night"));
    assert(mp_client_join(&b->client, "ZZZZ"));
    run(500);
    assert(b->refused == ERROR_PARTY_NOT_FOUND + 1 && !b->client.room.in);
    assert(mp_client_join(&b->client, b->client.games[0].code));
    run(500);
    assert(b->entered == 1 && mp_client_index(&b->client) == 1 && a->client.room.count == 2);
    assert(mp_objects_create(&b->objects, OBJECT_GAME_SETTINGS) < 0); /* the host's alone */

    /* The newcomer has the host's objects once the host sends them all. */
    mp_objects_send_all(&a->objects, b->client.session);
    settings_fill(a->memory[settings], 2);
    player_make(b, 1);
    run(1000);
    assert(b->created == 2 && a->created == 1);
    assert(b->memory[row_of(b, OBJECT_GAME_SETTINGS, -1)][SETTINGS_PLAYERS] == 2);
    assert(a->memory[row_of(a, OBJECT_PLAYER_DATA, 1)][0x10] == 0x41);

    /* The match: 200 samples, a third lost by the server, and reliable shots that all arrive. */
    assert(!mp_client_started(&b->client, 1) && mp_client_started(&a->client, 1));
    const int before = a->messages;
    uint8_t body[64], fire[0x28] = {0};

    fire[2] = 1;

    for (int i = 1; i <= 200; i++) {
        const size_t n = pad_body(body, (unsigned)i, 0, body, 0);

        assert(mp_client_send(&b->client, 0, -1, CHANNEL_PLAYER_STATE_STREAM, body, n));

        if (i % 10 == 0) {
            assert(mp_client_send(&b->client, 0x40, 0, CHANNEL_WEAPON_FIRE, fire, sizeof fire));
        }

        run(64);
    }

    run(1000);
    assert(a->messages - before - a->moves == 20);
    assert(a->moves >= 120 && a->moves < 140 && a->last_move == 200);

    /* Samples that pile up in a load are not played back one by one. */
    const int moves = a->moves;

    for (int i = 201; i <= 280; i++) {
        /* The last 40 frames only wait for what is on its way. */
        if (i <= 240) {
            const size_t n = pad_body(body, (unsigned)i, 0, body, 0);

            mp_client_send(&b->client, 0, -1, CHANNEL_PLAYER_STATE_STREAM, body, n);
        }

        mp_client_pump(&b->client);
        s_run();
        mp_client_pump(&a->client);
        now_ms += 16;
    }

    run(1000);
    assert(a->moves - moves == 1 && a->last_move >= 239);

    /* A shot of somebody else's slot never reaches the game. */
    const unsigned dropped = a->client.dropped;

    fire[2] = 0;
    mp_client_send(&b->client, 0x40, 0, CHANNEL_WEAPON_FIRE, fire, sizeof fire);
    run(500);
    assert(a->client.dropped == dropped + 1);

    /* A load longer than the silence that ends a link: the worker keeps it, and the game reads on. */
    mp_client_loading(&a->client, 120);
    run_loading(30000);
    mp_client_loading(&a->client, 0);
    run(500);
    assert(a->client.phase == MP_READY && a->client.room.in && !a->closed);

    /* The guest's link breaks and the server is away for a while: its seat comes back. */
    const int32_t session = b->client.session;

    server.down = 1;
    b->client.stream->broken = 1;
    run(5000);
    assert(b->client.resume.until && !b->left);
    assert(!mp_client_send(&b->client, 0x40, 0, CHANNEL_WEAPON_FIRE, fire, sizeof fire));
    server.down = 0;
    run(5000);
    assert(server.resumes == 1 && !b->client.resume.until && b->client.session == session);
    assert(b->client.room.in && mp_client_index(&b->client) == 1 && !b->left);
    assert(!strcmp(expected, key));
    fire[2] = 1;
    const int again = a->messages;

    assert(mp_client_send(&b->client, 0x40, 0, CHANNEL_WEAPON_FIRE, fire, sizeof fire));
    run(500);
    assert(a->messages == again + 1);

    /* The host leaves: the guest has the room, its settings and nothing of the host's player. */
    assert(mp_client_leave(&a->client));
    run(1000);
    assert(b->host_now == 1 && b->departed == 1 && b->client.room.count == 1);
    assert(b->objects.row[row_of(b, OBJECT_GAME_SETTINGS, -1)].owner == 1);
    assert(row_of(b, OBJECT_PLAYER_DATA, 0) < 0);

    /* A third console joins the room its first host left, whose settings that host made. */
    console_init(d);
    settings_fill(b->memory[row_of(b, OBJECT_GAME_SETTINGS, -1)], 2);
    assert(mp_client_open(&d->client, "play.example:7200", "Dee", 1));
    run(2000);
    assert(mp_client_join(&d->client, "ABCD"));
    run(500);
    mp_objects_send_all(&b->objects, d->client.session);
    run(500);
    assert(d->entered == 1 && row_of(d, OBJECT_GAME_SETTINGS, 1) >= 0);

    /* The seat is never given back: after two minutes the room is over. */
    server.down = 1;
    b->client.stream->broken = 1;
    run(130000);
    assert(b->left == 1 && b->closed == -1 && !b->client.room.in);

    for (int i = 0; i < CONSOLES; i++) {
        mp_client_close(&console[i].client);
    }
}

int main(void) {
    test_checks();
    test_broken_frames();
    test_play();
    puts("rac4_mp: ok");
    return 0;
}
