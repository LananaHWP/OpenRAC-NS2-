/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See coop_link_code.h. What goes in a direct message (openrac_p2p_send):
 *
 *   'I' u8 from, u8 seats, the pads: input. `seats` 0 is for the one it reaches; the host passes one
 *       with seats on to each of them.
 *   'S' u8 epoch, u32 number, u8 last, bytes: a piece of the hop's stream, in order by number. A record
 *       is the pieces up to one marked last: u8 from, u8 to (0xFF everyone), u8 channel, the message.
 *   'A' u8 epoch, u32 the next number wanted, u32 a bit for each of the 32 after it that came.
 *
 * Records of channel 0 are the link's own: MEMBERS (the host's: who is here, each one's session, name and
 * offer for the direct ways), OFFER (a joiner's, again whenever it changes), NAME, LOADS and BYE.
 *
 * The host is the hub: every stream goes through him. When he leaves or is not heard for long, the
 * lowest seat still seated takes his place (a handover): the others know its way
 * already, for their pads went to it directly. Each handover counts the epoch up, and the streams
 * start again from nothing, so a piece of the old ones is never taken for a new one. */
#include "coop_link_code.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "coop_step.h"
#include "openrac/movie_hook.h"
#include "openrac/game_host.h"
#include "openrac/host_env.h"
#include "openrac/net_frame.h"
#include "openrac/net_p2p.h"
#include "openrac/net_upnp.h"

#ifdef _WIN32
#include <winsock2.h>
#else
#include <arpa/inet.h>
#endif

#define CODE_PORT OPENRAC_CODE_PORT
#define PIECE_MOST 1000u
#define WINDOW 256u
#define HERE_MS 10000
#define LOADING_MS 120000
#define KEEP_SEAT_MS 20000 /* a player not heard so long has left (a console closed from its menu says nothing) */
#define KNOCK_MS 90000 /* a host who gave no seat so long does not answer (a reply code takes a while) */
#define HANDOVER_MS 20000 /* a host not heard so long, while he does not load, has left */
#define STALL_MS 1000 /* this program stood still so long (a load of its own): it heard nothing then */
#define CODE_MS 5000 /* the router and the STUN servers have so long to answer before the code is made */
#define RESENDS_A_PUMP 96
#define EVERYONE 0xFFu
#define NOBODY 0xFFu

static int64_t now_ms(void);
static void pump_in_movie(void);

/* A line of the log, with the time (the console's log has none of its own). */
static void say(const char* format, ...) {
    va_list args;

    fprintf(stderr, "[info] rac4: co-op code: %lld ms: ", (long long)now_ms());
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);
}

#define SAY(...) say(__VA_ARGS__)

enum inner {
    MEMBERS = 1, /* u8 here, u8 seated, u8 loading, u8 most, u8 hub, u8 epoch, then of each seat: u8
                  * seat, u32 session, u8 size and the name, u8 size and the offer */
    OFFER,       /* the offer */
    LOADS,       /* u8 on */
    BYE,
    NAME,   /* the name */
    MOVIE,  /* a joiner to the host: u8 1 he reached the level's movie, 0 a new level begins */
    MOVIES  /* the host to the joiners: u8 the seats that reached it */
};

#define NAME_MOST 32

struct record {
    struct record* next;
    int from, channel;
    size_t size;
    uint8_t bytes[];
};

struct piece {
    uint8_t has, acked, last;
    uint16_t size;
    uint32_t number;
    int64_t sent;
    uint8_t bytes[PIECE_MOST];
};

/* The stream to and from one other player: the host has one for each joiner, a joiner the host's. */
struct hop {
    int on;
    uint8_t epoch; /* the handovers this stream knew of when it began; a newcomer's begin at 0 */
    uint32_t next, acked; /* the number of the next piece, and all below `acked` were answered */
    struct piece* out;
    uint8_t* waiting; /* records not cut into pieces yet, one after another */
    size_t waiting_size, waiting_room, waiting_cut;
    size_t record_left; /* of the record being cut */
    uint32_t want; /* the next number to come */
    struct piece* in;
    uint8_t* whole;
    size_t whole_size, whole_room;
    int answer;
    int loading;
    int64_t gone;     /* since when he was not heard, 0 while he is */
    int64_t admitted; /* when the host gave him the seat */
};

/* What everybody knows of a seat. */
struct member {
    int32_t session; /* 0: nobody */
    char name[NAME_MOST + 1];
    uint8_t offer[OPENRAC_P2P_OFFER_MOST]; /* his direct ways, for whoever leads after the host */
    size_t offer_size;
};

static struct {
    int phase;
    int most;
    openrac_p2p* p2p;
    openrac_upnp* upnp;
    uint8_t secret[OPENRAC_CODE_SECRET];
    char code[OPENRAC_CODE_TEXT], reply[OPENRAC_CODE_TEXT];
    int outside;
    int64_t opened;
    int own; /* -1 while a joiner has no seat */
    int hub; /* the host's seat: 0 until a handover */
    uint8_t epoch; /* the handovers so far */
    unsigned here, seated, loading;
    unsigned movied; /* the seats that reached the movie of the level they go to */
    /* When this player last could listen: his seat came, or his own load ended. The others are
     * judged from then at the earliest, for nothing was read while he could not. */
    int64_t woke;
    int busy; /* this player loads: the others are given a load's time too */
    int64_t pumped; /* the last turn of the net */
    int members_due;
    uint32_t revision;
    int32_t sessions; /* the host's count */
    char name[NAME_MOST + 1];
    int named; /* the host has this joiner's name */
    struct member members[COOP_SEATS];
    struct hop hops[COOP_SEATS];
    struct record *first, *last;
} c = {.own = -1};

