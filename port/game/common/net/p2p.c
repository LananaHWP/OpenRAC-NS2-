/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See openrac/net_p2p.h.
 *
 * A packet: "OP2P", u8 kind, u8 from, u8 to, u8 0, u32 room, u64 number (the head, 20 bytes), then the
 * body sealed with the sender's key, the head as its associated data, and the 16 bytes of its tag. The
 * nonce is the kind and the sender's seat, two zeros, and the number. Numbers count up per sender.
 *
 * An offer: u8 version, u8 seat, u32 room, u32 revision, the sender's key (32 bytes), u8 places, then
 * each place as u32 address and u16 port. Numbers have their high byte first.
 *
 * Through a relay (openrac/net_relay.h) a packet goes with the relay's head before it. A place there
 * is written 240.0.x.y port 1, x.y being its tag: no datagram comes from that range, so such a place
 * is never taken for a direct one, even when the relay runs on a player's own computer. */
#include "openrac/net_p2p.h"
#include "openrac/net_relay.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET socket_t;
#define NO_SOCKET INVALID_SOCKET
#define close_socket closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int socket_t;
#define NO_SOCKET (-1)
#define close_socket close
#endif

#include <mbedtls/chachapoly.h>
#include <mbedtls/platform_util.h>
#include <mbedtls/sha256.h>
#include <psa/crypto.h>

#if defined(OPENRAC_SWITCH2)
void openrac_switch2_net_init(void); /* platform_switch2/compat.c */
#endif

#define MAGIC 0x4F503250u /* "OP2P" */
#define HEAD 20u
#define TAG 16u
#define KEY 32u
#define VERSION 1u
#define PLACES 8 /* of a peer: his offer's and the ones he was seen at */
#define OFFER_PLACES 6
#define PLACE_BYTES 6u
#define OFFER_HEAD (1u + 1u + 4u + 4u + KEY + 1u)
#define WIRE_MOST (HEAD + OPENRAC_P2P_BODY_MOST + TAG)
#define INBOX 64
#define STUN_SERVERS 4
#define STUN_MAGIC 0x2112A442u

/* Times, in milliseconds. */
#define FRESH_MS 3000       /* after an offer: probes this often */
#define FRESH_EVERY 50
#define TRYING_MS 15000     /* then this often until then */
#define TRYING_EVERY 250
#define LATER_EVERY 2000    /* and slowly ever after */
#define KEEP_EVERY 500      /* along a way that works */
#define SILENT_MS 2000      /* a way that said nothing so long is gone */
#define STUN_EVERY 200      /* until a server answers */
#define STUN_AGAIN 20000    /* then, so that the router keeps the way open */
#define STUN_GIVE_UP 10000

enum kind {
    PROBE = 1, /* u32 token, u32 time: answer me */
    ANSWER,    /* u32 token, u32 time, u32 address, u16 port: where the probe came from */
    DATA,
    /* Sealed with the door's key (a code's secret): */
    KNOCK, /* from a player with no seat: u32 his knock's number, his offer */
    SEAT,  /* the host's answer: u32 the knock's number, u8 the seat, the host's offer */
    OPEN   /* the host's, to a joiner's place, so that his router lets the joiner in: nothing */
};

#define NO_SEAT 0xFFu
#define KNOCK_PLACES 8
#define KNOCKS 8
#define KNOCK_EVERY 200
#define SWEEP_EACH 16
#define WRONG_MOST 10
#define WRONG_MS 60000
#define OPEN_EVERY 250
#define OPEN_MS 30000

struct place {
    uint32_t address; /* network order */
    uint16_t port;    /* host order */
};

struct peer {
    int known; /* his offer came */
    uint32_t revision;
    uint8_t key[KEY];
    mbedtls_chachapoly_context open;
    struct place places[PLACES];
    int count;
    int has_way;
    struct place way; /* where he answered from */
    int64_t heard, offered, next_probe;
    int64_t direct;    /* when he was last heard on a way of his own, not the relay's */
    int64_t way_heard; /* when he was last heard on his way */
    int rtt;
    uint64_t high, seen; /* his numbers: the highest, and a bit for each of the 64 below it */
};

struct message {
    int seat;
    size_t size;
    uint8_t bytes[OPENRAC_P2P_BODY_MOST];
};

struct lookup {
    atomic_int refs, done;
    char names[256];
    struct place found[STUN_SERVERS];
    int count;
};

/* Datagrams held back by a test's bad network, until their time. */
#define HELD_MOST 512

struct held {
    int64_t at;
    struct place to;
    uint16_t size;
    uint8_t bytes[OPENRAC_P2P_BODY_MOST + 64];
};

struct impairment {
    int loss, delay, jitter;
    uint32_t dice;
    struct held held[HELD_MOST];
    int count;
};

struct knock {
    uint32_t id;
    struct place from;
    int seat; /* -1 while it waits */
    size_t size;
    uint8_t offer[OPENRAC_P2P_OFFER_MOST];
};

struct door {
    mbedtls_chachapoly_context seal;
    uint64_t number; /* from a random start: several joiners share the key */
    /* The joiner's. */
    uint32_t id;
    int giver; /* the seat of the host who answered */
    struct place places[KNOCK_PLACES];
    int count;
    int64_t next;
    /* Every address of this network in turn (host order, its last number 0), for a host that hears
     * no broadcast; the next one, and the port. */
    uint32_t sweep;
    int sweep_at;
    uint16_t sweep_port;
    /* The host's. Wrong guesses at the code's secret since `wrong_since`: past WRONG_MOST a minute, no
     * knock is heard until the minute is over (a code's secret is short, like a PIN). */
    int wrong;
    int64_t wrong_since;
    struct knock knocks[KNOCKS];
    struct place open_to;
    int64_t open_until, open_next;
};

struct openrac_p2p {
    socket_t fd;
    uint32_t room;
    int own;
    uint16_t port;
    uint8_t key[KEY];
    mbedtls_chachapoly_context seal;
    uint64_t number;
    uint32_t revision, token;

    struct place locals[3];
    int local_count;
    struct place outside;
    int has_outside;

    struct lookup* lookup;
    struct place stun[STUN_SERVERS];
    int stun_count, stun_ready;
    uint8_t stun_id[12];
    int64_t stun_next, stun_since;

    struct peer peers[OPENRAC_P2P_PEERS];
    struct message* inbox;
    unsigned first, count;

    /* A test's bad network: what is held back, and the time now (the last tick or send). */
    struct impairment* bad;
    int64_t clock;

