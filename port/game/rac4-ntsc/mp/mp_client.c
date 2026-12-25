/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See mp_client.h. A frame that does not hold what its packet says changes nothing: a room's roster
 * is read whole into `pending` before the room takes it. */
#include "mp_client.h"

#include <stdlib.h>
#include <string.h>

#include "openrac/game_host.h"
#include "openrac/host_env.h"
#include "openrac/player_login.h"

typedef openrac_net_reader reader;

#define CONNECT_WAIT_MS 3000
#define LOGIN_GIVE_UP_MS 15000
/* The server hears from a client at least every KEEP_ALIVE_MS; it is lost after this silence, while
 * the game keeps reading. */
#define SERVER_SILENT_MS 20000
#define PUMP_GAP_MS 1000
#define LIST_MIN_MS 2000
/* A lost link's seat is held by the server for two minutes. */
#define RESUME_MS 120000
#define RESUME_RETRY_MS 2000
#define CLOCK_FIRST_MS 250

#define TELL(c, event, ...)                                                                        \
    do {                                                                                           \
        if ((c)->events.event) {                                                                   \
            (c)->events.event((c)->events.user, ##__VA_ARGS__);                                    \
        }                                                                                          \
    } while (0)

static void link_lost(struct mp_client* c);

/* ---- Writing ---- */

/* Begins a frame. A client whose server stopped reading ends here, not in a lost message. */
static int begin(struct mp_client* c, int packet, int opcode) {
    if (c->stream == NULL || c->out_len > MP_OUT_BYTES - MP_FRAME_SEND) {
        return 0;
    }

    c->frame = c->out_len;
    c->out_len += 4;
    openrac_net_put_u8(c->out, &c->out_len, packet);

    if (opcode >= 0) {
        openrac_net_put_u8(c->out, &c->out_len, opcode);
    }

    return 1;
}

static void put_u8(struct mp_client* c, int v) {
    openrac_net_put_u8(c->out, &c->out_len, v);
}

static void put_i32(struct mp_client* c, int32_t v) {
    openrac_net_put_i32(c->out, &c->out_len, v);
}

static void put_bytes(struct mp_client* c, const void* p, size_t n) {
    openrac_net_put_bytes(c->out, &c->out_len, p, n);
}

static void put_text(struct mp_client* c, const char* s) {
    openrac_net_put_text(c->out, &c->out_len, s);
}

static int end(struct mp_client* c) {
    openrac_net_put_length(c->out, c->frame, c->out_len);
    return 1;
}

static void flush(struct mp_client* c) {
    size_t sent = 0;

    while (c->stream && sent < c->out_len) {
        const int n =
            openrac_net_pulse_write(&c->pulse, c->stream, c->out + sent, c->out_len - sent);

        if (n == 0) {
            link_lost(c);
            return;
        }

        if (n < 0) {
            break;
        }

        sent += (size_t)n;
    }

    memmove(c->out, c->out + sent, c->out_len - sent);
    c->out_len -= sent;
}

/* ---- The link ---- */

static void queue_clear(struct mp_client* c) {
    while (c->first) {
        struct mp_queued* next = c->first->next;

        free(c->first);
        c->first = next;
    }

    c->last = NULL;
    c->queued = 0;
}

/* Closes the stream alone. The worker ends first. */
static void hang_up(struct mp_client* c) {
    openrac_net_pulse_stop(&c->pulse);

    if (c->stream) {
        openrac_transport_close(c->stream);
    }

    c->stream = NULL;
    c->phase = MP_CLOSED;
    c->in_len = c->out_len = 0;
    c->clock.probe = 0;
}

static void room_clear(struct mp_client* c) {
    memset(&c->room, 0, sizeof c->room);
    memset(&c->pending, 0, sizeof c->pending);
    memset(c->slot_client, 0xFF, sizeof c->slot_client);
    c->entering = 0;
    queue_clear(c);
}

/* Ends the link for good and says why. */
static void give_up(struct mp_client* c, int reason) {
    const int was_in = c->room.in;

    hang_up(c);
    memset(&c->resume, 0, sizeof c->resume);
    memset(&c->clock, 0, sizeof c->clock);
    room_clear(c);
    c->session = 0;

    if (was_in) {
        TELL(c, left, 0);
    }

    TELL(c, closed, reason);
}

/* A link that broke: a room's seat is asked back for a while, anything else is over. */
static void link_lost(struct mp_client* c) {
    if (!c->resume.until) {
        if (!c->resume.armed || c->phase != MP_READY || !c->room.in) {
            give_up(c, -1);
            return;
        }

        c->resume.until = openrac_net_ms() + RESUME_MS;
    }

    hang_up(c);
    c->resume.sent = 0;
    c->resume.retry = openrac_net_ms() + RESUME_RETRY_MS;
}

static int connect_now(struct mp_client* c) {
    c->stream = openrac_transport_connect(
        c->host,
        c->port,
        CONNECT_WAIT_MS,
        c->resume.until ? NULL : openrac_env_string("OPENRAC_PLAIN_SERVER"),
        &c->ticket
    );

    if (!c->stream) {
        return 0;
    }

    /* A replacement server never sees the token. */
    if (c->resume.until) {
        openrac_transport_expect_key(c->stream, c->resume.key);
    }

    c->in_len = c->out_len = 0;
    c->opened = c->heard = c->pumped = openrac_net_ms();
    c->alive = 0;
    c->phase = MP_GREETING;
    begin(c, PACKET_HELLO, -1);
    put_text(c, MP_VERSION);
    put_text(c, c->name);
    put_u8(
        c,
        CLIENT_RESUMES | CLIENT_SLOTS | CLIENT_KEEPS_ALIVE | CLIENT_KEYS | CLIENT_POLICY
            | CLIENT_CHAT | CLIENT_EXTENDED
    );
    put_u8(c, RELAY_PROTOCOL >> 8);
    put_u8(c, RELAY_PROTOCOL);
    put_text(c, openrac_build_commit());
    put_u8(c, 2); /* NTSC-U */
    put_u8(c, MP_ROOM_MAX);
    put_text(c, "none"); /* mp_client_open refused a game with mods */
    put_i32(c, EXT_FILTERS | EXT_ROOMS);
    end(c);

    return 1;
}

void mp_client_init(struct mp_client* c, const struct mp_events* events) {
    memset(c, 0, sizeof *c);
    c->pulse = (openrac_net_pulse)OPENRAC_NET_PULSE_INIT;
    c->events = *events;
    memset(c->slot_client, 0xFF, sizeof c->slot_client);
}

int mp_client_open(struct mp_client* c, const char* address, const char* name, int locals) {
    if (c->phase != MP_CLOSED || c->resume.until || locals < 1 || locals > MP_LOCAL_MAX
        || openrac_game_online_mod(0).id) {
        return 0;
    }

    memcpy(c->port, "7177", 5);

    if (!openrac_net_split_address(address, c->host, sizeof c->host, c->port, sizeof c->port)) {
        return 0;
    }

    size_t n = strlen(name);

    n = n < sizeof c->name ? n : sizeof c->name - 1;
    memcpy(c->name, name, n);
    c->name[n] = 0;
    c->locals = locals;

    return connect_now(c);
}

void mp_client_close(struct mp_client* c) {
    if (c->room.in && begin(c, PACKET_PARTY, PARTY_LEAVE)) {
        end(c);
    }

    /* A flush may lose the link, which would ask the seat back. */
    memset(&c->resume, 0, sizeof c->resume);
    room_clear(c);

    if (c->stream && c->out_len) {
        openrac_net_pulse_write(&c->pulse, c->stream, c->out, c->out_len);
    }

    hang_up(c);
    openrac_transport_forget(&c->ticket);
    memset(&c->clock, 0, sizeof c->clock);
    c->session = c->account = 0;
}

/* ---- The login ---- */

static void login_ready(struct mp_client* c, int32_t account) {
    c->account = account;
    c->phase = MP_READY;

    /* The client says it resumes, so 5 s of silence loses its seat: the worker runs from here on,
     * before any load. */
    openrac_net_pulse_start(&c->pulse, c->stream, c->out_len != 0);
    TELL(c, ready);
}

static int same_peer(const struct mp_client* c) {
    const char* key = openrac_transport_peer_key(c->stream);

    return key && openrac_transport_secure(c->stream) && !strcmp(key, c->resume.key);
}

/* PACKET_UDP: a token and a port this client has no use for, the features, then what was asked for:
 * the resume token, the digest of the server's rules, and the offer byte. */
static void on_offer(struct mp_client* c, reader r) {
    char policy[65] = "";
    int offer = 0;

    if (c->phase != MP_OFFER || r.n < 13) {
        give_up(c, ERROR_SESSION_INVALID);
        return;
    }

    r.p += 12;
    r.n -= 12;
    c->features = openrac_net_read_u8(&r);

    if (r.n == OFFER_RESUME_BYTES + 1 || r.n == OFFER_RESUME_BYTES + OFFER_POLICY_BYTES + 1) {
        offer = r.p[--r.n];
    }

    const uint8_t* token = r.n >= OFFER_RESUME_BYTES ? r.p : NULL;

    if (r.n > OFFER_RESUME_BYTES) {
        reader rest = {r.p + OFFER_RESUME_BYTES, r.n - OFFER_RESUME_BYTES};

        if (!openrac_net_read_field(&rest, policy, sizeof policy) || rest.n) {
            give_up(c, ERROR_SESSION_INVALID);
            return;
        }
    }

    const char* key = openrac_transport_peer_key(c->stream);
    const int secure = key && strlen(key) == 64 && openrac_transport_secure(c->stream);

    if (policy[0] && key && !(c->events.rules && c->events.rules(c->events.user, key, policy))) {
        give_up(c, ERROR_POLICY_CHANGED);
        return;
    }

    if (c->resume.until) {
        if (!token || !(offer & OFFER_RECONNECT) || !same_peer(c)) {
            give_up(c, ERROR_RESUME_REFUSED);
            return;
        }

        if (!c->resume.sent) {
            c->resume.sent = 1;
            c->phase = MP_RESUMING;
            begin(c, PACKET_PARTY, PARTY_RESUME);
            put_text(c, c->room.code);
            put_i32(c, c->resume.session);
            put_bytes(c, c->resume.token, sizeof c->resume.token);
            end(c);
            return;
        }

        /* The second offer is the held session's own, with its token. */
        if (c->session != c->resume.session || memcmp(token, c->resume.token, OFFER_RESUME_BYTES)) {
            give_up(c, ERROR_RESUME_REFUSED);
            return;
        }

        c->phase = MP_READY;
        openrac_net_pulse_start(&c->pulse, c->stream, c->out_len != 0);
        return;
    }

    if (token && secure && (offer & OFFER_RECONNECT)) {
        memcpy(c->resume.token, token, sizeof c->resume.token);
        memcpy(c->resume.key, key, sizeof c->resume.key);
        c->resume.session = c->session;
        c->resume.armed = 1;
    }

    if ((c->features & FEATURE_KEYS) && openrac_transport_secure(c->stream)) {
        c->phase = MP_CHALLENGE;
        begin(c, PACKET_ACCOUNT, ACCOUNT_BEGIN);
        end(c);
    } else if (openrac_env_string("OPENRAC_SIGNER")) {
        /* The launcher's proof never goes to a server that takes none. */
        give_up(c, ERROR_SESSION_INVALID);
    } else {
        login_ready(c, 0);
    }
}

/* One challenge, whole, goes to the launcher; its answer goes back on the same link. */
static int on_challenge(struct mp_client* c, reader r) {
    char answer[4096];
    const size_t size = (size_t)openrac_net_read_u16(&r);

    if (c->phase != MP_CHALLENGE || !size || size != r.n) {
        return 0;
    }

    const enum openrac_login_result result =
        openrac_player_answer(0, (const char*)r.p, size, answer, sizeof answer);

    if (result == OPENRAC_LOGIN_FAILED) {
        return 0;
    }

    c->phase = MP_PROOF;
    begin(c, PACKET_ACCOUNT, result == OPENRAC_LOGIN_GUEST ? ACCOUNT_GUEST : ACCOUNT_PROOF);

    if (result == OPENRAC_LOGIN_GUEST) {
        put_text(c, c->name);
    }

    put_text(c, answer);
    return end(c);
}

/* LOGGED_IN: a zero, the account (0 for a guest) and the name the server gives this player. */
static int on_logged_in(struct mp_client* c, reader r) {
    char name[sizeof c->name];

    if (c->phase != MP_PROOF || r.n < 14 || openrac_net_read_i32(&r) != 0) {
        return 0;
    }

    const int32_t account = openrac_net_read_i32(&r);

    if (account < 0 || !openrac_net_read_field(&r, name, sizeof name) || !name[0]) {
        return 0;
    }

    for (const char* p = name; *p; p++) {
        if (*p < 0x20 || *p > 0x7E) {
            return 0;
        }
    }

    memcpy(c->name, name, sizeof name);
    login_ready(c, account);

    return 1;
}

/* ---- The room ---- */

static struct mp_member* find(struct mp_room* room, int32_t session) {
    for (int i = 0; i < room->count; i++) {
        if (room->member[i].session == session) {
            return &room->member[i];
        }
    }

    return NULL;
}

const struct mp_member* mp_client_member(const struct mp_client* c, int32_t session) {
    return find((struct mp_room*)&c->room, session);
}

const struct mp_member* mp_client_member_at(const struct mp_client* c, int client) {
    for (int i = 0; client >= 0 && i < c->room.count; i++) {
        if (c->room.member[i].client == client) {
            return &c->room.member[i];
        }
    }

    return NULL;
}

int mp_client_index(const struct mp_client* c) {
    const struct mp_member* m = mp_client_member(c, c->session);

    return m ? m->client : -1;
}

int mp_client_host(const struct mp_client* c) {
    const struct mp_member* m = mp_client_member(c, c->room.host);

    return m ? m->client : -1;
}

struct mp_sender mp_client_sender(const struct mp_client* c, int32_t session) {
    const struct mp_member* m = mp_client_member(c, session);
    struct mp_sender from = {.client = m ? m->client : -1, .host = m && session == c->room.host};

    for (int i = 0; from.client >= 0 && i < MP_ROOM_MAX; i++) {
        from.slots |= (unsigned)(c->slot_client[i] == from.client) << i;
    }

    return from;
}

void mp_client_slots(struct mp_client* c, const uint8_t clients[MP_ROOM_MAX]) {
    memcpy(c->slot_client, clients, sizeof c->slot_client);
}

static int add_member(struct mp_room* room, int32_t session, const char* name, int client) {
    if (session <= 0 || !name[0] || room->count >= MP_ROOM_MAX || find(room, session)) {
        return 0;
    }

    struct mp_member* m = &room->member[room->count++];

    *m = (struct mp_member){.session = session, .client = client};
    memcpy(m->name, name, strlen(name) + 1);

    return 1;
}

static void announce_kinds(struct mp_client* c, int32_t session) {
    mp_client_relay(c, session, RELAY_KINDS, NULL, 0, NULL, 0);
}

/* PARTY_INFO: code, host, count, a session and name each, a description, then on servers that hold
 * seats the host's epoch and who is away. */
static void on_info(struct mp_client* c, reader r) {
    struct mp_room info = {.capacity = MP_ROOM_MAX};
    char name[MP_NAME], description[513];

    if (!openrac_net_read_field(&r, info.code, sizeof info.code) || !info.code[0] || r.n < 5) {
        return;
    }

    info.host = openrac_net_read_i32(&r);
    const int count = openrac_net_read_u8(&r);

    if (c->room.in ? strcmp(info.code, c->room.code) != 0 : !c->entering) {
        return;
    }

    for (int i = 0; i < count; i++) {
        const int32_t session = openrac_net_read_i32(&r);

        if (!openrac_net_read_field(&r, name, sizeof name) || !add_member(&info, session, name, -1)) {
            return;
        }
    }

    if (!openrac_net_read_field(&r, description, sizeof description)) {
        return;
    }

    if (r.n) {
        if (r.n < 5) {
            return;
        }

        info.epoch = openrac_net_read_i32(&r);
        const int away = openrac_net_read_u8(&r);

        if (r.n != (size_t)away * 4) {
            return;
        }

        for (int i = 0; i < away; i++) {
            struct mp_member* m = find(&info, openrac_net_read_i32(&r));

            if (m) {
                m->away = 1;
            }
        }
    }

    if (find(&info, info.host) && find(&info, c->session)) {
        c->pending = info;
    }
}

/* PARTY_SLOTS: the seat of every member, which is its DME client on every console. It makes an INFO
 * whole, or gives a newcomer its seat. */
static void on_slots(struct mp_client* c, reader r) {
    struct mp_room next = c->pending.count ? c->pending : c->room;
    const int count = openrac_net_read_u8(&r);
    unsigned taken = 0;

    if (!next.count || count != next.count || r.n < (size_t)count * 5
        || r.n > (size_t)count * 5 + 1) {
        return;
    }

    for (int i = 0; i < next.count; i++) {
        next.member[i].client = -1;
    }

    for (int i = 0; i < count; i++) {
        struct mp_member* m = find(&next, openrac_net_read_i32(&r));
        const int seat = openrac_net_read_u8(&r);

        if (!m || seat >= MP_ROOM_MAX || (taken >> seat & 1) || m->client >= 0) {
            return;
        }

        /* A live member keeps its seat: the game's heroes hang on it. */
        const struct mp_member* before = c->room.in ? find(&c->room, m->session) : NULL;

        if (before && before->client >= 0 && before->client != seat) {
            return;
        }

        taken |= 1u << seat;
        m->client = seat;
        m->typed = before ? before->typed : 0;
    }

    if (r.n) {
        const int capacity = openrac_net_read_u8(&r);

        if (capacity < count || capacity > MP_ROOM_MAX) {
            return;
        }

        next.capacity = capacity;
    }

    const int entered = !c->room.in;
    const int before = mp_client_host(c);

    next.in = 1;
    next.started = c->room.started;
    c->room = next;
    memset(&c->pending, 0, sizeof c->pending);
    c->entering = 0;

    /* The room is the answer a resumed link waited for. */
    if (c->resume.until) {
        c->resume.until = 0;
        c->resume.sent = 0;
    }

    announce_kinds(c, 0);

    if (entered) {
        TELL(c, entered);
    } else {
        if (before != mp_client_host(c)) {
            TELL(c, host, before, mp_client_host(c));
        }

        TELL(c, changed);
    }
}

static void on_joined(struct mp_client* c, reader r) {
    char name[MP_NAME];
    const int32_t session = openrac_net_read_i32(&r);

    if (!c->room.in || !openrac_net_read_field(&r, name, sizeof name) || r.n > 1) {
        return;
    }

    if (r.n) {
        const int seat = openrac_net_read_u8(&r);

        if (seat >= c->room.capacity || mp_client_member_at(c, seat)
            || !add_member(&c->room, session, name, seat)) {
            return;
        }

        announce_kinds(c, session);
        TELL(c, changed);
    } else {
        /* The seat follows in PARTY_SLOTS. */
        struct mp_room next = c->room;

        if (add_member(&next, session, name, -1)) {
            c->pending = next;
        }
    }
}

static void remove_member(struct mp_room* room, int32_t session) {
    struct mp_member* m = find(room, session);

    if (m) {
        const int i = (int)(m - room->member);

        room->count--;
        memmove(m, m + 1, (size_t)(room->count - i) * sizeof *m);
    }
}

static void on_left(struct mp_client* c, int32_t session) {
    const struct mp_member* m = mp_client_member(c, session);

    remove_member(&c->pending, session);

    if (!m || session == c->session) {
        return;
    }

    const int client = m->client;

    remove_member(&c->room, session);
    TELL(c, departed, session, client);
    TELL(c, changed);
}

static void on_host(struct mp_client* c, reader r) {
    const int32_t session = openrac_net_read_i32(&r);
    const int32_t epoch = r.n >= 4 ? openrac_net_read_i32(&r) : c->room.epoch + 1;
    const struct mp_member* m = mp_client_member(c, session);

    /* A late election never undoes a newer one. */
    if (!m || m->away || epoch <= c->room.epoch || session == c->room.host) {
        return;
    }

    const int before = mp_client_host(c);

    c->room.host = session;
    c->room.epoch = epoch;
    TELL(c, host, before, m->client);
}

static void room_over(struct mp_client* c, int kicked) {
    if (!c->room.in && !c->entering) {
        return;
    }

    room_clear(c);
    TELL(c, left, kicked);
}

static void on_list(struct mp_client* c, reader r) {
    const int count = openrac_net_read_u8(&r);
    int found = 0;

    c->game_count = 0;

    for (int i = 0; i < count && found < MP_GAMES; i++) {
        struct mp_game* g = &c->games[found];
        char description[64];

        if (!openrac_net_read_field(&r, g->code, sizeof g->code)
            || !openrac_net_read_field(&r, g->host, sizeof g->host) || r.n < 2) {
            break;
        }

        g->players = openrac_net_read_u8(&r);
        g->capacity = openrac_net_read_u8(&r);
        openrac_net_read_text(&r, description, sizeof description);
        const size_t size = (size_t)openrac_net_read_u16(&r);

        if (size > r.n) {
            break;
        }

        /* A room whose host has not described its game yet is not shown. */
        found += mp_advert_read(&g->advert, r.p, size) && g->code[0] && g->players >= 1
                 && g->capacity <= MP_ROOM_MAX && g->players <= g->capacity;
        r.p += size;
        r.n -= size;
    }

    c->game_count = found;
    TELL(c, listed);
}

static void on_party(struct mp_client* c, reader r) {
    switch (openrac_net_read_u8(&r)) {
        case PARTY_INFO:
            on_info(c, r);
            break;
        case PARTY_SLOTS:
            on_slots(c, r);
            break;
        case PARTY_JOINED:
            on_joined(c, r);
            break;
        case PARTY_LEFT:
            on_left(c, openrac_net_read_i32(&r));
            break;
        case PARTY_HOST_CHANGED:
            on_host(c, r);
            break;
        case PARTY_END:
            room_over(c, 0);
            break;
        case PARTY_KICKED:
            room_over(c, 1);
            break;
        case PARTY_RESUME: {
            struct mp_member* m = find(&c->room, openrac_net_read_i32(&r));

            if (m && m->session != c->session && r.n == 1) {
                m->away = !openrac_net_read_u8(&r);
                m->typed = 0;

                if (!m->away) {
                    announce_kinds(c, m->session);
                }

                TELL(c, changed);
            }

            break;
        }
        case PARTY_LIST:
            on_list(c, r);
            break;
        default:
            break;
    }
}

/* ---- The room's messages ---- */

/* The movement of a newer sample replaces the waiting one of the same player, never past a reliable
 * message of that sender. */
static void drop_older(struct mp_client* c, int32_t from, int stream) {
    struct mp_queued *before = NULL, *match = NULL, *match_before = NULL;

    for (struct mp_queued* q = c->first; q; before = q, q = q->next) {
        if (q->packet == PACKET_PARTY || (q->from == from && q->stream != stream && !q->stream)) {
            match = NULL;
        } else if (q->from == from && q->stream == stream) {
            match = q;
            match_before = before;
        }
    }

    if (match) {
        *(match_before ? &match_before->next : &c->first) = match->next;

        if (c->last == match) {
            c->last = match_before;
        }

        c->queued -= match->size;
        free(match);
    }
}

/* Keeps a frame for mp_client_deliver. A full queue ends the link: a reliable message is never lost
 * without a word. */
static void enqueue(struct mp_client* c, int packet, reader r) {
    int32_t from = 0;
    int stream = 0;

    if (packet == PACKET_RELAY) {
        from = openrac_net_read_i32(&r);

        /* kind, flags, class, channel, then the pad's word 0x14 with its player in bit 25 */
        if (r.n >= 4 + PLAYER_STREAM_HEAD && r.p[0] == RELAY_TYPED && !(r.p[1] & MP_RELIABLE)
            && r.p[2] == MP_CLASS_GAME && r.p[3] == CHANNEL_PLAYER_STATE_STREAM) {
            stream = 1 + (r.p[4 + 0x17] >> 1 & 1);
            drop_older(c, from, stream);
        }
    }

    if (c->queued + r.n > MP_QUEUE_BYTES) {
        link_lost(c);
        return;
    }

    struct mp_queued* q = malloc(sizeof *q + r.n);

    if (!q) {
        link_lost(c);
        return;
    }

    *q = (struct mp_queued){.packet = packet, .from = from, .stream = stream, .size = r.n};
    memcpy(q->bytes, r.p, r.n);
    *(c->last ? &c->last->next : &c->first) = q;
    c->last = q;
    c->queued += r.n;
}

static void on_relay(struct mp_client* c, int32_t session, reader r) {
    struct mp_member* m = find(&c->room, session);

    if (!m || m->client < 0 || session == c->session || r.n < 1) {
        c->dropped++;
        return;
    }

    const int kind = openrac_net_read_u8(&r);

    switch (kind) {
        case RELAY_KINDS:
            m->typed = 1;
            return;
        case RELAY_TYPED:
            openrac_net_read_u8(&r);
            break;
        case RELAY_ROOM_PACKET:
            break;
        case RELAY_OBJECT:
        case RELAY_OBJECT_RELEASE:
        case RELAY_REPLAY:
            TELL(c, object, session, kind, r);
            return;
        default:
            c->dropped++;
            return;
    }

    const int class = r.n >= 3 ? openrac_net_read_u8(&r) : -1;
    const int channel = openrac_net_read_u8(&r);
    const struct mp_sender from = mp_client_sender(c, session);

    /* DME's own messages are the transport's business, never a player's. */
    if (class != MP_CLASS_GAME || !mp_message_valid(channel, r.p, r.n, &from)) {
        c->dropped++;
        return;
    }

    TELL(c, message, m->client, channel, r.p, r.n);
}

void mp_client_deliver(struct mp_client* c) {
    /* What a callback makes arrive waits for the next call. */
    struct mp_queued* stop = c->last;

    while (c->first) {
        struct mp_queued* q = c->first;
        const int done = q == stop;

        c->first = q->next;
        c->last = c->first ? c->last : NULL;
        c->queued -= q->size;

        if (q->packet == PACKET_PARTY) {
            on_party(c, (reader){q->bytes, q->size});
        } else {
            on_relay(c, q->from, (reader){q->bytes, q->size});
        }

        free(q);

        if (done) {
            break;
        }
    }
}

int mp_client_relay(
    struct mp_client* c,
    int32_t session,
    int kind,
    const int32_t* head,
    int words,
    const void* data,
    size_t size
) {
    /* Nothing of a room is sent while its seat is asked back. */
    if (c->phase != MP_READY || !c->room.in || c->resume.until || size > MP_PACKET_MAX
        || !begin(c, PACKET_RELAY, -1)) {
        return 0;
    }

    put_i32(c, session);
    put_u8(c, kind);

    for (int i = 0; i < words; i++) {
        put_i32(c, head[i]);
    }

    if (size) {
        put_bytes(c, data, size);
    }

    return end(c);
}

int mp_client_send(
    struct mp_client* c, int flags, int to, int channel, const uint8_t* body, size_t size
) {
    const struct mp_member* m = NULL;
    int typed = 1, others = 0;

    if (channel < 0 || channel >= MP_CHANNELS || size < 1 || size > MP_PACKET_MAX - 3) {
        return 0;
    }

    /* DME calls everybody else -1 or 0xFFFE. */
    if (to != -1 && to != 0xFFFE) {
        m = mp_client_member_at(c, to);

        if (!m) {
            return 0;
        }
    }

    for (int i = 0; i < c->room.count; i++) {
        const struct mp_member* other = &c->room.member[i];

        if (other->session != c->session && (!m || other == m)) {
            typed &= other->typed;
            others++;
        }
    }

    /* An empty room takes the message as sent, as the game's own library does. */
    if (!others) {
        return c->room.in;
    }

    uint8_t packet[MP_PACKET_MAX];
    size_t n = 0;

    if (typed) {
        packet[n++] = (uint8_t)flags;
    }

    packet[n++] = MP_CLASS_GAME;
    packet[n++] = (uint8_t)channel;
    memcpy(packet + n, body, size);

    return mp_client_relay(
        c, m ? m->session : 0, typed ? RELAY_TYPED : RELAY_ROOM_PACKET, NULL, 0, packet, n + size
    );
}

/* ---- The server's packets ---- */

static void on_frame(struct mp_client* c, int packet, reader r) {
    switch (packet) {
        case PACKET_HELLO: {
            const int32_t session = openrac_net_read_i32(&r);

            /* A resumed link is greeted twice: for itself, then for the held session. */
            if (session <= 0 || (c->phase != MP_GREETING && c->phase != MP_RESUMING)) {
                give_up(c, ERROR_SESSION_INVALID);
                break;
            }

            c->session = session;
            c->phase = MP_OFFER;
            break;
        }
        case PACKET_UDP:
            /* A later offer of a ready link only renews what is known. */
            if (c->phase != MP_READY) {
                on_offer(c, r);
            }

            break;
        case PACKET_ACCOUNT: {
            const int op = openrac_net_read_u8(&r);

            if (!(op == ACCOUNT_CHALLENGE     ? on_challenge(c, r)
                  : op == ACCOUNT_LOGGED_IN ? on_logged_in(c, r)
                                              : 0)) {
                give_up(c, ERROR_SESSION_INVALID);
            }

            break;
        }
        case PACKET_ERROR: {
            const int reason = openrac_net_read_u8(&r);

            if (c->phase != MP_READY) {
                give_up(c, reason);
            } else {
                c->entering = 0;
                TELL(c, refused, reason);
            }

            break;
        }
        case PACKET_TIME:
            openrac_net_clock_reply(&c->clock, r, openrac_net_ms());
            break;
        case PACKET_PARTY:
            if (c->phase != MP_READY) {
                break;
            }

            /* The roster changes in order with the messages around it. */
            if (c->first) {
                enqueue(c, packet, r);
            } else {
                on_party(c, r);
            }

            break;
        case PACKET_RELAY:
            if (c->phase == MP_READY && c->room.in && r.n > 4) {
                enqueue(c, packet, r);
            }

            break;
        default:
            break;
    }
}

static void read_link(struct mp_client* c) {
    while (c->stream) {
        const int n = openrac_net_pulse_read(
            &c->pulse, c->stream, c->in + c->in_len, sizeof c->in - c->in_len
        );

        if (n == 0) {
            link_lost(c);
            return;
        }

        if (n < 0) {
            return;
        }

        c->heard = openrac_net_ms();
        c->in_len += (size_t)n;
        size_t at = 0;

        while (c->stream && c->in_len - at >= 4) {
            reader r = {c->in + at, 4};
            const uint32_t size = (uint32_t)openrac_net_read_i32(&r);

            if (size < 1 || size > MP_FRAME_MAX) {
                give_up(c, ERROR_SESSION_INVALID);
                return;
            }

            if (c->in_len - at - 4 < size) {
                break;
            }

            on_frame(c, c->in[at + 4], (reader){c->in + at + 5, size - 1});
            at += 4 + size;
        }

        /* A frame's handler may have closed the link, and the buffer with it. */
        if (!c->stream) {
            return;
        }

        memmove(c->in, c->in + at, c->in_len - at);
        c->in_len -= at;
    }
}

/* TIME keeps the seat and measures the server's clock: two probes at once after a login, then one
 * with every keep-alive. */
static void keep_alive(struct mp_client* c, int64_t now) {
    const int64_t wait = c->phase == MP_READY && !c->clock.known ? CLOCK_FIRST_MS : KEEP_ALIVE_MS;

    if (c->phase < MP_OFFER || now - c->alive < wait || !begin(c, PACKET_TIME, -1)) {
        return;
    }

    c->alive = now;
    c->clock.probe = now;
    put_i32(c, (int32_t)(now >> 32));
    put_i32(c, (int32_t)now);
    end(c);
}

void mp_client_pump(struct mp_client* c) {
    const int64_t now = openrac_net_ms();

    if (c->resume.until && !c->stream) {
        if (now >= c->resume.until) {
            give_up(c, -1);
        } else if (now >= c->resume.retry) {
            c->resume.retry = now + RESUME_RETRY_MS;

            /* The held session answers after this connection's own greeting. */
            if (connect_now(c)) {
                flush(c);
            }
        }

        return;
    }

    if (!c->stream) {
        return;
    }

    /* Silence counts only while the game reads: a load is not the server's. */
    if (now - c->pumped > PUMP_GAP_MS) {
        c->heard = now;
    }

    c->pumped = now;
    read_link(c);

    if (c->stream
        && (now - c->heard > SERVER_SILENT_MS
            || (c->phase != MP_READY && now - c->opened > LOGIN_GIVE_UP_MS))) {
        link_lost(c);
    }

    if (c->stream) {
        keep_alive(c, now);
        flush(c);
    }
}

int64_t mp_client_time(const struct mp_client* c) {
    return openrac_net_ms() + (c->clock.known ? c->clock.offset : 0);
}

/* ---- Requests ---- */

static int request(struct mp_client* c, int in_room, int opcode) {
    return c->phase == MP_READY && !c->resume.until && c->room.in == in_room
           && begin(c, PACKET_PARTY, opcode);
}

int mp_client_list(struct mp_client* c) {
    const int64_t now = openrac_net_ms();

    if ((c->listed && now - c->listed < LIST_MIN_MS) || !request(c, 0, PARTY_LIST)) {
        return 0;
    }

    c->listed = now;
    put_text(c, MP_FAMILY);
    put_u8(c, LIST_ADVERTS);
    return end(c);
}

static void send_advert(struct mp_client* c) {
    uint8_t bytes[MP_ADVERT_BYTES];

    mp_advert_write(&c->advert, bytes);

    if (begin(c, PACKET_PARTY, PARTY_ADVERT)) {
        put_bytes(c, bytes, sizeof bytes);
        end(c);
    }
}

int mp_client_create(struct mp_client* c, const struct mp_advert* advert) {
    uint8_t bytes[MP_ADVERT_BYTES];
    struct mp_advert checked;

    /* What the list would refuse is no game to host. */
    mp_advert_write(advert, bytes);

    if (!mp_advert_read(&checked, bytes, sizeof bytes) || c->entering
        || !request(c, 0, PARTY_CREATE)) {
        return 0;
    }

    c->advert = checked;
    c->entering = 1;
    put_text(c, checked.name);
    put_text(c, MP_FAMILY);
    put_u8(c, c->locals);
    put_u8(c, checked.capacity);
    end(c);
    /* The server takes it after the create it made room for. */
    send_advert(c);

    return 1;
}

int mp_client_join(struct mp_client* c, const char* code) {
    if (!code[0] || strlen(code) >= MP_CODE || c->entering || !request(c, 0, PARTY_JOIN)) {
        return 0;
    }

    c->entering = 1;
    put_text(c, code);
    put_text(c, MP_FAMILY);
    put_u8(c, c->locals);
    return end(c);
}

int mp_client_leave(struct mp_client* c) {
    if (!c->room.in) {
        return 0;
    }

    if (request(c, 1, PARTY_LEAVE)) {
        end(c);
        room_clear(c);
    } else {
        /* A seat being asked back is given up with its link. */
        room_clear(c);
        give_up(c, -1);
    }

    return 1;
}

int mp_client_kick(struct mp_client* c, int client) {
    const struct mp_member* m = mp_client_member_at(c, client);

    if (!m || m->session == c->session || c->room.host != c->session
        || !(c->features & FEATURE_KICK) || !request(c, 1, PARTY_KICK)) {
        return 0;
    }

    put_i32(c, m->session);
    return end(c);
}

int mp_client_started(struct mp_client* c, int started) {
    if (c->room.host != c->session || !request(c, 1, PARTY_STATE)) {
        return 0;
    }

    put_u8(c, started != 0);
    put_u8(c, 0);
    end(c);
    c->room.started = started != 0;
    c->advert.started = c->room.started;
    send_advert(c);

    return 1;
}

void mp_client_loading(struct mp_client* c, int seconds) {
    if (request(c, 1, PARTY_LOADING)) {
        put_u8(c, seconds >> 8);
        put_u8(c, seconds);
        end(c);
        flush(c);
    }
}

/* ---- The advert: version, mode, level, players, capacity, started, name[32], the game's rules ---- */

void mp_advert_write(const struct mp_advert* a, uint8_t bytes[MP_ADVERT_BYTES]) {
    bytes[0] = MP_ADVERT_VERSION;
    bytes[1] = (uint8_t)a->mode;
    bytes[2] = (uint8_t)a->level;
    bytes[3] = (uint8_t)a->players;
    bytes[4] = (uint8_t)a->capacity;
    bytes[5] = (uint8_t)a->started;
    memcpy(bytes + 6, a->name, sizeof a->name);
    memcpy(bytes + 6 + sizeof a->name, a->rules, sizeof a->rules);
}

int mp_advert_read(struct mp_advert* a, const uint8_t* bytes, size_t size) {
    if (size != MP_ADVERT_BYTES || bytes[0] != MP_ADVERT_VERSION || bytes[1] >= MP_MODES
        || !rac4_mp_level(bytes[2], 1) || bytes[4] < 2 || bytes[4] > MP_ROOM_MAX
        || bytes[3] > bytes[4] || bytes[5] > 1 || !bytes[6]
        || !memchr(bytes + 6, 0, sizeof a->name)) {
        return 0;
    }

    a->mode = bytes[1];
    a->level = bytes[2];
    a->players = bytes[3];
    a->capacity = bytes[4];
    a->started = bytes[5];
    memcpy(a->name, bytes + 6, sizeof a->name);
    memcpy(a->rules, bytes + 6 + sizeof a->name, sizeof a->rules);

    /* The name is drawn: what is no plain character is no name. */
    for (const char* p = a->name; *p; p++) {
        if (*p < 0x20 || *p > 0x7E) {
            return 0;
        }
    }

    return 1;
}