/* This player's name, kept past a close. */
static char s_name[NAME_MOST + 1];

static int64_t now_ms(void) {
    return openrac_net_ms();
}

/* ---- Hops ---- */

static void hop_reset(struct hop* h) {
    free(h->out);
    free(h->in);
    free(h->waiting);
    free(h->whole);
    memset(h, 0, sizeof *h);
}

static int hop_open(struct hop* h) {
    hop_reset(h);
    h->out = calloc(WINDOW, sizeof *h->out);
    h->in = calloc(WINDOW, sizeof *h->in);

    if (h->out == NULL || h->in == NULL) {
        hop_reset(h);
        return 0;
    }

    h->on = 1;
    return 1;
}

static int grow(uint8_t** bytes, size_t* room, size_t need) {
    if (need <= *room) {
        return 1;
    }

    size_t more = *room < 4096 ? 4096 : *room;

    while (more < need) {
        more *= 2;
    }

    uint8_t* const grown = realloc(*bytes, more);

    if (grown == NULL) {
        return 0;
    }

    *bytes = grown;
    *room = more;
    return 1;
}

/* A record onto the hop's stream. */
static int hop_put(struct hop* h, int from, int to, int channel, const uint8_t* bytes, size_t size) {
    if (!h->on || !grow(&h->waiting, &h->waiting_room, h->waiting_size + 7 + size)) {
        return 0;
    }

    uint8_t* const at = h->waiting + h->waiting_size;
    const uint32_t whole = (uint32_t)(3 + size);

    /* Each record waits with its size before it, so the cutting knows where it ends. */
    memcpy(at, &whole, 4);
    at[4] = (uint8_t)from;
    at[5] = (uint8_t)to;
    at[6] = (uint8_t)channel;
    memcpy(at + 7, bytes, size);
    h->waiting_size += 7 + size;
    return 1;
}

static void send_piece(int seat, struct piece* piece, int64_t now) {
    uint8_t body[7 + PIECE_MOST];

    body[0] = 'S';
    body[1] = c.hops[seat].epoch;
    memcpy(body + 2, &piece->number, 4);
    body[6] = piece->last;
    memcpy(body + 7, piece->bytes, piece->size);
    openrac_p2p_send(c.p2p, seat, body, 7 + piece->size, now);
    piece->sent = now;
}

static int resend_ms(int seat) {
    const int rtt = openrac_p2p_rtt(c.p2p, seat);
    const int ms = rtt < 0 ? 200 : rtt * 2 + 50;

    return ms < 100 ? 100 : ms > 1500 ? 1500 : ms;
}

/* Cuts what waits into pieces while the window has room, and sends what is due. */
static void hop_send(int seat, struct hop* h, int64_t now, int* resends) {
    while (h->waiting_cut < h->waiting_size && h->next - h->acked < WINDOW) {
        if (h->record_left == 0) {
            uint32_t whole;

            memcpy(&whole, h->waiting + h->waiting_cut, 4);
            h->waiting_cut += 4;
            h->record_left = whole;
        }

        struct piece* const piece = &h->out[h->next % WINDOW];
        const size_t size = h->record_left < PIECE_MOST ? h->record_left : PIECE_MOST;

        piece->has = 1;
        piece->acked = 0;
        piece->number = h->next++;
        piece->size = (uint16_t)size;
        piece->last = size == h->record_left;
        memcpy(piece->bytes, h->waiting + h->waiting_cut, size);
        h->waiting_cut += size;
        h->record_left -= size;
        send_piece(seat, piece, now);
    }

    /* All was cut: the room is used again. */
    if (h->waiting_cut == h->waiting_size) {
        h->waiting_cut = h->waiting_size = 0;
    }

    const int wait = resend_ms(seat);

    for (uint32_t n = h->acked; n != h->next && *resends > 0; n++) {
        struct piece* const piece = &h->out[n % WINDOW];

        if (piece->has && !piece->acked && now - piece->sent >= wait) {
            send_piece(seat, piece, now);
            (*resends)--;
        }
    }
}

static void take_answer(struct hop* h, const uint8_t* body, size_t size) {
    uint32_t want, bits;

    if (size != 10 || body[1] != h->epoch) {
        return;
    }

    memcpy(&want, body + 2, 4);
    memcpy(&bits, body + 6, 4);

    /* Only numbers that were sent count. */
    if (want - h->acked > h->next - h->acked) {
        return;
    }

    while (h->acked != want) {
        h->out[h->acked % WINDOW].has = 0;
        h->acked++;
    }

    for (uint32_t i = 0; i < 32; i++) {
        const uint32_t n = want + 1 + i;

        if ((bits >> i & 1u) && n - h->acked < h->next - h->acked) {
            h->out[n % WINDOW].acked = 1;
        }
    }
}

static void answer(int seat, struct hop* h, int64_t now) {
    uint8_t body[10] = {'A', h->epoch};
    uint32_t bits = 0;

    for (uint32_t i = 0; i < 32; i++) {
        const struct piece* const piece = &h->in[(h->want + 1 + i) % WINDOW];

        if (piece->has && piece->number == h->want + 1 + i) {
            bits |= 1u << i;
        }
    }

    memcpy(body + 2, &h->want, 4);
    memcpy(body + 6, &bits, 4);
    openrac_p2p_send(c.p2p, seat, body, sizeof body, now);
    h->answer = 0;
}

/* ---- What came ---- */