    /* A relay for when no direct way works: its place, this socket's tag there, and whether it also
     * answers for the room's host. */
    int has_relay, relay_host;
    struct place relay;
    uint16_t relay_tag;
    int64_t relay_next;

    /* A test's router: only places this socket sent to are let in (a port-restricted NAT). */
    struct place* opened;
    int opened_count, strict;

    struct door* door; /* NULL until a code's secret opens it */
};

/* ---- Bytes ---- */

static void put16(uint8_t* p, uint32_t v) {
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void put32(uint8_t* p, uint32_t v) {
    put16(p, v >> 16);
    put16(p + 2, v);
}

static uint32_t get16(const uint8_t* p) {
    return (uint32_t)p[0] << 8 | p[1];
}

static uint32_t get32(const uint8_t* p) {
    return get16(p) << 16 | get16(p + 2);
}

static int same(struct place a, struct place b) {
    return a.address == b.address && a.port == b.port;
}

/* ---- The socket ---- */

static void to_sockaddr(struct place at, struct sockaddr_in* out) {
    memset(out, 0, sizeof *out);
    out->sin_family = AF_INET;
    out->sin_addr.s_addr = at.address;
    out->sin_port = htons(at.port);
}

#define OPENED_MOST 64
#define RELAYED_NET 0xF0000000u /* 240.0.0.0: a place through the relay */
#define RELAY_AGAIN_MS 10000

static int relayed(struct place at) {
    return (ntohl(at.address) & 0xFFFF0000u) == RELAYED_NET;
}

static struct place relayed_place(uint16_t tag) {
    return (struct place){htonl(RELAYED_NET | tag), 1};
}

static void put16(uint8_t* p, uint32_t v);
static void put32(uint8_t* p, uint32_t v);

static void send_now(openrac_p2p* p, struct place at, const uint8_t* bytes, size_t size) {
    struct sockaddr_in to;
    uint8_t wrapped[OPENRAC_RELAY_HEAD + 1600];

    /* Through the relay: its head names this socket and the one it goes to. */
    if (relayed(at)) {
        if (!p->has_relay || size > sizeof wrapped - OPENRAC_RELAY_HEAD) {
            return;
        }

        put32(wrapped, OPENRAC_RELAY_MAGIC);
        put32(wrapped + 4, p->room);
        put16(wrapped + 8, p->relay_tag);
        put16(wrapped + 10, ntohl(at.address) & 0xFFFFu);
        memcpy(wrapped + OPENRAC_RELAY_HEAD, bytes, size);
        bytes = wrapped;
        size += OPENRAC_RELAY_HEAD;
        at = p->relay;
    }

    if (p->opened != NULL) {
        int known = 0;

        for (int i = 0; i < p->opened_count && !known; i++) {
            known = same(p->opened[i], at);
        }
        if (!known && p->opened_count < OPENED_MOST) {
            p->opened[p->opened_count++] = at;
        }
    }

    to_sockaddr(at, &to);
    sendto(p->fd, (const char*)bytes, (int)size, 0, (const struct sockaddr*)&to, sizeof to);
}

/* A test's dice (xorshift): no secret hangs on them. */
static uint32_t roll(struct impairment* bad) {
    bad->dice ^= bad->dice << 13;
    bad->dice ^= bad->dice >> 17;
    bad->dice ^= bad->dice << 5;

    return bad->dice;
}

/* Sends what a test's bad network held back and whose time has come. */
static void send_held(openrac_p2p* p) {
    struct impairment* bad = p->bad;
    int kept = 0;

    for (int i = 0; bad != NULL && i < bad->count; i++) {
        if (bad->held[i].at <= p->clock) {
            send_now(p, bad->held[i].to, bad->held[i].bytes, bad->held[i].size);
        } else {
            bad->held[kept++] = bad->held[i];
        }
    }

    if (bad != NULL) {
        bad->count = kept;
    }
}

static void send_to(openrac_p2p* p, struct place at, const uint8_t* bytes, size_t size) {
    struct impairment* bad = p->bad;

    if (at.address == 0 || at.port == 0) {
        return;
    }
    if (bad == NULL) {
        send_now(p, at, bytes, size);
        return;
    }
    /* Lost, or no room to hold it: gone as on a bad network. */
    if ((int)(roll(bad) % 1000u) < bad->loss || bad->count == HELD_MOST || size > sizeof bad->held[0].bytes) {
        return;
    }

    struct held* h = &bad->held[bad->count++];

    h->at = p->clock + bad->delay + (bad->jitter > 0 ? (int)(roll(bad) % (uint32_t)(bad->jitter + 1)) : 0);
    h->to = at;
    h->size = (uint16_t)size;
    memcpy(h->bytes, bytes, size);
    send_held(p);
}

void openrac_p2p_behind_router(openrac_p2p* p, int on) {
    if (p == NULL) {
        return;
    }

    free(p->opened);
    p->opened = on ? calloc(OPENED_MOST, sizeof *p->opened) : NULL;
    p->opened_count = 0;
    p->strict = on == 2;
}

void openrac_p2p_impair(openrac_p2p* p, int loss, int delay, int jitter) {
    if (p == NULL) {
        return;
    }
    if (loss <= 0 && delay <= 0 && jitter <= 0) {
        free(p->bad);
        p->bad = NULL;
        return;
    }
    if (p->bad == NULL && (p->bad = calloc(1, sizeof *p->bad)) == NULL) {
        return;
    }

    p->bad->loss = loss < 0 ? 0 : loss > 1000 ? 1000 : loss;
    p->bad->delay = delay < 0 ? 0 : delay;
    p->bad->jitter = jitter < 0 ? 0 : jitter;
    p->bad->dice = 0x9E3779B9u ^ (uint32_t)p->own * 7919u;
}

static int nonblocking(socket_t fd) {
#ifdef _WIN32
    u_long on = 1;
    DWORD off = FALSE, size = 0;

    /* A probe to a closed port comes back as an ICMP error, which would fail the next read. */
    WSAIoctl(fd, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, NULL, 0, &size, NULL, NULL); /* SIO_UDP_CONNRESET */
    return ioctlsocket(fd, FIONBIO, &on) == 0;
#else
    return fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK) == 0;
#endif
}

/* Whether a failed read only means that nothing is here. */
static int nothing_more(void) {
#ifdef _WIN32
    return WSAGetLastError() == WSAEWOULDBLOCK;
#else
    return errno == EAGAIN || errno == EWOULDBLOCK;
#endif
}

