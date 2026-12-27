/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Direct links between players (openrac/net_p2p.h) on this computer's loopback: two find each other
 * from their offers and talk both ways; a STUN server here (written in the test) tells one its outside
 * address; a wrong key, room or seat gets nowhere; and a player who goes silent is let go. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET socket_t;
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int socket_t;
#endif

#include "openrac/net_code.h"
#include "openrac/net_p2p.h"
#include "openrac/net_relay.h"

#define CHECK(x) ((x) ? (void)0 : (printf("%s:%d: %s\n", __FILE__, __LINE__, #x), exit(1)))

static int64_t now_ms(void) {
#ifdef _WIN32
    return (int64_t)GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

static void nap(void) {
#ifdef _WIN32
    Sleep(1);
#else
    nanosleep(&(struct timespec){.tv_nsec = 1000000}, NULL);
#endif
}

static void swap_offers(openrac_p2p* a, int seat_a, openrac_p2p* b, int seat_b) {
    uint8_t offer[OPENRAC_P2P_OFFER_MOST];
    size_t size;

    size = openrac_p2p_offer(a, offer);
    CHECK(openrac_p2p_take_offer(b, seat_a, offer, size, now_ms()));
    size = openrac_p2p_offer(b, offer);
    CHECK(openrac_p2p_take_offer(a, seat_b, offer, size, now_ms()));
}

static openrac_relay* s_relay; /* ticked with the players while a test has one */

/* Ticks both until `done` holds or `ms` went by; returns whether it held. */
static int run(openrac_p2p* a, openrac_p2p* b, int ms, int (*done)(openrac_p2p*, openrac_p2p*)) {
    const int64_t until = now_ms() + ms;

    while (now_ms() < until) {
        if (s_relay != NULL) {
            openrac_relay_tick(s_relay, now_ms());
        }
        if (a != NULL) {
            openrac_p2p_tick(a, now_ms());
        }
        if (b != NULL) {
            openrac_p2p_tick(b, now_ms());
        }
        if (done != NULL && done(a, b)) {
            return 1;
        }

        nap();
    }

    return done == NULL;
}

static int both_direct(openrac_p2p* a, openrac_p2p* b) {
    return openrac_p2p_direct(a, 1, now_ms()) && openrac_p2p_direct(b, 0, now_ms());
}

static int a_lost_b(openrac_p2p* a, openrac_p2p* b) {
    (void)b;
    return !openrac_p2p_direct(a, 1, now_ms());
}

static void talk(void) {
    openrac_p2p* a = openrac_p2p_open(77, 0, "off", 0);
    openrac_p2p* b = openrac_p2p_open(77, 1, "off", 0);
    uint8_t got[OPENRAC_P2P_BODY_MOST];
    int seat = -1;

    CHECK(a != NULL && b != NULL);
    CHECK(openrac_p2p_port(a) != openrac_p2p_port(b));
    CHECK(!openrac_p2p_direct(a, 1, now_ms()));
    CHECK(!openrac_p2p_send(a, 1, (const uint8_t*)"x", 1, now_ms()));

    /* A third whose program is gone: A's probes to his closed port come back as errors, which must not
     * stop A from reading B. */
    openrac_p2p* gone = openrac_p2p_open(77, 2, "off", 0);
    uint8_t offer[OPENRAC_P2P_OFFER_MOST];

    CHECK(gone != NULL);
    CHECK(openrac_p2p_take_offer(a, 2, offer, openrac_p2p_offer(gone, offer), now_ms()));
    openrac_p2p_close(gone);

    swap_offers(a, 0, b, 1);
    CHECK(run(a, b, 2000, both_direct));
    CHECK(openrac_p2p_rtt(a, 1) >= 0 && openrac_p2p_rtt(a, 1) < 500);
    CHECK(!openrac_p2p_direct(a, 2, now_ms()));

    /* Both ways, in order on loopback, and nothing else in between. */
    for (int i = 0; i < 40; i++) {
        uint8_t body[300];

        memset(body, i, sizeof body);
        CHECK(openrac_p2p_send(a, 1, body, 100 + (size_t)i, now_ms()));
        CHECK(openrac_p2p_send(b, 0, body, 7, now_ms()));
    }

    run(a, b, 50, NULL);

    for (int i = 0; i < 40; i++) {
        CHECK(openrac_p2p_receive(b, &seat, got, sizeof got) == 100 + (size_t)i);
        CHECK(seat == 0 && got[0] == i && got[99 + i] == i);
        CHECK(openrac_p2p_receive(a, &seat, got, sizeof got) == 7);
        CHECK(seat == 1 && got[6] == i);
    }

    CHECK(openrac_p2p_receive(b, &seat, got, sizeof got) == 0);

    /* The same offer again changes nothing. */
    swap_offers(a, 0, b, 1);
    CHECK(both_direct(a, b));

    /* B goes away: A lets him go, and has no way to him. */
    openrac_p2p_close(b);
    CHECK(run(a, NULL, 3500, a_lost_b));
    CHECK(!openrac_p2p_send(a, 1, got, 4, now_ms()));

    /* B comes back as a new program in the same seat: a new key, and they meet again. */
    b = openrac_p2p_open(77, 1, "off", 0);
    CHECK(b != NULL);
    swap_offers(a, 0, b, 1);
    CHECK(run(a, b, 2000, both_direct));

    /* Forgotten, B's messages are not taken any more. */
    openrac_p2p_forget(a, 1);
    CHECK(!openrac_p2p_direct(a, 1, now_ms()));
    openrac_p2p_send(b, 0, got, 4, now_ms());
    run(a, b, 50, NULL);
    CHECK(openrac_p2p_receive(a, &seat, got, sizeof got) == 0);

    openrac_p2p_close(a);
    openrac_p2p_close(b);
}

/* A bad network: a fifth of the datagrams lost, 40 to 60 ms late, so some overtake others. They still
 * meet, keep their way, and about four of every five messages come, each whole and once. */
static void bad_network(void) {
    openrac_p2p* a = openrac_p2p_open(78, 0, "off", 0);
    openrac_p2p* b = openrac_p2p_open(78, 1, "off", 0);
    uint8_t got[OPENRAC_P2P_BODY_MOST];
    int seat = -1, seen[200] = {0}, came = 0;

    CHECK(a != NULL && b != NULL);
    openrac_p2p_impair(a, 200, 40, 20);
    openrac_p2p_impair(b, 200, 40, 20);
    swap_offers(a, 0, b, 1);
    CHECK(run(a, b, 4000, both_direct));
    CHECK(openrac_p2p_rtt(a, 1) >= 80);

    /* Taken as they come, as a game does each frame. */
    for (int i = 0; i < 300; i++) {
        uint8_t body[64];
        size_t size;

        memset(body, i, sizeof body);
        if (i < 200) {
            openrac_p2p_send(a, 1, body, sizeof body, now_ms());
        }
        run(a, b, 2, NULL);

        while ((size = openrac_p2p_receive(b, &seat, got, sizeof got)) != 0) {
            CHECK(size == 64 && seat == 0 && got[0] == got[63] && !seen[got[0]]);
            seen[got[0]] = 1;
            came++;
        }
    }

    printf("bad network: %d of 200\n", came);
    CHECK(came > 130 && came < 195);
    CHECK(openrac_p2p_direct(a, 1, now_ms()) && openrac_p2p_direct(b, 0, now_ms()));

    /* Nothing more of it: all come. */
    openrac_p2p_impair(a, 0, 0, 0);
    run(a, b, 100, NULL);
    while (openrac_p2p_receive(b, &seat, got, sizeof got) != 0) {
    }
    for (int i = 0; i < 50; i++) {
        openrac_p2p_send(a, 1, got, 10, now_ms());
    }
    run(a, b, 100, NULL);
    for (came = 0; openrac_p2p_receive(b, &seat, got, sizeof got) != 0; came++) {
    }
    CHECK(came == 50);

    openrac_p2p_close(a);
    openrac_p2p_close(b);
}

static void strangers(void) {
    openrac_p2p* a = openrac_p2p_open(5, 0, "off", 0);
    openrac_p2p* b = openrac_p2p_open(5, 1, "off", 0);
    openrac_p2p* c = openrac_p2p_open(6, 1, "off", 0);
    uint8_t offer[OPENRAC_P2P_OFFER_MOST];
    size_t size;

    CHECK(a != NULL && b != NULL && c != NULL);

    /* An offer of another room, of another seat than the one it came from, or cut short. */
    size = openrac_p2p_offer(c, offer);
    CHECK(!openrac_p2p_take_offer(a, 1, offer, size, now_ms()));
    size = openrac_p2p_offer(b, offer);
    CHECK(!openrac_p2p_take_offer(a, 2, offer, size, now_ms()));
    CHECK(!openrac_p2p_take_offer(a, 1, offer, size - 1, now_ms()));
    CHECK(!openrac_p2p_take_offer(a, 0, offer, size, now_ms()));

    /* B's key as A has it is wrong: neither hears the other. */
    CHECK(openrac_p2p_take_offer(a, 1, offer, size, now_ms()));
    size = openrac_p2p_offer(a, offer);
    offer[20] ^= 0x40;
    CHECK(openrac_p2p_take_offer(b, 0, offer, size, now_ms()));
    run(a, b, 600, NULL);
    CHECK(!openrac_p2p_direct(a, 1, now_ms()));
    CHECK(!openrac_p2p_direct(b, 0, now_ms()));

    openrac_p2p_close(a);
    openrac_p2p_close(b);
    openrac_p2p_close(c);
}

/* A STUN server of the test's, which says every asker is at 203.0.113.7:4242. */
static void outside(void) {
    const socket_t server = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in at = {0};
    socklen_t size = sizeof at;
    char name[64], seen[24];
    int answered = 0;

    at.sin_family = AF_INET;
    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(server, (struct sockaddr*)&at, sizeof at) == 0);
    CHECK(getsockname(server, (struct sockaddr*)&at, &size) == 0);
#ifdef _WIN32
    u_long on = 1;
    ioctlsocket(server, FIONBIO, &on);
#else
    fcntl(server, F_SETFL, O_NONBLOCK);
#endif
    snprintf(name, sizeof name, "127.0.0.1:%u", ntohs(at.sin_port));

    openrac_p2p* p = openrac_p2p_open(9, 0, name, 0);
    uint8_t before[OPENRAC_P2P_OFFER_MOST], after[OPENRAC_P2P_OFFER_MOST];

    CHECK(p != NULL);

    const uint32_t revision = openrac_p2p_revision(p);
    const size_t before_size = openrac_p2p_offer(p, before);
    const int64_t until = now_ms() + 3000;

    openrac_p2p_outside(p, seen);
    CHECK(seen[0] == '\0');

    while (now_ms() < until && openrac_p2p_revision(p) == revision) {
        uint8_t in[600];
        struct sockaddr_in from;
        socklen_t length = sizeof from;
        const int n = (int)recvfrom(server, (char*)in, sizeof in, 0, (struct sockaddr*)&from, &length);

        openrac_p2p_tick(p, now_ms());

        if (n == 20 && in[0] == 0 && in[1] == 1) {
            /* A binding success with XOR-MAPPED-ADDRESS, and an unknown attribute before it. */
            uint8_t out[20 + 8 + 12] = {0x01, 0x01, 0x00, 20};
            const uint32_t address = 0xCB007107u ^ 0x2112A442u;
            const uint16_t port = (uint16_t)(4242 ^ 0x2112);

            memcpy(out + 4, in + 4, 16);
            memcpy(out + 20, (const uint8_t[]){0x80, 0x22, 0x00, 0x03, 'a', 'b', 'c', 0}, 8);
            memcpy(
                out + 28,
                (const uint8_t[]){0x00, 0x20, 0x00, 0x08, 0x00, 0x01, (uint8_t)(port >> 8),
                                  (uint8_t)port, (uint8_t)(address >> 24), (uint8_t)(address >> 16),
                                  (uint8_t)(address >> 8), (uint8_t)address},
                12
            );
            sendto(server, (const char*)out, sizeof out, 0, (struct sockaddr*)&from, length);
            answered++;
        }

        nap();
    }

    CHECK(answered > 0);
    CHECK(openrac_p2p_revision(p) != revision);
    openrac_p2p_outside(p, seen);
    CHECK(strcmp(seen, "203.0.113.7:4242") == 0);
    CHECK(openrac_p2p_offer(p, after) == before_size + 6);

    openrac_p2p_close(p);
#ifdef _WIN32
    closesocket(server);
#else
    close(server);
#endif
}

