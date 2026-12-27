/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * openrac-relay: forwards co-op datagrams for players whose routers let no direct way through
 * (openrac/net_relay.h). Run it where a UDP port is open to the internet, and have every player of a
 * game set coop_relay (or OPENRAC_RAC4_COOP_RELAY) to this computer's HOST:PORT. It reads nothing of
 * what it forwards: that is sealed end to end.
 *
 *   openrac-relay [PORT]       PORT 47341 when not given */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#endif

#include "openrac/net_relay.h"

static int64_t now_ms(void) {
#ifdef _WIN32
    return (int64_t)GetTickCount64();
#else
    struct timespec t;

    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

int main(int argc, char** argv) {
    const int port = argc > 1 ? atoi(argv[1]) : OPENRAC_RELAY_PORT;

#ifdef _WIN32
    WSADATA wsa;

    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif

    if (port <= 0 || port > 65535) {
        fprintf(stderr, "usage: openrac-relay [PORT]\n");
        return 2;
    }

    openrac_relay* relay = openrac_relay_open(port);

    if (relay == NULL) {
        fprintf(stderr, "openrac-relay: UDP port %d cannot be had\n", port);
        return 1;
    }

    printf("openrac-relay: on UDP port %d; players set coop_relay = THIS-HOST:%d\n", openrac_relay_port(relay),
           openrac_relay_port(relay));
    fflush(stdout);

    int64_t counted = now_ms();
    long forwarded = 0;

    for (;;) {
        openrac_relay_wait(relay, 1000);
        forwarded += openrac_relay_tick(relay, now_ms());

        /* A line a minute while it works, so its log shows it alive. */
        if (now_ms() - counted >= 60000) {
            if (forwarded > 0) {
                printf("openrac-relay: %ld datagrams forwarded in the last minute\n", forwarded);
                fflush(stdout);
            }

            forwarded = 0;
            counted = now_ms();
        }
    }
}
