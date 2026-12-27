/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See openrac/net_relay.h. */
#include "openrac/net_relay.h"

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
typedef int socklen_t;
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int socket_t;
#define NO_SOCKET (-1)
#define close_socket close
#endif

#define PLACES 4096
#define FORGET_MS 60000
#define DATAGRAM_MOST 1500
#define READS_A_TICK 4096

struct place {
    uint32_t room;
    uint16_t tag;
    uint16_t port;    /* network order, as the socket gave it */
    uint32_t address; /* network order */
    int64_t heard;
};

struct openrac_relay {
    socket_t fd;
    int port;
    struct place* places;
};

static uint32_t get32(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint16_t get16(const uint8_t* p) {
    return (uint16_t)(p[0] << 8 | p[1]);
}

uint16_t openrac_relay_host_tag(uint32_t room) {
    const uint16_t tag = (uint16_t)(room ^ room >> 16);

    return tag != 0 ? tag : 1;
}

/* The slot of (room, tag); with `make`, a free or forgotten one for it when it has none. NULL when none
 * is left. A relay serves a few rooms: a look through all is quick enough. */
static struct place* place_of(openrac_relay* r, uint32_t room, uint16_t tag, int64_t now, int make) {
    struct place* free_one = NULL;

    for (uint32_t i = 0; i < PLACES; i++) {
        struct place* const at = &r->places[i];

        if (at->heard != 0 && now - at->heard > FORGET_MS) {
            at->heard = 0;
        }
        if (at->heard != 0 && at->room == room && at->tag == tag) {
            return at;
        }
        if (at->heard == 0 && free_one == NULL) {
            free_one = at;
        }
    }

    return make ? free_one : NULL;
}

openrac_relay* openrac_relay_open(int port) {
    openrac_relay* r = calloc(1, sizeof *r);
    struct sockaddr_in here;
    socklen_t size = sizeof here;

    if (r == NULL || (r->places = calloc(PLACES, sizeof *r->places)) == NULL) {
        free(r);
        return NULL;
    }

    r->fd = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&here, 0, sizeof here);
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = htonl(INADDR_ANY);
    here.sin_port = htons((uint16_t)port);

#ifdef _WIN32
    u_long on = 1;
    DWORD off = FALSE, got = 0;
    const int nonblocking = r->fd != NO_SOCKET && ioctlsocket(r->fd, FIONBIO, &on) == 0;

    if (r->fd != NO_SOCKET) {
        WSAIoctl(r->fd, _WSAIOW(IOC_VENDOR, 12), &off, sizeof off, NULL, 0, &got, NULL, NULL); /* SIO_UDP_CONNRESET */
    }
#else
    const int nonblocking = r->fd != NO_SOCKET && fcntl(r->fd, F_SETFL, fcntl(r->fd, F_GETFL, 0) | O_NONBLOCK) == 0;
#endif

    if (r->fd == NO_SOCKET || !nonblocking || bind(r->fd, (const struct sockaddr*)&here, sizeof here) != 0
        || getsockname(r->fd, (struct sockaddr*)&here, &size) != 0) {
        openrac_relay_close(r);
        return NULL;
    }

    r->port = ntohs(here.sin_port);
    return r;
}

int openrac_relay_tick(openrac_relay* r, int64_t now) {
    uint8_t in[DATAGRAM_MOST];
    int sent = 0;

    for (int reads = 0; r != NULL && reads < READS_A_TICK; reads++) {
        struct sockaddr_in from;
        socklen_t size = sizeof from;
        const int n = (int)recvfrom(r->fd, (char*)in, sizeof in, 0, (struct sockaddr*)&from, &size);

        if (n < 0) {
#ifdef _WIN32
            if (WSAGetLastError() != WSAEWOULDBLOCK) {
                continue;
            }
#else
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                continue;
            }
#endif
            break;
        }
        if (n < (int)OPENRAC_RELAY_HEAD || from.sin_family != AF_INET || get32(in) != OPENRAC_RELAY_MAGIC) {
            continue;
        }

        const uint32_t room = get32(in + 4);
        const uint16_t tag = get16(in + 8), to = get16(in + 10);

        if (tag == 0) {
            continue;
        }

        /* Where the sender is now. */
        struct place* const self = place_of(r, room, tag, now, 1);

        if (self != NULL) {
            self->room = room;
            self->tag = tag;
            self->address = from.sin_addr.s_addr;
            self->port = from.sin_port;
            self->heard = now;
        }

        const struct place* const there = to != 0 && to != tag ? place_of(r, room, to, now, 0) : NULL;

        if (there != NULL) {
            struct sockaddr_in at;

            memset(&at, 0, sizeof at);
            at.sin_family = AF_INET;
            at.sin_addr.s_addr = there->address;
            at.sin_port = there->port;
            sendto(r->fd, (const char*)in, n, 0, (const struct sockaddr*)&at, sizeof at);
            sent++;
        }
    }

    return sent;
}

void openrac_relay_wait(openrac_relay* r, int ms) {
#ifdef _WIN32
    WSAPOLLFD ready = {r->fd, POLLRDNORM, 0};
    WSAPoll(&ready, 1, ms);
#else
    struct pollfd ready = {r->fd, POLLIN, 0};
    poll(&ready, 1, ms);
#endif
}

int openrac_relay_port(const openrac_relay* r) {
    return r != NULL ? r->port : 0;
}

void openrac_relay_close(openrac_relay* r) {
    if (r == NULL) {
        return;
    }
    if (r->fd != NO_SOCKET) {
        close_socket(r->fd);
    }

    free(r->places);
    free(r);
}