static void deliver(int from, int channel, const uint8_t* bytes, size_t size) {
    struct record* const r = malloc(sizeof *r + size);

    if (r == NULL) {
        return;
    }

    r->next = NULL;
    r->from = from;
    r->channel = channel;
    r->size = size;
    memcpy(r->bytes, bytes, size);

    if (c.last != NULL) {
        c.last->next = r;
    } else {
        c.first = r;
    }

    c.last = r;
}

static void free_seat(int seat, const char* why);
static void handover(int64_t now, const char* why);

/* The host tells the joiners who reached a movie since his last load began. */
static void send_movies(void) {
    const uint8_t body[2] = {MOVIES, (uint8_t)c.movied};

    for (int i = 0; c.own == c.hub && i < COOP_SEATS; i++) {
        if (i != c.own && c.hops[i].on) {
            hop_put(&c.hops[i], c.own, i, 0, body, sizeof body);
        }
    }
}

static void send_members(void) {
    uint8_t body[7 + COOP_SEATS * (7 + NAME_MOST + OPENRAC_P2P_OFFER_MOST)];
    size_t size = 7;

    body[0] = MEMBERS;
    body[1] = (uint8_t)c.here;
    body[2] = (uint8_t)c.seated;
    body[3] = (uint8_t)c.loading;
    body[4] = (uint8_t)c.most;
    body[5] = (uint8_t)c.hub;
    body[6] = c.epoch;

    for (int i = 0; i < COOP_SEATS; i++) {
        const struct member* const m = &c.members[i];
        const size_t name = strlen(m->name);

        if (!(c.seated >> i & 1u)) {
            continue;
        }

        body[size++] = (uint8_t)i;
        memcpy(body + size, &m->session, 4);
        size += 4;
        body[size++] = (uint8_t)name;
        memcpy(body + size, m->name, name);
        size += name;
        body[size++] = (uint8_t)(i != c.hub ? m->offer_size : 0);

        if (i != c.hub) {
            memcpy(body + size, m->offer, m->offer_size);
            size += m->offer_size;
        }
    }

    for (int i = 0; i < COOP_SEATS; i++) {
        if (i != c.hub && c.hops[i].on) {
            hop_put(&c.hops[i], c.own, i, 0, body, size);
        }
    }

    c.members_due = 0;
}

/* A record of the link's own. */
static void take_inner(int from, const uint8_t* body, size_t size, int64_t now) {
    if (size == 0) {
        return;
    }

    switch (body[0]) {
    case MEMBERS:
        if (c.own < 0 || c.own == c.hub || from != c.hub || size < 7 || body[5] != c.hub) {
            break;
        }
        {
            const unsigned seated = body[2];
            struct member members[COOP_SEATS];

            memset(members, 0, sizeof members);

            for (size_t at = 7; at + 7 <= size;) {
                const int seat = body[at];
                const size_t name = body[at + 5];

                if (seat >= COOP_SEATS || at + 6 + name + 1 > size || name > NAME_MOST) {
                    break;
                }

                memcpy(&members[seat].session, body + at + 1, 4);
                memcpy(members[seat].name, body + at + 6, name);
                members[seat].name[name] = 0;
                at += 6 + name;

                const size_t offer = body[at++];

                if (at + offer > size) {
                    break;
                }
                if (offer > 0 && offer <= OPENRAC_P2P_OFFER_MOST) {
                    memcpy(members[seat].offer, body + at, offer);
                    members[seat].offer_size = offer;

                    if (seat != c.own) {
                        openrac_p2p_take_offer(c.p2p, seat, body + at, offer, now);
                    }
                }

                at += offer;
            }

            for (int i = 0; i < COOP_SEATS; i++) {
                if (i != c.own && i != c.hub && (c.seated >> i & 1u) && !(seated >> i & 1u)) {
                    openrac_p2p_forget(c.p2p, i);
                }
            }

            memcpy(c.members, members, sizeof members);
            c.here = body[1] | 1u << c.own;
            c.seated = seated | 1u << c.own;
            c.loading = body[3];
            c.most = body[4];
            c.epoch = body[6]; /* a newcomer counts the next handover as the others do */
        }
        break;
    case NAME:
        if (c.own == c.hub && from != c.hub && from < COOP_SEATS && size - 1 <= NAME_MOST) {
            memcpy(c.members[from].name, body + 1, size - 1);
            c.members[from].name[size - 1] = 0;
            c.members_due = 1;
        }
        break;
    case OFFER:
        if (c.own == c.hub && from != c.hub && from < COOP_SEATS && size - 1 <= OPENRAC_P2P_OFFER_MOST) {
            memcpy(c.members[from].offer, body + 1, size - 1);
            c.members[from].offer_size = size - 1;
            c.members_due = 1;
        }
        break;
    case LOADS:
        if (size == 2 && from >= 0 && from < COOP_SEATS) {
            c.hops[from].loading = body[1] != 0;
            c.loading = body[1] != 0 ? c.loading | 1u << from : c.loading & ~(1u << from);
            c.members_due |= c.own == c.hub;
        }
        break;
    case MOVIE:
        if (size == 2 && c.own == c.hub && from != c.hub && from >= 0 && from < COOP_SEATS) {
            c.movied = body[1] != 0 ? c.movied | 1u << from : c.movied & ~(1u << from);
            send_movies();
        }
        break;
    case MOVIES:
        if (size == 2 && from == c.hub && c.own >= 0) {
            c.movied = (body[1] & ~(1u << c.own)) | (c.movied & 1u << c.own);
        }
        break;
    case BYE:
        if (c.own == c.hub && from != c.hub) {
            free_seat(from, "left");
        } else if (from == c.hub && c.own >= 0) {
            handover(now, "the host left");
        }
        break;
    default:
        break;
    }
}