/* The address this computer leaves by, found by the route to an address nobody has: nothing is sent. */
static uint32_t own_address(void) {
    const socket_t fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in to, here;
    socklen_t size = sizeof here;
    uint32_t found = 0;

    if (fd == NO_SOCKET) {
        return 0;
    }

    to_sockaddr((struct place){htonl(0xC0000201u), 9}, &to); /* 192.0.2.1, kept for documentation */

    if (connect(fd, (const struct sockaddr*)&to, sizeof to) == 0
        && getsockname(fd, (struct sockaddr*)&here, &size) == 0) {
        found = here.sin_addr.s_addr;
    }

    close_socket(fd);

#if defined(OPENRAC_SWITCH2)
    /* The console's network service knows it where a socket's route does not tell it. */
    if (found == 0) {
        found = (uint32_t)gethostid();
    }
#endif

    return found;
}

/* ---- Looking up the STUN servers ---- */

static void lookup_drop(struct lookup* l) {
    if (atomic_fetch_sub(&l->refs, 1) == 1) {
        free(l);
    }
}

static void lookup_run(struct lookup* l) {
    char* rest = l->names;

    while (rest != NULL && *rest != '\0' && l->count < STUN_SERVERS) {
        char* const next = strchr(rest, ',');
        char* const colon = strrchr(rest, ':');
        struct addrinfo hints = {0}, *found = NULL;

        if (next != NULL) {
            *next = '\0';
        }

        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;

        if (colon != NULL && (next == NULL || colon < next)) {
            *colon = '\0';

            if (getaddrinfo(rest, colon + 1, &hints, &found) == 0 && found != NULL) {
                const struct sockaddr_in* at = (const struct sockaddr_in*)found->ai_addr;

                l->found[l->count++] = (struct place){at->sin_addr.s_addr, ntohs(at->sin_port)};
            }
            if (found != NULL) {
                freeaddrinfo(found);
            }
        }

        rest = next != NULL ? next + 1 : NULL;
    }

    atomic_store(&l->done, 1);
    lookup_drop(l);
}

#ifdef _WIN32
static DWORD WINAPI lookup_thread(LPVOID l) {
    lookup_run(l);
    return 0;
}
#else
static void* lookup_thread(void* l) {
    lookup_run(l);
    return NULL;
}
#endif

static void lookup_start(openrac_p2p* p, const char* names) {
    struct lookup* l = calloc(1, sizeof *l);

    if (l == NULL) {
        return;
    }

    snprintf(l->names, sizeof l->names, "%s", names);
    atomic_init(&l->refs, 2);
    atomic_init(&l->done, 0);
    p->lookup = l;

#ifdef _WIN32
    const HANDLE thread = CreateThread(NULL, 0, lookup_thread, l, 0, NULL);

    if (thread != NULL) {
        CloseHandle(thread);
        return;
    }
#else
    pthread_t thread;

    if (pthread_create(&thread, NULL, lookup_thread, l) == 0) {
        pthread_detach(thread);
        return;
    }
#endif

    lookup_drop(l);
    lookup_drop(l);
    p->lookup = NULL;
}

/* ---- STUN (RFC 8489): a binding request, and the address its answer saw ---- */

static void stun_ask(openrac_p2p* p) {
    uint8_t ask[20] = {0x00, 0x01, 0x00, 0x00};

    put32(ask + 4, STUN_MAGIC);
    memcpy(ask + 8, p->stun_id, sizeof p->stun_id);

    for (int i = 0; i < p->stun_count; i++) {
        send_to(p, p->stun[i], ask, sizeof ask);
    }
}

/* Returns 1 for an answer to our request, with the address it saw. */
static int stun_answer(const openrac_p2p* p, const uint8_t* in, size_t size, struct place* seen) {
    if (size < 20 || get16(in) != 0x0101 || get32(in + 4) != STUN_MAGIC
        || memcmp(in + 8, p->stun_id, sizeof p->stun_id) != 0 || 20u + get16(in + 2) > size) {
        return 0;
    }

    const size_t end = 20u + get16(in + 2);
    int found = 0;

    for (size_t at = 20; at + 4 <= end;) {
        const uint32_t type = get16(in + at), length = get16(in + at + 2);

        if (at + 4 + length > end) {
            break;
        }
        /* XOR-MAPPED-ADDRESS, or the old MAPPED-ADDRESS; IPv4 only. */
        if ((type == 0x0020 || type == 0x0001) && length >= 8 && in[at + 5] == 0x01) {
            const uint32_t mask = type == 0x0020 ? STUN_MAGIC : 0;

            seen->port = (uint16_t)(get16(in + at + 6) ^ (mask >> 16));
            seen->address = htonl(get32(in + at + 8) ^ mask);
            found = 1;

            if (type == 0x0020) {
                break;
            }
        }

        at += 4 + ((length + 3u) & ~3u);
    }

    return found;
}

/* ---- Sealing ---- */

static void nonce_of(const uint8_t* head, uint8_t nonce[12]) {
    nonce[0] = head[4];
    nonce[1] = head[5];
    nonce[2] = nonce[3] = 0;
    memcpy(nonce + 4, head + 12, 8);
}

static void send_sealed(
    openrac_p2p* p, int to, enum kind kind, struct place at, const uint8_t* body, size_t size
) {
    uint8_t wire[WIRE_MOST], nonce[12];
    const uint64_t number = ++p->number;

    if (size > OPENRAC_P2P_BODY_MOST) {
        return;
    }

    put32(wire, MAGIC);
    wire[4] = (uint8_t)kind;
    wire[5] = (uint8_t)p->own;
    wire[6] = (uint8_t)to;
    wire[7] = 0;
    put32(wire + 8, p->room);
    put32(wire + 12, (uint32_t)(number >> 32));
    put32(wire + 16, (uint32_t)number);
    nonce_of(wire, nonce);

    if (mbedtls_chachapoly_encrypt_and_tag(
            &p->seal, size, nonce, wire, HEAD, body, wire + HEAD, wire + HEAD + size
        )
        == 0) {
        send_to(p, at, wire, HEAD + size + TAG);
    }
}

static void send_door(openrac_p2p* p, enum kind kind, int to, struct place at, const uint8_t* body, size_t size) {
    uint8_t wire[WIRE_MOST], nonce[12];
    const uint64_t number = ++p->door->number;

    if (size > OPENRAC_P2P_BODY_MOST) {
        return;
    }

    put32(wire, MAGIC);
    wire[4] = (uint8_t)kind;
    wire[5] = (uint8_t)p->own;
    wire[6] = (uint8_t)to;
    wire[7] = 0;
    put32(wire + 8, p->room);
    put32(wire + 12, (uint32_t)(number >> 32));
    put32(wire + 16, (uint32_t)number);
    nonce_of(wire, nonce);

    if (mbedtls_chachapoly_encrypt_and_tag(
            &p->door->seal, size, nonce, wire, HEAD, body, wire + HEAD, wire + HEAD + size
        )
        == 0) {
        send_to(p, at, wire, HEAD + size + TAG);
    }
}