static int seated(openrac_p2p* a, openrac_p2p* b) {
    (void)a;
    return openrac_p2p_seat(b) != OPENRAC_P2P_NO_SEAT && openrac_p2p_direct(b, 0, now_ms());
}

static int knocked(openrac_p2p* a, openrac_p2p* b) {
    (void)b;
    return openrac_p2p_knocked(a) != 0;
}

/* Joining by a code: a joiner with the code's secret knocks, the host seats him, and they talk; one
 * with another secret is never heard. */
static void door(void) {
    static const uint8_t secret[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    static const uint8_t wrong[8] = {1, 2, 3, 4, 5, 6, 7, 9};
    const uint32_t room = openrac_p2p_door_room(secret, sizeof secret);
    openrac_p2p* host = openrac_p2p_open(room, 0, "off", 0);
    openrac_p2p* joiner = openrac_p2p_open(room, OPENRAC_P2P_NO_SEAT, "off", 0);
    openrac_p2p* stranger = openrac_p2p_open(room, OPENRAC_P2P_NO_SEAT, "off", 0);
    uint8_t got[OPENRAC_P2P_BODY_MOST];
    int seat = -1;

    CHECK(room != openrac_p2p_door_room(wrong, sizeof wrong));
    CHECK(host != NULL && joiner != NULL && stranger != NULL);
    CHECK(openrac_p2p_seat(joiner) == OPENRAC_P2P_NO_SEAT);
    openrac_p2p_door(host, secret, sizeof secret);
    openrac_p2p_door(joiner, secret, sizeof secret);
    openrac_p2p_door(stranger, wrong, sizeof wrong);

    /* The stranger knocks with the wrong key: the host hears nothing it can open. */
    openrac_p2p_knock(stranger, htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(host));
    CHECK(!run(host, stranger, 600, knocked));

    openrac_p2p_knock(joiner, htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(host));
    CHECK(run(host, joiner, 2000, knocked));

    const uint32_t knock = openrac_p2p_knocked(host);

    CHECK(openrac_p2p_admit(host, knock, 2, now_ms()));
    CHECK(openrac_p2p_knocked(host) == 0);
    CHECK(!openrac_p2p_admit(host, knock, 3, now_ms())); /* seated once */
    CHECK(run(host, joiner, 2000, seated));
    CHECK(openrac_p2p_seat(joiner) == 2);
    CHECK(run(host, joiner, 2000, NULL));
    CHECK(openrac_p2p_direct(host, 2, now_ms()));
    CHECK(openrac_p2p_seat(stranger) == OPENRAC_P2P_NO_SEAT);

    CHECK(openrac_p2p_send(joiner, 0, (const uint8_t*)"hello", 5, now_ms()));
    CHECK(openrac_p2p_send(host, 2, (const uint8_t*)"back", 4, now_ms()));
    run(host, joiner, 100, NULL);
    CHECK(openrac_p2p_receive(host, &seat, got, sizeof got) == 5 && seat == 2 && memcmp(got, "hello", 5) == 0);
    CHECK(openrac_p2p_receive(joiner, &seat, got, sizeof got) == 4 && seat == 0 && memcmp(got, "back", 4) == 0);

    /* The seat once freed is given again. */
    openrac_p2p_forget(host, 2);
    CHECK(!openrac_p2p_direct(host, 2, now_ms()));

    openrac_p2p_close(stranger);
    openrac_p2p_close(joiner);
    openrac_p2p_close(host);
    puts("door: a code's joiner was seated and talked; a wrong code got nowhere");
}

/* A host that hears no broadcast is found by knocking at each address of the network in turn. */
static void sweep(void) {
    static const uint8_t secret[5] = {9, 9, 8, 8, 7};
    const uint32_t room = openrac_p2p_door_room(secret, sizeof secret);
    openrac_p2p* host = openrac_p2p_open(room, 0, "off", 0);
    openrac_p2p* joiner = openrac_p2p_open(room, OPENRAC_P2P_NO_SEAT, "off", 0);

    CHECK(host != NULL && joiner != NULL);
    openrac_p2p_door(host, secret, sizeof secret);
    openrac_p2p_door(joiner, secret, sizeof secret);
    openrac_p2p_knock_network(joiner, htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(host));
    CHECK(run(host, joiner, 4000, knocked));

    openrac_p2p_close(joiner);
    openrac_p2p_close(host);
    puts("sweep: knocking at the network's addresses in turn found the host");
}

/* Both behind routers that let in only who they sent to: the joiner's knocks are stopped at the host's,
 * until the host, given the joiner's reply code, sends there first. Then the seat comes and both talk. */
static void routers(void) {
    static const uint8_t secret[8] = {8, 7, 6, 5, 4, 3, 2, 1};
    const uint32_t room = openrac_p2p_door_room(secret, sizeof secret);
    openrac_p2p* host = openrac_p2p_open(room, 0, "off", 0);
    openrac_p2p* joiner = openrac_p2p_open(room, OPENRAC_P2P_NO_SEAT, "off", 0);
    uint8_t got[OPENRAC_P2P_BODY_MOST];
    int seat = -1;

    CHECK(host != NULL && joiner != NULL);
    openrac_p2p_door(host, secret, sizeof secret);
    openrac_p2p_door(joiner, secret, sizeof secret);
    openrac_p2p_behind_router(host, 1);
    openrac_p2p_behind_router(joiner, 1);

    openrac_p2p_knock(joiner, htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(host));
    CHECK(!run(host, joiner, 1500, knocked));

    /* The reply code names the joiner's place: the host's router opens for it. */
    openrac_p2p_knock_back(host, htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(joiner), now_ms());
    CHECK(run(host, joiner, 3000, knocked));
    CHECK(openrac_p2p_admit(host, openrac_p2p_knocked(host), 1, now_ms()));
    CHECK(run(host, joiner, 3000, seated));
    CHECK(openrac_p2p_seat(joiner) == 1 && openrac_p2p_seat_giver(joiner) == 0);
    CHECK(run(host, joiner, 2000, NULL));
    CHECK(openrac_p2p_direct(host, 1, now_ms()));

    CHECK(openrac_p2p_send(joiner, 0, (const uint8_t*)"through", 7, now_ms()));
    CHECK(openrac_p2p_send(host, 1, (const uint8_t*)"both", 4, now_ms()));
    run(host, joiner, 100, NULL);
    CHECK(openrac_p2p_receive(host, &seat, got, sizeof got) == 7 && seat == 1);
    CHECK(openrac_p2p_receive(joiner, &seat, got, sizeof got) == 4 && seat == 0);

    openrac_p2p_close(joiner);
    openrac_p2p_close(host);
    puts("routers: knocks were stopped until the reply code opened the host's router; then both talked");
}

static int seated_relayed(openrac_p2p* a, openrac_p2p* b) {
    return seated(a, b) && openrac_p2p_relayed(b, 0) && openrac_p2p_direct(a, 1, now_ms());
}

/* A relay, with no reply code given. Behind strict routers the knock and the talk go through it. Behind
 * port-restricted ones it lets the two learn each other's places, and their probes open a direct way.
 * Without routers the direct way is the one kept. */
static void relay(void) {
    static const uint8_t secret[8] = {5, 5, 5, 5, 1, 2, 3, 4};
    const uint32_t room = openrac_p2p_door_room(secret, sizeof secret);
    char name[32];
    uint8_t got[OPENRAC_P2P_BODY_MOST];
    int seat = -1;

    s_relay = openrac_relay_open(0);
    CHECK(s_relay != NULL);
    snprintf(name, sizeof name, "127.0.0.1:%d", openrac_relay_port(s_relay));

    for (int routers = 2; routers >= 0; routers--) {
        openrac_p2p* host = openrac_p2p_open(room, 0, "off", 0);
        openrac_p2p* joiner = openrac_p2p_open(room, OPENRAC_P2P_NO_SEAT, "off", 0);

        CHECK(host != NULL && joiner != NULL);
        CHECK(openrac_p2p_use_relay(host, name) && openrac_p2p_use_relay(joiner, name));
        openrac_p2p_door(host, secret, sizeof secret);
        openrac_p2p_door(joiner, secret, sizeof secret);
        openrac_p2p_behind_router(host, routers);
        openrac_p2p_behind_router(joiner, routers);
        run(host, joiner, 200, NULL); /* the host's place at the relay */

        openrac_p2p_knock(joiner, htonl(INADDR_LOOPBACK), (uint16_t)openrac_p2p_port(host));
        openrac_p2p_knock_relay(joiner);
        CHECK(run(host, joiner, 3000, knocked));
        CHECK(openrac_p2p_admit(host, openrac_p2p_knocked(host), 1, now_ms()));

        if (routers == 2) {
            CHECK(run(host, joiner, 3000, seated_relayed));
            CHECK(run(host, joiner, 1500, NULL));
            CHECK(openrac_p2p_relayed(joiner, 0) && openrac_p2p_relayed(host, 1));
        } else {
            CHECK(run(host, joiner, 3000, seated));
            CHECK(run(host, joiner, 2500, NULL));
            CHECK(!openrac_p2p_relayed(joiner, 0) && !openrac_p2p_relayed(host, 1));
        }

        CHECK(openrac_p2p_direct(host, 1, now_ms()) && openrac_p2p_direct(joiner, 0, now_ms()));
        CHECK(openrac_p2p_send(joiner, 0, (const uint8_t*)"relayed", 7, now_ms()));
        CHECK(openrac_p2p_send(host, 1, (const uint8_t*)"back", 4, now_ms()));
        run(host, joiner, 150, NULL);
        CHECK(openrac_p2p_receive(host, &seat, got, sizeof got) == 7 && seat == 1);
        CHECK(openrac_p2p_receive(joiner, &seat, got, sizeof got) == 4 && seat == 0);

        openrac_p2p_close(joiner);
        openrac_p2p_close(host);
    }

    openrac_relay_close(s_relay);
    s_relay = NULL;
    puts("relay: strict routers talked through it; port-restricted ones and none found the direct way");
}

/* Codes: what is written is read back, mistyped letters are forgiven, a wrong one is caught. */
static void codes(void) {
    const uint8_t secret[OPENRAC_CODE_SECRET] = {0xDE, 0xAD, 0xBE, 0xEF, 0x01};
    const uint8_t other[OPENRAC_CODE_SECRET] = {0xDE, 0xAD, 0xBE, 0xEF, 0x02};
    char text[OPENRAC_CODE_TEXT], typed[OPENRAC_CODE_TEXT];
    uint8_t back[OPENRAC_CODE_SECRET];
    uint32_t address = 0;
    uint16_t port = 0;

    openrac_code_join(text, htonl(0xC0A80117u), 47340, secret);
    CHECK(strlen(text) == 19 && text[4] == '-'); /* the usual port: 16 letters */
    CHECK(openrac_code_read_join(text, &address, &port, back));
    CHECK(address == htonl(0xC0A80117u) && port == 47340 && memcmp(back, secret, sizeof back) == 0);

    /* Lower case, spaces for dashes, O for 0 and L for 1. */
    for (size_t i = 0; i <= strlen(text); i++) {
        const char c = text[i];

        typed[i] = c == '-' ? ' ' : c == '0' ? 'o' : c == '1' ? 'l' : (c >= 'A' && c <= 'Z') ? (char)(c + 32) : c;
    }
    CHECK(openrac_code_read_join(typed, &address, &port, back));
    CHECK(address == htonl(0xC0A80117u) && port == 47340);

    /* One letter wrong, or one missing. */
    strcpy(typed, text);
    typed[2] = typed[2] == 'A' ? 'B' : 'A';
    CHECK(!openrac_code_read_join(typed, &address, &port, back));
    CHECK(!openrac_code_read_join("ABCD-EFGH", &address, &port, back));

    /* Another port is written: 20 letters. */
    openrac_code_join(text, htonl(0x5DB8D822u), 51607, secret);
    CHECK(strlen(text) == 24);
    CHECK(openrac_code_read_join(text, &address, &port, back));
    CHECK(address == htonl(0x5DB8D822u) && port == 51607 && memcmp(back, secret, sizeof back) == 0);

    openrac_code_reply(text, htonl(0x5DB8D822u), 51607, secret);
    CHECK(strlen(text) == 14);
    CHECK(openrac_code_read_reply(text, &address, &port, secret));
    CHECK(address == htonl(0x5DB8D822u) && port == 51607);
    CHECK(!openrac_code_read_reply(text, &address, &port, other));
    puts("codes: written, read back, mistyping forgiven");
}

int main(void) {
#ifdef _WIN32
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    talk();
    bad_network();
    strangers();
    outside();
    door();
    sweep();
    routers();
    relay();
    codes();
    puts("net_p2p: ok");
    return 0;
}