/* A whole record from `hop`'s player. */
static void take_record(int hop, const uint8_t* bytes, size_t size, int64_t now) {
    if (size < 3) {
        return;
    }

    const int from = bytes[0], to = bytes[1], channel = bytes[2];

    /* A joiner speaks for himself; the host passes on the others' too. */
    if (from >= COOP_SEATS || (hop != c.hub && from != hop) || (c.own != c.hub && hop != c.hub)) {
        return;
    }
    if (channel == 0) {
        if (to == c.own || to == EVERYONE) {
            take_inner(from, bytes + 3, size - 3, now);
        }
        return;
    }
    if (to == c.own || to == EVERYONE) {
        deliver(from, channel, bytes + 3, size - 3);
    }
    /* The host passes it on. */
    if (c.own == c.hub) {
        for (int i = 0; i < COOP_SEATS; i++) {
            if (i != from && i != c.own && c.hops[i].on && (to == EVERYONE || to == i)) {
                hop_put(&c.hops[i], from, to, channel, bytes + 3, size - 3);
            }
        }
    }
}

static void take_piece(int seat, struct hop* h, const uint8_t* body, size_t size, int64_t now) {
    uint32_t number;

    if (size < 7 || size - 7 > PIECE_MOST || body[1] != h->epoch) {
        return;
    }

    memcpy(&number, body + 2, 4);
    h->answer = 1;

    /* Old, or too far ahead. */
    if (number - h->want >= WINDOW) {
        return;
    }

    struct piece* const piece = &h->in[number % WINDOW];

    if (!(piece->has && piece->number == number)) {
        piece->has = 1;
        piece->number = number;
        piece->last = body[6];
        piece->size = (uint16_t)(size - 7);
        memcpy(piece->bytes, body + 7, size - 7);
    }

    /* In order, into records. */
    for (;;) {
        struct piece* const next = &h->in[h->want % WINDOW];

        if (!next->has || next->number != h->want) {
            break;
        }
        if (!grow(&h->whole, &h->whole_room, h->whole_size + next->size)) {
            return;
        }

        memcpy(h->whole + h->whole_size, next->bytes, next->size);
        h->whole_size += next->size;
        next->has = 0;
        h->want++;

        if (next->last) {
            take_record(seat, h->whole, h->whole_size, now);
            h->whole_size = 0;

            /* The record may have closed the link. */
            if (!h->on) {
                return;
            }
        }
    }
}

static void send_input_to(int seat, int from, unsigned seats, const uint8_t* bytes, size_t size, int64_t now) {
    uint8_t body[OPENRAC_P2P_BODY_MOST];

    if (size + 3 > sizeof body) {
        return;
    }

    body[0] = 'I';
    body[1] = (uint8_t)from;
    body[2] = (uint8_t)seats;
    memcpy(body + 3, bytes, size);
    openrac_p2p_send(c.p2p, seat, body, size + 3, now);
}

static void take_input(int seat, const uint8_t* body, size_t size, int64_t now) {
    if (size < 3) {
        return;
    }

    const int from = body[1];
    const unsigned seats = body[2];

    /* From the one who sent it, or passed on by the host. */
    if (c.own < 0 || from >= COOP_SEATS || (seat != from && seat != c.hub)) {
        return;
    }
    if (seats == 0 || (seats >> c.own & 1u)) {
        deliver(from, COOP_INPUT, body + 3, size - 3);
    }
    if (c.own == c.hub && seats != 0) {
        for (int i = 0; i < COOP_SEATS; i++) {
            if (i != from && i != c.own && (seats >> i & 1u) && c.hops[i].on) {
                send_input_to(i, from, 0, body + 3, size - 3, now);
            }
        }
    }
}

/* ---- Who is here ---- */

static void free_seat(int seat, const char* why) {
    if (seat < 0 || seat >= COOP_SEATS || seat == c.hub || !c.hops[seat].on) {
        return;
    }

    hop_reset(&c.hops[seat]);
    openrac_p2p_forget(c.p2p, seat);
    memset(&c.members[seat], 0, sizeof c.members[seat]);
    c.here &= ~(1u << seat);
    c.seated &= ~(1u << seat);
    c.loading &= ~(1u << seat);
    c.members_due = 1;
    SAY("seat %d %s\n", seat, why);
}

/* A joiner's seat came with the door's answer: his stream to the host opens before anything after it
 * is read, or the host's first words (that he loads, perhaps for long) would be lost. */
static void take_seat(int64_t now) {
    if (c.phase != COOP_CODE_KNOCKING || openrac_p2p_seat(c.p2p) == OPENRAC_P2P_NO_SEAT) {
        return;
    }

    c.own = openrac_p2p_seat(c.p2p);
    c.hub = openrac_p2p_seat_giver(c.p2p);
    c.phase = COOP_CODE_SEATED;
    c.woke = now;
    c.here = c.seated = 1u << c.hub | 1u << c.own;
    c.revision = 0;

    if (c.hub < 0 || c.hub >= COOP_SEATS || c.hub == c.own || !hop_open(&c.hops[c.hub])) {
        c.phase = COOP_CODE_LOST;
        return;
    }

    SAY("the host gave this player seat %d\n", c.own);
}