/* Whether a number of the peer's is new; it is marked as seen. */
static int fresh(struct peer* peer, uint64_t number) {
    if (number > peer->high) {
        const uint64_t ahead = number - peer->high;

        peer->seen = ahead >= 64 ? 0 : peer->seen << ahead;
        peer->seen |= ahead <= 64 ? 1ull << (ahead - 1) : 0; /* the old highest */
        peer->high = number;
        return 1;
    }

    const uint64_t behind = peer->high - number;

    if (behind == 0 || behind > 64 || (peer->seen & 1ull << (behind - 1))) {
        return 0;
    }

    peer->seen |= 1ull << (behind - 1);

    return 1;
}

/* ---- Peers ---- */

static void add_place(struct peer* peer, struct place at) {
    if (at.address == 0 || at.port == 0) {
        return;
    }

    for (int i = 0; i < peer->count; i++) {
        if (same(peer->places[i], at)) {
            return;
        }
    }

    /* The last place is the one he was last seen at, beside those he offered. */
    peer->places[peer->count < PLACES ? peer->count++ : PLACES - 1] = at;
}

static void probe(openrac_p2p* p, int seat, struct peer* peer, int64_t now) {
    uint8_t body[8];

    put32(body, p->token);
    put32(body + 4, (uint32_t)now);

    if (peer->has_way) {
        send_sealed(p, seat, PROBE, peer->way, body, sizeof body);

        if (!relayed(peer->way)) {
            return;
        }
    }

    /* No way yet, or only the relay's: every direct place is tried, for one may open later. */
    for (int i = 0; i < peer->count; i++) {
        if (!peer->has_way || !relayed(peer->places[i])) {
            send_sealed(p, seat, PROBE, peer->places[i], body, sizeof body);
        }
    }
}

static int64_t probe_every(const struct peer* peer, int64_t now) {
    const int64_t since = now - peer->offered;

    return peer->has_way          ? KEEP_EVERY
           : since < FRESH_MS     ? FRESH_EVERY
           : since < TRYING_MS    ? TRYING_EVERY
                                  : LATER_EVERY;
}

/* How good a way is: the relay's 0, an outside address 1, one of a home network 2 (a router that
 * sends its own outside address back in may do it for a while only). */
static int rank(struct place at) {
    const uint32_t a = ntohl(at.address);

    if (relayed(at)) {
        return 0;
    }

    return (a >> 24) == 10 || (a >> 24) == 127 || (a >> 20) == 0xAC1u || (a >> 16) == 0xC0A8u
                   || (a >> 16) == 0xA9FEu
               ? 2
               : 1;
}

/* A way that still answers is kept over a worse one. */
static int keeps_way(const struct peer* peer, struct place from, int64_t now) {
    return peer->has_way && rank(from) < rank(peer->way) && now - peer->way_heard < 3000;
}

/* Takes `at` as the way to `seat`, and says so when it is another. */
static void set_way(struct peer* peer, int seat, struct place at, int64_t now) {
    static int said;

    if ((!peer->has_way || !same(peer->way, at)) && said < 64) {
        const uint32_t a = ntohl(at.address);

        said++;
        fprintf(stderr, "[info] p2p: %lld ms: seat %d's way is %u.%u.%u.%u:%u (%s)\n", (long long)now, seat,
                (unsigned)(a >> 24), (unsigned)(a >> 16 & 0xFFu), (unsigned)(a >> 8 & 0xFFu), (unsigned)(a & 0xFFu),
                (unsigned)at.port, rank(at) == 0 ? "the relay" : rank(at) == 1 ? "outside" : "this network");
    }

    peer->has_way = 1;
    peer->way = at;
    peer->way_heard = now;
}

static int way_works(const struct peer* peer, int64_t now) {
    return peer->known && peer->has_way && now - peer->heard < SILENT_MS;
}

static void keep(openrac_p2p* p, int seat, const uint8_t* body, size_t size) {
    struct message* m;

    if (p->count == INBOX) {
        p->first = (p->first + 1) % INBOX; /* the oldest goes: these are repeated anyway */
        p->count--;
    }

    m = &p->inbox[(p->first + p->count++) % INBOX];
    m->seat = seat;
    m->size = size;
    memcpy(m->bytes, body, size);
}

static void send_seat(openrac_p2p* p, const struct knock* k) {
    uint8_t body[5 + OPENRAC_P2P_OFFER_MOST];

    put32(body, k->id);
    body[4] = (uint8_t)k->seat;
    send_door(p, SEAT, NO_SEAT, k->from, body, 5 + openrac_p2p_offer(p, body + 5));
}

static void take_door(openrac_p2p* p, const uint8_t* in, size_t size, struct place from, int64_t now) {
    uint8_t body[OPENRAC_P2P_BODY_MOST], nonce[12];
    struct door* const door = p->door;
    const size_t length = size - HEAD - TAG;

    nonce_of(in, nonce);

    if (door == NULL) {
        return;
    }
    if (mbedtls_chachapoly_auth_decrypt(&door->seal, length, nonce, in, HEAD, in + HEAD + length, in + HEAD, body)
        != 0) {
        /* The room's number but not its key: a wrong guess as well. */
        if (in[4] == KNOCK && p->own != NO_SEAT) {
            door->wrong++;
        }
        return;
    }

    /* A knock, at a host with a seat of his own. */
    if (in[4] == KNOCK && in[5] == NO_SEAT && p->own != NO_SEAT && length > 4 && length - 4 <= OPENRAC_P2P_OFFER_MOST) {
        const uint32_t id = get32(body);
        struct knock* free_one = NULL;

        for (int i = 0; i < KNOCKS; i++) {
            struct knock* const k = &door->knocks[i];

            if (k->id == id) {
                k->from = from;

                /* He knocks again: the seat did not reach him. */
                if (k->seat >= 0) {
                    send_seat(p, k);
                }
                return;
            }
            if (k->id == 0 && free_one == NULL) {
                free_one = k;
            }
        }

        if (free_one != NULL && id != 0) {
            free_one->id = id;
            free_one->from = from;
            free_one->seat = -1;
            free_one->size = length - 4;
            memcpy(free_one->offer, body + 4, length - 4);
        }
        return;
    }

    /* The host's answer to this player's knock. */
    if (in[4] == SEAT && p->own == NO_SEAT && in[6] == NO_SEAT && length > 5 && get32(body) == door->id
        && body[4] < OPENRAC_P2P_PEERS && in[5] < OPENRAC_P2P_PEERS && in[5] != body[4]) {
        const int host = in[5];

        p->own = body[4];
        door->giver = host;
        p->revision++;

        if (openrac_p2p_take_offer(p, host, body + 5, length - 5, now)) {
            struct peer* const peer = &p->peers[host];

            /* The way the seat came is one that works. */
            add_place(peer, from);
            set_way(peer, host, from, now);
            peer->heard = now;
        }
    }
}