static void follow_players(int64_t now) {
    if (c.own >= 0 && c.own == c.hub) {
        /* A knock: the lowest free seat, while the game has room. */
        const uint32_t knock = openrac_p2p_knocked(c.p2p);

        if (knock != 0) {
            int seat = -1, players = 0;

            for (int i = 0; i < COOP_SEATS; i++) {
                players += i == c.own || c.hops[i].on;
            }
            for (int i = 0; i < COOP_SEATS && seat < 0 && players < c.most; i++) {
                seat = i == c.own || c.hops[i].on ? -1 : i;
            }

            if (seat >= 0 && hop_open(&c.hops[seat]) && openrac_p2p_admit(c.p2p, knock, seat, now)) {
                memset(&c.members[seat], 0, sizeof c.members[seat]);
                c.hops[seat].admitted = now;
                c.members[seat].session = ++c.sessions;
                snprintf(c.members[seat].name, sizeof c.members[seat].name, "Player %d", seat + 1);
                c.here |= 1u << seat;
                c.seated |= 1u << seat;
                c.members_due = 1;
                SAY("a player joined in seat %d\n", seat);
            } else {
                if (seat >= 0) {
                    hop_reset(&c.hops[seat]);
                }

                openrac_p2p_admit(c.p2p, knock, -1, now);
            }
        }

        for (int i = 0; i < COOP_SEATS; i++) {
            struct hop* const h = &c.hops[i];

            if (!h->on || i == c.own) {
                continue;
            }

            const int heard = openrac_p2p_heard_ms(c.p2p, i, now);
            /* Nothing was read before the seat was given, nor while the host loaded. */
            const int64_t since = now - (h->admitted > c.woke ? h->admitted : c.woke);
            const int64_t quiet = heard >= 0 && heard < since ? heard : since;
            const int here = quiet < (h->loading || c.busy ? LOADING_MS : HERE_MS);

            if (here != (int)(c.here >> i & 1u)) {
                c.here ^= 1u << i;
                c.members_due = 1;
                h->gone = here ? 0 : now;
                SAY("seat %d is %s\n", i, here ? "back" : "not heard any more");
            }
            if (!here && h->gone != 0 && now - h->gone > KEEP_SEAT_MS) {
                free_seat(i, "was let go");
            }
        }

        if (c.members_due) {
            send_members();
        }
        return;
    }

    if (c.phase == COOP_CODE_KNOCKING && now - c.opened > KNOCK_MS) {
        c.phase = COOP_CODE_LOST;
        SAY("the host did not answer\n");
    }
    if (c.phase != COOP_CODE_SEATED) {
        return;
    }

    /* The host learns this player's offer, and each new one. */
    if (c.revision != openrac_p2p_revision(c.p2p)) {
        uint8_t body[1 + OPENRAC_P2P_OFFER_MOST] = {OFFER};

        c.revision = openrac_p2p_revision(c.p2p);
        hop_put(&c.hops[c.hub], c.own, c.hub, 0, body, 1 + openrac_p2p_offer(c.p2p, body + 1));
    }
    if (!c.named && c.name[0] != 0) {
        uint8_t body[1 + NAME_MOST] = {NAME};
        const size_t name = strlen(c.name);

        memcpy(body + 1, c.name, name);
        hop_put(&c.hops[c.hub], c.own, c.hub, 0, body, 1 + name);
        c.named = 1;
    }

    const int heard = openrac_p2p_heard_ms(c.p2p, c.hub, now);

    /* Before the host's first word, or after a load of this player's own, the time since counts. */
    const int64_t quiet = heard >= 0 && heard < now - c.woke ? heard : now - c.woke;
    const int loads = (c.loading >> c.hub & 1u) || c.busy;

    /* A host not heard is away, as a joiner is for him; after longer he is gone, and another leads. */
    const int here = quiet <= (loads ? LOADING_MS : HERE_MS);

    if (here != (int)(c.here >> c.hub & 1u)) {
        c.here ^= 1u << c.hub;
        SAY("the host is %s (%d ms)\n", here ? "back" : "not heard any more", (int)quiet);
    }
    if (!here && quiet > (loads ? LOADING_MS : HANDOVER_MS)) {
        handover(now, "the host is gone");
    }
}

/* The host left: the lowest seat still seated leads from here on, as in the game (coop.c). */
static void handover(int64_t now, const char* why) {
    const int old = c.hub;
    const unsigned left = (c.seated & ~(1u << old)) | 1u << c.own;
    int hub = c.own;

    for (int seat = COOP_SEATS - 1; seat >= 0; seat--) {
        hub = left >> seat & 1u ? seat : hub;
    }

    hop_reset(&c.hops[old]);
    openrac_p2p_forget(c.p2p, old);
    memset(&c.members[old], 0, sizeof c.members[old]);
    c.seated = left;
    c.here &= left;
    c.loading &= left;
    c.hub = hub;
    c.epoch++;
    c.woke = now;
    SAY("%s: seat %d leads the game now\n", why, hub);

    if (hub != c.own) {
        if (!hop_open(&c.hops[hub])) {
            c.phase = COOP_CODE_LOST;
        }

        c.hops[hub].epoch = c.epoch;
        return;
    }

    /* This player leads: a stream to each of the others, and a code of his own for newcomers, who
     * find him at the relay too. */
    c.phase = COOP_CODE_HOSTING;
    openrac_p2p_relay_host(c.p2p, 1);
    c.sessions = 0;

    for (int i = 0; i < COOP_SEATS; i++) {
        c.sessions = c.members[i].session > c.sessions ? c.members[i].session : c.sessions;

        if (i != c.own && (left >> i & 1u)) {
            if (hop_open(&c.hops[i])) {
                c.hops[i].admitted = now;
                c.hops[i].epoch = c.epoch;
            } else {
                free_seat(i, "could not be kept");
            }
        }
    }

    if (c.most < 1 || c.most > COOP_SEATS) {
        c.most = COOP_SEATS;
    }

    const char* upnp = openrac_env_string("OPENRAC_RAC4_COOP_UPNP");

    if (c.upnp == NULL && (upnp == NULL || strcmp(upnp, "off") != 0)) {
        c.upnp = openrac_upnp_map((uint16_t)openrac_p2p_port(c.p2p), openrac_p2p_lan(c.p2p), "OpenRAC Deadlocked co-op");
    }

    c.code[0] = c.reply[0] = '\0';
    c.outside = 0;
    c.opened = now - CODE_MS;
    c.members_due = 1;
}