static void take_packet(openrac_p2p* p, const uint8_t* in, size_t size, struct place from, int64_t now) {
    uint8_t body[OPENRAC_P2P_BODY_MOST], nonce[12];
    struct place seen;

    if (stun_answer(p, in, size, &seen)) {
        if (!p->has_outside || !same(p->outside, seen)) {
            p->outside = seen;
            p->has_outside = 1;
            p->revision++;
        }

        p->stun_next = now + STUN_AGAIN;
        return;
    }
    if (size < HEAD + TAG || size > WIRE_MOST || get32(in) != MAGIC) {
        return;
    }
    /* A knock at a host's door: one of another room is a wrong guess at the code. */
    if (in[4] == KNOCK && p->door != NULL && p->own != NO_SEAT) {
        struct door* const door = p->door;

        if (now - door->wrong_since > WRONG_MS) {
            door->wrong_since = now;
            door->wrong = 0;
        }
        if (door->wrong >= WRONG_MOST) {
            return;
        }
        if (get32(in + 8) != p->room) {
            door->wrong++;
            return;
        }
    }
    if (get32(in + 8) != p->room) {
        return;
    }
    if (in[4] >= KNOCK) {
        take_door(p, in, size, from, now);
        return;
    }
    if (in[6] != p->own || in[5] >= OPENRAC_P2P_PEERS || in[5] == p->own) {
        return;
    }

    const int seat = in[5];
    struct peer* const peer = &p->peers[seat];
    const size_t length = size - HEAD - TAG;
    const uint64_t number = (uint64_t)get32(in + 12) << 32 | get32(in + 16);

    nonce_of(in, nonce);

    if (!peer->known
        || mbedtls_chachapoly_auth_decrypt(
               &peer->open, length, nonce, in, HEAD, in + HEAD + length, in + HEAD, body
           )
               != 0
        || !fresh(peer, number)) {
        return;
    }

    peer->heard = now;

    if (!relayed(from)) {
        peer->direct = now;
    }
    if (peer->has_way && same(peer->way, from)) {
        peer->way_heard = now;
    }

    switch (in[4]) {
    case PROBE:
        if (length == 8) {
            uint8_t answer[14];

            memcpy(answer, body, 8);
            put32(answer + 8, ntohl(from.address));
            put16(answer + 12, from.port);
            send_sealed(p, seat, ANSWER, from, answer, sizeof answer);
            /* He may only be reachable where he came from (a router that gives each place its own port). */
            add_place(peer, from);
        }
        break;
    case ANSWER:
        if (length == 14 && get32(body) == p->token) {
            const int rtt = (int)((uint32_t)now - get32(body + 4));

            if (!peer->has_way || (!same(peer->way, from) && !keeps_way(peer, from, now))) {
                set_way(peer, seat, from, now);
            }

            peer->rtt = peer->rtt < 0 ? rtt : (peer->rtt * 7 + rtt) / 8;
        }
        break;
    case DATA:
        keep(p, seat, body, length);

        /* A peer that moved (a router's new port) is followed. */
        if (peer->has_way && !same(peer->way, from) && !keeps_way(peer, from, now)) {
            set_way(peer, seat, from, now);
        }
        break;
    default:
        break;
    }
}

/* ---- The public part ---- */

openrac_p2p* openrac_p2p_open(uint32_t room, int own, const char* stun, int port) {
    openrac_p2p* p;
    struct sockaddr_in here;
    socklen_t size = sizeof here;

    if ((own < 0 && own != OPENRAC_P2P_NO_SEAT) || own >= OPENRAC_P2P_PEERS || psa_crypto_init() != PSA_SUCCESS) {
        return NULL;
    }

#if defined(OPENRAC_SWITCH2)
    openrac_switch2_net_init();
#elif defined(_WIN32)
    WSADATA wsa;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return NULL;
    }
#endif

    p = calloc(1, sizeof *p);

    if (p != NULL) {
        p->fd = NO_SOCKET;
        p->inbox = calloc(INBOX, sizeof *p->inbox);
    }
    if (p == NULL || p->inbox == NULL) {
        goto broken;
    }

    p->fd = socket(AF_INET, SOCK_DGRAM, 0);
    p->room = room;
    p->own = own < 0 ? (int)NO_SEAT : own;

    if (p->fd == NO_SOCKET) {
        goto broken;
    }

    to_sockaddr((struct place){htonl(INADDR_ANY), (uint16_t)port}, &here);

    if (bind(p->fd, (const struct sockaddr*)&here, sizeof here) != 0 || !nonblocking(p->fd)
        || getsockname(p->fd, (struct sockaddr*)&here, &size) != 0
        || psa_generate_random(p->key, sizeof p->key) != PSA_SUCCESS
        || psa_generate_random(p->stun_id, sizeof p->stun_id) != PSA_SUCCESS
        || psa_generate_random((uint8_t*)&p->token, sizeof p->token) != PSA_SUCCESS) {
        goto broken;
    }

    p->port = ntohs(here.sin_port);
    {
        const int on = 1; /* a joiner's knocks may go to the whole network */

        setsockopt(p->fd, SOL_SOCKET, SO_BROADCAST, (const char*)&on, sizeof on);
    }
    mbedtls_chachapoly_init(&p->seal);
    mbedtls_chachapoly_setkey(&p->seal, p->key);

    for (int i = 0; i < OPENRAC_P2P_PEERS; i++) {
        mbedtls_chachapoly_init(&p->peers[i].open);
        p->peers[i].rtt = -1;
    }

    /* Where the others may find this socket: its LAN address, and this computer for a test. */
    const uint32_t lan = own_address();

    if (lan != 0 && lan != htonl(INADDR_LOOPBACK)) {
        p->locals[p->local_count++] = (struct place){lan, p->port};
    }

    p->locals[p->local_count++] = (struct place){htonl(INADDR_LOOPBACK), p->port};

    if (stun == NULL) {
        stun = OPENRAC_P2P_STUN_DEFAULT;
    }
    if (stun[0] != '\0' && strcmp(stun, "off") != 0) {
        lookup_start(p, stun);
    }

    p->revision = 1;

    return p;

broken:
    if (p != NULL) {
        if (p->fd != NO_SOCKET) {
            close_socket(p->fd);
        }

        free(p->inbox);
        free(p);
    }
#if defined(_WIN32) && !defined(OPENRAC_SWITCH2)
    WSACleanup();
#endif

    return NULL;
}

void openrac_p2p_close(openrac_p2p* p) {
    if (p == NULL) {
        return;
    }
    if (p->lookup != NULL) {
        lookup_drop(p->lookup);
    }

    close_socket(p->fd);
    free(p->bad);
    free(p->opened);
    mbedtls_chachapoly_free(&p->seal);

    if (p->door != NULL) {
        mbedtls_chachapoly_free(&p->door->seal);
        mbedtls_platform_zeroize(p->door, sizeof *p->door);
        free(p->door);
    }

    for (int i = 0; i < OPENRAC_P2P_PEERS; i++) {
        mbedtls_chachapoly_free(&p->peers[i].open);
    }

    mbedtls_platform_zeroize(p->key, sizeof p->key);
    free(p->inbox);
    free(p);
#if defined(_WIN32) && !defined(OPENRAC_SWITCH2)
    WSACleanup();
#endif
}

static void door_tick(openrac_p2p* p, int64_t now) {
    struct door* const door = p->door;

    if (door == NULL) {
        return;
    }
    /* The joiner knocks until he has a seat. */
    if (p->own == NO_SEAT && (door->count > 0 || door->sweep != 0) && now >= door->next) {
        uint8_t body[4 + OPENRAC_P2P_OFFER_MOST];

        put32(body, door->id);

        const size_t size = 4 + openrac_p2p_offer(p, body + 4);

        for (int i = 0; i < door->count; i++) {
            send_door(p, KNOCK, 0, door->places[i], body, size);
        }

        /* A few of the network's addresses each time: all of them in about three seconds. */
        for (int i = 0; door->sweep != 0 && i < SWEEP_EACH; i++) {
            const struct place at = {htonl(door->sweep | (uint32_t)door->sweep_at), door->sweep_port};

            if (!same(at, p->locals[0])) {
                send_door(p, KNOCK, 0, at, body, size);
            }

            door->sweep_at = door->sweep_at % 254 + 1;
        }

        door->next = now + KNOCK_EVERY;
    }
    /* The host opens his router to a joiner's place for a while. */
    if (now < door->open_until && now >= door->open_next) {
        uint8_t nothing[4] = {0};

        send_door(p, OPEN, NO_SEAT, door->open_to, nothing, sizeof nothing);
        door->open_next = now + OPEN_EVERY;
    }
}

void openrac_p2p_tick(openrac_p2p* p, int64_t now) {
    uint8_t in[OPENRAC_RELAY_HEAD + WIRE_MOST + 1];

    p->clock = now;
    send_held(p);

    /* The relay keeps this socket's place (and the host's tag) only while it hears from it. */
    if (p->has_relay && now >= p->relay_next) {
        uint8_t here[OPENRAC_RELAY_HEAD];

        put32(here, OPENRAC_RELAY_MAGIC);
        put32(here + 4, p->room);
        put16(here + 10, 0);

        for (int tag = 0; tag < 1 + p->relay_host; tag++) {
            put16(here + 8, tag == 0 ? p->relay_tag : openrac_relay_host_tag(p->room));
            send_now(p, p->relay, here, sizeof here);
        }

        p->relay_next = now + RELAY_AGAIN_MS;
    }

    for (int reads = 0; reads < 256; reads++) {
        struct sockaddr_in from;
        socklen_t size = sizeof from;
        const int n = (int)recvfrom(p->fd, (char*)in, sizeof in, 0, (struct sockaddr*)&from, &size);

        if (n < 0 && !nothing_more()) {
            continue; /* an error of an earlier send: the next packet may be good */
        }
        if (n <= 0) {
            break;
        }
        int let_in = p->opened == NULL;

        for (int i = 0; i < p->opened_count && !let_in && !p->strict; i++) {
            let_in = p->opened[i].address == from.sin_addr.s_addr && p->opened[i].port == ntohs(from.sin_port);
        }
        if (p->strict && p->has_relay) {
            let_in = from.sin_addr.s_addr == p->relay.address && ntohs(from.sin_port) == p->relay.port;
        }

        /* From the relay, for this socket: the packet inside, from the place of its sender's tag. */
        if (let_in && p->has_relay && from.sin_addr.s_addr == p->relay.address
            && ntohs(from.sin_port) == p->relay.port) {
            const uint16_t to = (uint16_t)get16(in + 10);

            if (n > (int)OPENRAC_RELAY_HEAD && get32(in) == OPENRAC_RELAY_MAGIC && get32(in + 4) == p->room
                && (to == p->relay_tag || (p->relay_host && to == openrac_relay_host_tag(p->room)))
                && (size_t)n - OPENRAC_RELAY_HEAD <= WIRE_MOST) {
                take_packet(
                    p, in + OPENRAC_RELAY_HEAD, (size_t)n - OPENRAC_RELAY_HEAD,
                    relayed_place((uint16_t)get16(in + 8)), now
                );
            }
            continue;
        }
        if (let_in && from.sin_family == AF_INET && (size_t)n <= WIRE_MOST) {
            take_packet(
                p, in, (size_t)n, (struct place){from.sin_addr.s_addr, ntohs(from.sin_port)}, now
            );
        }
    }

    /* The STUN servers, once their names are known. */
    if (p->lookup != NULL && atomic_load(&p->lookup->done)) {
        p->stun_count = p->lookup->count;
        memcpy(p->stun, p->lookup->found, sizeof p->stun);
        lookup_drop(p->lookup);
        p->lookup = NULL;
        p->stun_ready = p->stun_count > 0;
        p->stun_since = now;
        p->stun_next = now;
    }
    if (p->stun_ready && now >= p->stun_next) {
        stun_ask(p);
        p->stun_next =
            now + (p->has_outside || now - p->stun_since > STUN_GIVE_UP ? STUN_AGAIN : STUN_EVERY);
    }

    door_tick(p, now);

    for (int seat = 0; seat < OPENRAC_P2P_PEERS; seat++) {
        struct peer* const peer = &p->peers[seat];

        if (!peer->known || seat == p->own) {
            continue;
        }
        if (peer->has_way && now - peer->heard >= SILENT_MS) {
            /* The way fell silent: every place is tried again, quickly. */
            peer->has_way = 0;
            peer->offered = now;
            peer->next_probe = now;
        }
        if (now >= peer->next_probe) {
            probe(p, seat, peer, now);
            peer->next_probe = now + probe_every(peer, now);
        }
    }
}