/* ---- The code ---- */

static void follow_code(int64_t now) {
    uint32_t address = 0;
    uint16_t port = 0;

    if (c.own >= 0 && c.own == c.hub) {
        if (c.code[0] != '\0') {
            return; /* once shown, the code stays as it is */
        }

        const int mapping = openrac_upnp_state(c.upnp, &address, &port);
        const int late = now - c.opened >= CODE_MS;

        /* The router let the port in: the surest way, for every joiner. */
        if (mapping == OPENRAC_UPNP_MAPPED) {
            c.outside = 1;
            openrac_code_join(c.code, address, port, c.secret);
            SAY("the code is %s (the router opened the port)\n", c.code);
        } else if ((mapping == OPENRAC_UPNP_FAILED || late) && openrac_p2p_outside_place(c.p2p, &address, &port)) {
            c.outside = 1;
            openrac_code_join(c.code, address, port, c.secret);
            SAY("the code is %s (outside address; a joiner may need a reply code)\n", c.code);
        } else if (late) {
            const uint32_t lan = openrac_p2p_lan(c.p2p);

            openrac_code_join(
                c.code, lan != 0 ? lan : htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(c.p2p), c.secret
            );
            SAY("the code is %s (this network only: no STUN server answered)\n", c.code);
        }
        return;
    }

    if (c.reply[0] == '\0' && openrac_p2p_outside_place(c.p2p, &address, &port)) {
        openrac_code_reply(c.reply, address, port, c.secret);
    }
}

static void pump(void) {
    const int64_t now = now_ms();
    uint8_t body[OPENRAC_P2P_BODY_MOST];
    int seat, resends = RESENDS_A_PUMP;
    size_t size;

    if (c.p2p == NULL) {
        return;
    }

    /* After this program stood still, the others are judged from now: they were not heard because
     * nothing was read. */
    if (c.pumped != 0 && now - c.pumped > STALL_MS) {
        c.woke = now;
    }

    c.pumped = now;
    openrac_p2p_tick(c.p2p, now);
    take_seat(now); /* the door's answer came in the tick */

    while ((size = openrac_p2p_receive(c.p2p, &seat, body, sizeof body)) > 0) {
        if (seat < 0 || seat >= COOP_SEATS) {
            continue;
        }
        if (body[0] == 'I') {
            take_input(seat, body, size, now);
            continue;
        }

        /* The streams are the host's with each joiner. */
        const int hop = c.own == c.hub ? seat : seat == c.hub ? seat : -1;

        if (hop < 0 || !c.hops[hop].on) {
            continue;
        }
        if (body[0] == 'S') {
            take_piece(hop, &c.hops[hop], body, size, now);
        } else if (body[0] == 'A') {
            take_answer(&c.hops[hop], body, size);
        }
    }

    follow_code(now);
    follow_players(now);

    for (int i = 0; i < COOP_SEATS; i++) {
        struct hop* const h = &c.hops[i];

        if (!h->on || i == c.own) {
            continue;
        }
        if (h->answer) {
            answer(i, h, now);
        }

        hop_send(i, h, now, &resends);
    }
}

/* ---- The link ---- */

static int link_send(int to, int channel, const uint8_t* bytes, size_t size) {
    const int64_t now = now_ms();
    /* The pads go to those who are heard; the rest to every seat, which gets it when he is back. */
    const unsigned mine = c.own >= 0 ? 1u << c.own : 0u;
    const unsigned others = (channel == COOP_INPUT ? c.here : c.seated | c.here) & ~mine;
    const unsigned seats = to == COOP_ALL ? others : to >= 0 && to < COOP_SEATS ? 1u << to & others : 0u;

    if (c.own < 0 || seats == 0) {
        return 0;
    }
    if (channel == COOP_INPUT) {
        unsigned through_host = 0;

        for (int i = 0; i < COOP_SEATS; i++) {
            if (!(seats >> i & 1u)) {
                continue;
            }
            if (c.own == c.hub || i == c.hub || openrac_p2p_direct(c.p2p, i, now)) {
                send_input_to(i, c.own, 0, bytes, size, now);
            } else {
                through_host |= 1u << i;
            }
        }

        if (through_host != 0) {
            send_input_to(c.hub, c.own, through_host, bytes, size, now);
        }
        return 1;
    }

    const int whom = to == COOP_ALL ? (int)EVERYONE : to;

    if (c.own == c.hub) {
        for (int i = 0; i < COOP_SEATS; i++) {
            if (i != c.own && (seats >> i & 1u) && c.hops[i].on) {
                hop_put(&c.hops[i], c.own, whom, channel, bytes, size);
            }
        }
    } else {
        hop_put(&c.hops[c.hub], c.own, whom, channel, bytes, size);
    }

    int resends = 0;

    /* What can leave now leaves now. */
    for (int i = 0; i < COOP_SEATS; i++) {
        if (c.hops[i].on && i != c.own) {
            hop_send(i, &c.hops[i], now, &resends);
        }
    }

    return 1;
}

static size_t link_receive(int* from, int* channel, uint8_t bytes[COOP_STATE_MOST]) {
    pump();

    while (c.first != NULL) {
        struct record* const r = c.first;
        size_t size = 0;

        c.first = r->next;

        if (c.first == NULL) {
            c.last = NULL;
        }
        if (r->size > 0 && r->size <= COOP_STATE_MOST) {
            *from = r->from;
            *channel = r->channel;
            memcpy(bytes, r->bytes, r->size);
            size = r->size;
        }

        free(r);

        if (size > 0) {
            return size;
        }
    }

    return 0;
}

static void link_wait(int ms) {
    if (c.p2p != NULL && c.first == NULL) {
        openrac_p2p_wait(c.p2p, ms);
    }

    pump();
}

static unsigned link_here(void) {
    return c.own >= 0 ? c.here | 1u << c.own : 0;
}

static unsigned link_seated(void) {
    return c.own >= 0 ? c.seated | c.here | 1u << c.own : 0;
}

static void link_loads(int on) {
    const uint8_t body[2] = {LOADS, (uint8_t)(on != 0)};

    c.busy = on != 0;

    if (!on) {
        c.woke = now_ms();
    }

    if (c.own >= 0 && c.own == c.hub) {
        c.loading = on ? c.loading | 1u << c.own : c.loading & ~(1u << c.own);
        c.members_due = 1;
        send_members();
    } else if (c.own >= 0 && c.hops[c.hub].on) {
        hop_put(&c.hops[c.hub], c.own, c.hub, 0, body, sizeof body);
    }

    pump();
}

static const struct coop_link LINK = {
    link_send, link_receive, link_wait, link_here, link_seated, link_loads
};

/* ---- Opening ---- */

/* OPENRAC_RAC4_COOP_RELAY over the setting coop_relay; "off" for none. */
static void use_relay(void) {
    const char* relay = openrac_env_string("OPENRAC_RAC4_COOP_RELAY");

    if (relay == NULL || relay[0] == '\0') {
        relay = openrac_game_coop_relay();
    }
    if (relay == NULL || relay[0] == '\0' || strcmp(relay, "off") == 0) {
        return;
    }
    if (openrac_p2p_use_relay(c.p2p, relay)) {
        SAY("relay %s for who no direct way reaches\n", relay);
    } else {
        SAY("relay %s not found\n", relay);
    }

    /* Test only: OPENRAC_RAC4_COOP_ROUTER=strict acts as behind a router that lets in the relay alone. */
    const char* router = openrac_env_string("OPENRAC_RAC4_COOP_ROUTER");

    if (router != NULL && strcmp(router, "strict") == 0) {
        openrac_p2p_behind_router(c.p2p, 2);
        SAY("behind a made-up strict router\n");
    }
}

static const char* stun_servers(void) {
    const char* stun = openrac_env_string("OPENRAC_RAC4_COOP_STUN");

    return stun != NULL ? stun : OPENRAC_P2P_STUN_DEFAULT;
}

const struct coop_link* coop_link_code_host(int most, int port) {
    coop_link_code_close();
    openrac_movie_blank_hook = pump_in_movie;

    if (!openrac_p2p_random(c.secret, sizeof c.secret)) {
        return NULL;
    }

    const uint32_t room = openrac_p2p_door_room(c.secret, sizeof c.secret);

    c.p2p = openrac_p2p_open(room, 0, stun_servers(), port != 0 ? port : CODE_PORT);

    /* The usual port is taken (another program hosts): any other. */
    if (c.p2p == NULL && port == 0) {
        c.p2p = openrac_p2p_open(room, 0, stun_servers(), 0);
    }
    if (c.p2p == NULL) {
        coop_link_code_close();
        return NULL;
    }

    openrac_p2p_door(c.p2p, c.secret, sizeof c.secret);
    use_relay();

    /* OPENRAC_RAC4_COOP_UPNP=off leaves the router alone (tests). */
    const char* upnp = openrac_env_string("OPENRAC_RAC4_COOP_UPNP");

    if (upnp == NULL || strcmp(upnp, "off") != 0) {
        c.upnp = openrac_upnp_map((uint16_t)openrac_p2p_port(c.p2p), openrac_p2p_lan(c.p2p), "OpenRAC Deadlocked co-op");
    }

    c.phase = COOP_CODE_HOSTING;
    c.most = most < 1 ? 1 : most > COOP_SEATS ? COOP_SEATS : most;
    c.own = 0;
    c.here = c.seated = 1u;
    memcpy(c.name, s_name, sizeof c.name);
    c.sessions = 1;
    c.members[0].session = 1;
    snprintf(c.members[0].name, sizeof c.members[0].name, "%s", c.name[0] != 0 ? c.name : "Host");
    c.opened = now_ms();
    SAY("hosting on port %d for %d players\n", openrac_p2p_port(c.p2p), c.most);
    return &LINK;
}