void openrac_p2p_wait(openrac_p2p* p, int ms) {
#ifdef _WIN32
    WSAPOLLFD ready = {p->fd, POLLRDNORM, 0};
    WSAPoll(&ready, 1, ms);
#else
    struct pollfd ready = {p->fd, POLLIN, 0};
    poll(&ready, 1, ms);
#endif
}

uint32_t openrac_p2p_revision(const openrac_p2p* p) {
    return p->revision;
}

size_t openrac_p2p_offer(const openrac_p2p* p, uint8_t out[OPENRAC_P2P_OFFER_MOST]) {
    struct place places[OFFER_PLACES];
    int count = 0;

    if (p->has_outside) {
        places[count++] = p->outside;
    }

    if (p->has_relay) {
        places[count++] = relayed_place(p->relay_tag);
    }

    for (int i = 0; i < p->local_count && count < OFFER_PLACES; i++) {
        places[count++] = p->locals[i];
    }

    out[0] = VERSION;
    out[1] = (uint8_t)p->own;
    put32(out + 2, p->room);
    put32(out + 6, p->revision);
    memcpy(out + 10, p->key, KEY);
    out[OFFER_HEAD - 1] = (uint8_t)count;

    for (int i = 0; i < count; i++) {
        uint8_t* const at = out + OFFER_HEAD + i * PLACE_BYTES;

        put32(at, ntohl(places[i].address));
        put16(at + 4, places[i].port);
    }

    return OFFER_HEAD + (size_t)count * PLACE_BYTES;
}

int openrac_p2p_take_offer(
    openrac_p2p* p, int seat, const uint8_t* offer, size_t size, int64_t now
) {
    if (seat < 0 || seat >= OPENRAC_P2P_PEERS || seat == p->own || size < OFFER_HEAD
        || offer[0] != VERSION || offer[1] != seat || get32(offer + 2) != p->room
        || offer[OFFER_HEAD - 1] > OFFER_PLACES
        || size != OFFER_HEAD + offer[OFFER_HEAD - 1] * PLACE_BYTES) {
        return 0;
    }

    struct peer* const peer = &p->peers[seat];
    const uint32_t revision = get32(offer + 6);
    const int same_key = peer->known && memcmp(peer->key, offer + 10, KEY) == 0;

    if (same_key && revision <= peer->revision) {
        return 1; /* this offer, or an older one that came late */
    }
    /* A new key is a new player in the seat, or the same who started again: his numbers start over. */
    if (!same_key) {
        memcpy(peer->key, offer + 10, KEY);
        mbedtls_chachapoly_setkey(&peer->open, peer->key);
        peer->high = peer->seen = 0;
        peer->has_way = 0;
    }

    peer->known = 1;
    peer->revision = revision;
    peer->count = 0;

    for (int i = 0; i < offer[OFFER_HEAD - 1]; i++) {
        const uint8_t* const at = offer + OFFER_HEAD + i * PLACE_BYTES;

        add_place(peer, (struct place){htonl(get32(at)), (uint16_t)get16(at + 4)});
    }

    if (peer->has_way) {
        add_place(peer, peer->way);
    }

    peer->offered = now;
    peer->next_probe = now;

    return 1;
}

void openrac_p2p_forget(openrac_p2p* p, int seat) {
    if (seat >= 0 && seat < OPENRAC_P2P_PEERS && seat != p->own) {
        struct peer* const peer = &p->peers[seat];

        mbedtls_chachapoly_free(&peer->open);
        mbedtls_platform_zeroize(peer, sizeof *peer);
        mbedtls_chachapoly_init(&peer->open);
        peer->rtt = -1;

        for (int i = 0; p->door != NULL && i < KNOCKS; i++) {
            if (p->door->knocks[i].seat == seat) {
                memset(&p->door->knocks[i], 0, sizeof p->door->knocks[i]);
            }
        }
    }
}

int openrac_p2p_direct(const openrac_p2p* p, int seat, int64_t now) {
    return p != NULL && seat >= 0 && seat < OPENRAC_P2P_PEERS && seat != p->own
           && way_works(&p->peers[seat], now);
}

int openrac_p2p_heard_ms(const openrac_p2p* p, int seat, int64_t now) {
    if (p == NULL || seat < 0 || seat >= OPENRAC_P2P_PEERS || !p->peers[seat].known
        || p->peers[seat].heard == 0) {
        return -1;
    }

    return now - p->peers[seat].heard > 0x7FFFFFFF ? 0x7FFFFFFF : (int)(now - p->peers[seat].heard);
}

int openrac_p2p_rtt(const openrac_p2p* p, int seat) {
    return seat >= 0 && seat < OPENRAC_P2P_PEERS ? p->peers[seat].rtt : -1;
}

int openrac_p2p_send(openrac_p2p* p, int seat, const uint8_t* body, size_t size, int64_t now) {
    if (!openrac_p2p_direct(p, seat, now) || size > OPENRAC_P2P_BODY_MOST) {
        return 0;
    }

    p->clock = now;

    send_sealed(p, seat, DATA, p->peers[seat].way, body, size);

    return 1;
}

int openrac_p2p_pending(const openrac_p2p* p) {
    return p != NULL ? (int)p->count : 0;
}

size_t openrac_p2p_receive(openrac_p2p* p, int* seat, uint8_t* out, size_t room) {
    while (p->count > 0) {
        const struct message* const m = &p->inbox[p->first];

        p->first = (p->first + 1) % INBOX;
        p->count--;

        if (m->size <= room && p->peers[m->seat].known) {
            *seat = m->seat;
            memcpy(out, m->bytes, m->size);
            return m->size;
        }
    }

    return 0;
}

void openrac_p2p_outside(const openrac_p2p* p, char out[24]) {
    out[0] = '\0';

    if (p->has_outside) {
        const uint32_t a = ntohl(p->outside.address);

        snprintf(
            out, 24, "%u.%u.%u.%u:%u", a >> 24, (a >> 16) & 255, (a >> 8) & 255, a & 255,
            p->outside.port
        );
    }
}

int openrac_p2p_port(const openrac_p2p* p) {
    return p->port;
}

/* ---- Joining by a code ---- */

static void door_key(const uint8_t* secret, size_t size, const char* what, uint8_t out[32]) {
    mbedtls_sha256_context hash;

    mbedtls_sha256_init(&hash);
    mbedtls_sha256_starts(&hash, 0);
    mbedtls_sha256_update(&hash, (const unsigned char*)what, strlen(what));
    mbedtls_sha256_update(&hash, secret, size);
    mbedtls_sha256_finish(&hash, out);
    mbedtls_sha256_free(&hash);
}

uint32_t openrac_p2p_door_room(const uint8_t* secret, size_t size) {
    uint8_t made[32];

    door_key(secret, size, "openrac p2p room", made);

    return get32(made) | 1u;
}

void openrac_p2p_door(openrac_p2p* p, const uint8_t* secret, size_t size) {
    uint8_t key[32];

    if (p == NULL || (p->door == NULL && (p->door = calloc(1, sizeof *p->door)) == NULL)) {
        return;
    }

    mbedtls_chachapoly_free(&p->door->seal);
    mbedtls_chachapoly_init(&p->door->seal);
    door_key(secret, size, "openrac p2p door", key);
    mbedtls_chachapoly_setkey(&p->door->seal, key);
    mbedtls_platform_zeroize(key, sizeof key);

    psa_generate_random((uint8_t*)&p->door->number, sizeof p->door->number);
    p->door->number >>= 1; /* far from the end */

    do {
        psa_generate_random((uint8_t*)&p->door->id, sizeof p->door->id);
    } while (p->door->id == 0);
}

void openrac_p2p_knock(openrac_p2p* p, uint32_t address, uint16_t port) {
    if (p == NULL || p->door == NULL || p->door->count == KNOCK_PLACES || address == 0 || port == 0) {
        return;
    }

    p->door->places[p->door->count++] = (struct place){address, port};
}

void openrac_p2p_knock_network(openrac_p2p* p, uint32_t lan, uint16_t port) {
    if (p == NULL || p->door == NULL || lan == 0 || port == 0) {
        return;
    }

    p->door->sweep = ntohl(lan) & 0xFFFFFF00u;
    p->door->sweep_at = 1;
    p->door->sweep_port = port;
}

int openrac_p2p_seat(const openrac_p2p* p) {
    return p == NULL || p->own == NO_SEAT ? OPENRAC_P2P_NO_SEAT : p->own;
}

int openrac_p2p_use_relay(openrac_p2p* p, const char* name) {
    char host[256];
    const char* colon;
    int port = OPENRAC_RELAY_PORT;
    struct addrinfo hints, *found = NULL;

    if (p == NULL || name == NULL || name[0] == '\0' || strlen(name) >= sizeof host) {
        return 0;
    }

    colon = strrchr(name, ':');
    snprintf(host, sizeof host, "%.*s", colon != NULL ? (int)(colon - name) : (int)strlen(name), name);

    if (colon != NULL) {
        port = atoi(colon + 1);
    }
    if (port <= 0 || port > 65535) {
        return 0;
    }

    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;

    if (getaddrinfo(host, NULL, &hints, &found) != 0 || found == NULL) {
        return 0;
    }

    p->relay.address = ((const struct sockaddr_in*)found->ai_addr)->sin_addr.s_addr;
    p->relay.port = (uint16_t)port;
    freeaddrinfo(found);

    /* A tag of its own, other than the host's: the host takes his when he opens or takes over. */
    do {
        psa_generate_random((uint8_t*)&p->relay_tag, sizeof p->relay_tag);
    } while (p->relay_tag == 0 || p->relay_tag == openrac_relay_host_tag(p->room));

    p->has_relay = 1;
    p->relay_host = p->own == 0;
    p->relay_next = 0;
    p->revision++; /* the offer names the relay's place now */
    return 1;
}

void openrac_p2p_relay_host(openrac_p2p* p, int on) {
    if (p != NULL && p->has_relay) {
        p->relay_host = on != 0;
        p->relay_next = 0;
    }
}

void openrac_p2p_knock_relay(openrac_p2p* p) {
    if (p != NULL && p->has_relay) {
        const struct place host = relayed_place(openrac_relay_host_tag(p->room));

        openrac_p2p_knock(p, host.address, host.port);
    }
}

int openrac_p2p_relayed(const openrac_p2p* p, int seat) {
    return p != NULL && seat >= 0 && seat < OPENRAC_P2P_PEERS && p->peers[seat].has_way
           && relayed(p->peers[seat].way);
}

int openrac_p2p_seat_giver(const openrac_p2p* p) {
    return p == NULL || p->door == NULL || p->own == NO_SEAT ? OPENRAC_P2P_NO_SEAT : p->door->giver;
}

uint32_t openrac_p2p_knocked(const openrac_p2p* p) {
    for (int i = 0; p != NULL && p->door != NULL && i < KNOCKS; i++) {
        if (p->door->knocks[i].id != 0 && p->door->knocks[i].seat < 0) {
            return p->door->knocks[i].id;
        }
    }

    return 0;
}

int openrac_p2p_admit(openrac_p2p* p, uint32_t knock, int seat, int64_t now) {
    for (int i = 0; p != NULL && p->door != NULL && knock != 0 && i < KNOCKS; i++) {
        struct knock* const k = &p->door->knocks[i];

        if (k->id != knock || k->seat >= 0) {
            continue;
        }
        if (seat < 0 || seat >= OPENRAC_P2P_PEERS || seat == p->own || k->size < 2) {
            memset(k, 0, sizeof *k); /* refused: a new knock may come again */
            return 0;
        }

        /* His offer names no seat yet: it is the seat given now. */
        k->offer[1] = (uint8_t)seat;

        if (!openrac_p2p_take_offer(p, seat, k->offer, k->size, now)) {
            memset(k, 0, sizeof *k);
            return 0;
        }

        struct peer* const peer = &p->peers[seat];

        add_place(peer, k->from);
        set_way(peer, seat, k->from, now);
        peer->heard = now;
        k->seat = seat;
        send_seat(p, k);
        return 1;
    }

    return 0;
}

void openrac_p2p_knock_back(openrac_p2p* p, uint32_t address, uint16_t port, int64_t now) {
    if (p == NULL || p->door == NULL || address == 0 || port == 0) {
        return;
    }

    p->door->open_to = (struct place){address, port};
    p->door->open_until = now + OPEN_MS;
    p->door->open_next = now;
}

int openrac_p2p_outside_place(const openrac_p2p* p, uint32_t* address, uint16_t* port) {
    if (p == NULL || !p->has_outside) {
        return 0;
    }

    *address = p->outside.address;
    *port = p->outside.port;
    return 1;
}

uint32_t openrac_p2p_lan(const openrac_p2p* p) {
    return p != NULL && p->local_count > 1 ? p->locals[0].address : 0;
}

int openrac_p2p_random(void* out, size_t size) {
    return psa_crypto_init() == PSA_SUCCESS && psa_generate_random((uint8_t*)out, size) == PSA_SUCCESS;
}