const struct coop_link* coop_link_code_join(const char* code) {
    uint32_t address;
    uint16_t port;
    uint8_t secret[OPENRAC_CODE_SECRET];

    coop_link_code_close();
    openrac_movie_blank_hook = pump_in_movie;

    if (!openrac_code_read_join(code, &address, &port, secret)) {
        return NULL;
    }

    memcpy(c.secret, secret, sizeof secret);
    c.p2p = openrac_p2p_open(
        openrac_p2p_door_room(secret, sizeof secret), OPENRAC_P2P_NO_SEAT, stun_servers(), 0
    );

    if (c.p2p == NULL) {
        return NULL;
    }

    openrac_p2p_door(c.p2p, secret, sizeof secret);
    use_relay();
    openrac_p2p_knock_relay(c.p2p);
    openrac_p2p_knock(c.p2p, address, port);
    /* A host on this network, whose router may not take its own outside address: to the whole
     * network, and to this network's own broadcast address (its last number 255), which some
     * devices and routers pass on where they drop the first. */
    const uint32_t lan = (uint32_t)ntohl(openrac_p2p_lan(c.p2p));

    for (int i = 0; i < 2; i++) {
        const uint32_t to = i == 0 ? INADDR_BROADCAST : lan != 0 ? (lan | 0xFFu) : 0;

        if (to != 0) {
            openrac_p2p_knock(c.p2p, htonl(to), port);

            if (port != CODE_PORT) {
                openrac_p2p_knock(c.p2p, htonl(to), CODE_PORT);
            }
        }
    }

    /* And at each address of this network in turn: a console may hear no broadcast. */
    openrac_p2p_knock_network(c.p2p, htonl(lan), port);

    const uint32_t to_host = (uint32_t)ntohl(address);

    SAY("knocking at %u.%u.%u.%u:%u and this network (this game at %u.%u.%u.%u)\n", (unsigned)(to_host >> 24),
        (unsigned)(to_host >> 16 & 0xFFu), (unsigned)(to_host >> 8 & 0xFFu), (unsigned)(to_host & 0xFFu),
        (unsigned)port, (unsigned)(lan >> 24), (unsigned)(lan >> 16 & 0xFFu), (unsigned)(lan >> 8 & 0xFFu),
        (unsigned)(lan & 0xFFu));

    c.phase = COOP_CODE_KNOCKING;
    c.own = -1;
    memcpy(c.name, s_name, sizeof c.name);
    c.opened = now_ms();
    SAY("knocking with code %s\n", code);
    return &LINK;
}

void coop_link_code_close(void) {
    if (c.p2p != NULL && c.own >= 0) {
        const uint8_t bye[1] = {BYE};

        /* The others hear it at once, as far as it goes: nothing waits for an answer now. */
        for (int i = 0; i < COOP_SEATS; i++) {
            if (c.hops[i].on && i != c.own) {
                hop_put(&c.hops[i], c.own, i, 0, bye, sizeof bye);

                int resends = 0;

                hop_send(i, &c.hops[i], now_ms(), &resends);
            }
        }
    }

    for (int i = 0; i < COOP_SEATS; i++) {
        hop_reset(&c.hops[i]);
    }
    while (c.first != NULL) {
        struct record* const r = c.first;

        c.first = r->next;
        free(r);
    }

    openrac_p2p_close(c.p2p);
    openrac_upnp_close(c.upnp);
    memset(&c, 0, sizeof c);
    c.own = -1;
}

void coop_link_code_tick(void) {
    pump();
}

void coop_link_code_movie(int reached) {
    const uint8_t body[2] = {MOVIE, (uint8_t)(reached != 0)};

    if (c.p2p == NULL || c.own < 0) {
        return;
    }

    if (reached) {
        c.movied |= 1u << c.own;
    } else {
        /* The host begins a level for all: nobody has its movie yet. */
        c.movied = c.own == c.hub ? 0 : c.movied & ~(1u << c.own);
    }

    if (c.own == c.hub) {
        send_movies();
    } else if (c.hops[c.hub].on) {
        hop_put(&c.hops[c.hub], c.own, c.hub, 0, body, sizeof body);
    }

    pump();
}

unsigned coop_link_code_movie_waits(unsigned seats) {
    if (c.p2p == NULL || c.own < 0) {
        return 0;
    }

    pump();
    return seats & c.here & ~c.movied & ~(1u << c.own);
}

/* While a movie plays (the host's first cutscene, while the others wait in the staging menu): the
 * game's ticks stand still, but the others must still hear this player. */
static void pump_in_movie(void) {
    if (c.p2p != NULL) {
        pump();
    }
}

int coop_link_code_phase(void) {
    return c.phase;
}

int coop_link_code_seat(void) {
    return c.own;
}

const char* coop_link_code_text(void) {
    return c.code;
}

int coop_link_code_outside(void) {
    return c.outside;
}

const char* coop_link_code_reply(void) {
    return c.reply;
}

int coop_link_code_take_reply(const char* reply) {
    uint32_t address;
    uint16_t port;

    if (c.own < 0 || c.own != c.hub || !openrac_code_read_reply(reply, &address, &port, c.secret)) {
        return 0;
    }

    openrac_p2p_knock_back(c.p2p, address, port, now_ms());
    SAY("opening the way to a joiner's reply code\n");
    return 1;
}

int coop_link_code_direct(int seat) {
    return c.p2p != NULL && openrac_p2p_direct(c.p2p, seat, now_ms());
}

void coop_link_code_name(const char* name) {
    snprintf(s_name, sizeof s_name, "%s", name != NULL ? name : "");
}

int32_t coop_link_code_member(int seat, char name[33]) {
    if (seat < 0 || seat >= COOP_SEATS || !((c.seated | c.here) >> seat & 1u)) {
        name[0] = 0;
        return 0;
    }

    snprintf(name, 33, "%s", c.members[seat].name);
    return c.members[seat].session;
}

int coop_link_code_away(int seat) {
    return seat >= 0 && seat < COOP_SEATS && (c.seated >> seat & 1u) && !(c.here >> seat & 1u);
}

uint32_t coop_link_code_room(void) {
    return c.p2p != NULL ? openrac_p2p_door_room(c.secret, sizeof c.secret) : 0;
}

int coop_link_code_most(void) {
    return c.own >= 0 && c.own == c.hub ? c.most : COOP_SEATS;
}

int coop_link_code_hub(void) {
    return c.own >= 0 ? c.hub : 0;
}
