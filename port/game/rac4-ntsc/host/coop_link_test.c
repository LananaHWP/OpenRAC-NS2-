/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * TEST ONLY. See coop_link.h: seat 0 listens on 127.0.0.1 and passes on what is for others, as the
 * server does. A message on the wire is u32 its size, then to, from and channel, a byte each, and itself. */
#include "coop_link.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int ssize_t_;
typedef ULONG nfds_t;
#define poll WSAPoll
static void close_fd(int fd) {
    closesocket((SOCKET)fd);
}
static int nonblocking(int fd) {
    u_long on = 1;
    return ioctlsocket((SOCKET)fd, FIONBIO, &on) == 0;
}
static int again(void) {
    const int e = WSAGetLastError();
    return e == WSAEWOULDBLOCK || e == WSAEINTR;
}
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
typedef ssize_t ssize_t_;
static void close_fd(int fd) {
    close(fd);
}
static int nonblocking(int fd) {
    return fcntl(fd, F_SETFL, O_NONBLOCK) == 0;
}
static int again(void) {
    return errno == EAGAIN || errno == EINTR;
}
#endif

#include "coop_direct.h"
#include "coop_step.h"
#include "openrac/host_env.h"
#include "openrac/net_frame.h"

#define WIRE_HEAD 7u
#define KEPT 2048 /* messages on the slow line */

struct wire {
    int fd;
    uint8_t* bytes; /* what came and is not whole yet */
    size_t size, room;
};

static int s_port;

struct late {
    int64_t due;
    uint8_t to, from, channel;
    size_t size;
    uint8_t* bytes;
};

static struct {
    int seat, seats, ms, lost, listener;
    struct wire wire[COOP_SEATS]; /* by seat; a guest has only the host's */
    struct late late[KEPT];
    unsigned first, end;
    unsigned random;
} l;

static void drop(struct wire* w) {
    close_fd(w->fd);
    free(w->bytes);
    *w = (struct wire){.fd = -1};
}

static void settle(int fd) {
    const int on = 1, room = 1 << 20;

    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&on, sizeof on);
    setsockopt(fd, SOL_SOCKET, SO_SNDBUF, (const char*)&room, sizeof room);
#ifdef SO_NOSIGPIPE
    setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
#endif
    nonblocking(fd);
}

static int write_all(struct wire* w, const uint8_t* bytes, size_t size) {
#ifdef MSG_NOSIGNAL
    const int flags = MSG_NOSIGNAL;
#else
    const int flags = 0;
#endif

    while (size > 0) {
        const ssize_t_ n = send(w->fd, (const char*)bytes, (int)size, flags);

        if (n > 0) {
            bytes += n;
            size -= (size_t)n;
        } else if (n < 0 && again()) {
            poll(&(struct pollfd){.fd = w->fd, .events = POLLOUT}, 1, 100);
        } else {
            drop(w);
            return 0;
        }
    }

    return 1;
}

static int pass(int to, int from, int channel, const uint8_t* bytes, size_t size) {
    uint8_t out[WIRE_HEAD + COOP_STATE_MOST];
    int sent = 0;

    if (size > COOP_STATE_MOST) {
        return 0;
    }

    for (int i = 0; i < 4; i++) {
        out[i] = (uint8_t)(size >> (8 * i));
    }

    out[4] = (uint8_t)to;
    out[5] = (uint8_t)from;
    out[6] = (uint8_t)channel;
    memcpy(out + WIRE_HEAD, bytes, size);

    for (int i = 0; i < COOP_SEATS; i++) {
        if (l.wire[i].fd >= 0 && i != from && (l.seat != 0 || to == 0xFF || to == i)) {
            sent |= write_all(&l.wire[i], out, WIRE_HEAD + size);
        }
    }

    return sent;
}

/* ---- The direct links (coop_direct.h), as in a server's room: the offers go on the wire ---- */

/* The seats a direct link is wanted to: a guest knows only of the host's wire, but all may be there. */
static unsigned direct_here(void) {
    unsigned here = 1u << l.seat;

    for (int i = 0; i < COOP_SEATS; i++) {
        here |= l.wire[i].fd >= 0 ? 1u << i : 0;
    }

    return l.seat != 0 && l.wire[0].fd >= 0 ? (1u << l.seats) - 1u : here;
}

static int direct_say(int seat, const uint8_t* bytes, size_t size) {
    return pass(seat, l.seat, COOP_CONTROL, bytes, size);
}

static void bad_time(int* ms, int* lost);

static void direct_tick(void) {
    static const int32_t sessions[COOP_SEATS] = {1, 1, 1, 1};
    int ms = l.ms, lost = l.lost;

    /* The direct links have the line's bad network too: its loss, its time, and half that again of jitter. */
    bad_time(&ms, &lost);
    coop_direct_impair(lost * 10, ms, ms / 2);
    coop_direct_tick((uint32_t)s_port + 1u, l.seat, direct_here(), sessions, direct_say);
}

static int link_send(int to, int channel, const uint8_t* bytes, size_t size) {
    if (channel == COOP_INPUT && coop_direct_send(to, direct_here(), bytes, size)) {
        return 1;
    }

    return pass(to < 0 ? 0xFF : to, l.seat, channel, bytes, size);
}

/* A guest says his seat in one byte. */
static void accept_one(void) {
    const int fd = (int)accept(l.listener, NULL, NULL);
    uint8_t seat = 0;

    if (fd < 0) {
        return;
    }

    if (poll(&(struct pollfd){.fd = fd, .events = POLLIN}, 1, 1000) == 1
        && recv(fd, (char*)&seat, 1, 0) == 1 && seat > 0 && seat < l.seats) {
        if (l.wire[seat].fd >= 0) {
            drop(&l.wire[seat]);
        }

        settle(fd);
        l.wire[seat].fd = fd;
    } else {
        close_fd(fd);
    }
}

static void call_host(int port) {
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
    const uint8_t seat = (uint8_t)l.seat;
    const int fd = (int)socket(AF_INET, SOCK_STREAM, 0);

    at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if (connect(fd, (struct sockaddr*)&at, sizeof at) == 0 && send(fd, (const char*)&seat, 1, 0) == 1) {
        settle(fd);
        l.wire[0].fd = fd;
    } else {
        close_fd(fd);
    }
}


/* OPENRAC_RAC4_COOP's last four, FROM:FOR:MS:LOST: for FOR seconds, FROM seconds after the first message, the
 * line has these MS and LOST. */
static void bad_time(int* ms, int* lost) {
    static int from, seconds, bad_ms, bad_lost, asked;
    static int64_t first;

    if (!asked) {
        const char* text = openrac_env_string("OPENRAC_RAC4_COOP");

        asked = 1;
        first = openrac_net_ms();

        if (text != NULL) {
            sscanf(text, "%*[^:]:%*[^:]:%*[^:]:%*[^:]:%*[^:]:%*[^:]:%*[^:]:%*[^:]:%d:%d:%d:%d", &from, &seconds, &bad_ms, &bad_lost);
        }
    }

    const int64_t at = openrac_net_ms() - first;

    if (seconds > 0 && at >= from * 1000LL && at < (from + seconds) * 1000LL) {
        *ms = bad_ms;
        *lost = bad_lost;
    }
}

/* Keeps a whole message for its time. */
static void keep(const uint8_t* m, size_t size) {
    struct late* late = &l.late[l.end % KEPT];
    int ms = l.ms, lost = l.lost;

    bad_time(&ms, &lost);

    if (m[6] == COOP_INPUT) {
        l.random = l.random * 1103515245u + 12345u;

        if ((int)((l.random >> 16) % 100u) < lost) {
            return;
        }
    }

    if (l.end - l.first == KEPT) {
        abort(); /* the test's own fault */
    }

    *late = (struct late){openrac_net_ms() + ms, m[4], m[5], m[6], size, malloc(size + 1)};
    memcpy(late->bytes, m + WIRE_HEAD, size);
    l.end++;
}

static void read_wire(struct wire* w) {
    for (;;) {
        if (w->size == w->room) {
            w->room = w->room ? w->room * 2 : 65536;
            w->bytes = realloc(w->bytes, w->room);
        }

        const ssize_t_ n = recv(w->fd, (char*)w->bytes + w->size, (int)(w->room - w->size), 0);

        if (n == 0 || (n < 0 && !again())) {
            drop(w);
            return;
        }

        if (n < 0) {
            break;
        }

        w->size += (size_t)n;
    }

    size_t at = 0;

    while (w->size - at >= WIRE_HEAD) {
        const uint8_t* m = w->bytes + at;
        const size_t size = m[0] | (size_t)m[1] << 8 | (size_t)m[2] << 16;

        if (size > COOP_STATE_MOST) {
            drop(w);
            return;
        }

        if (w->size - at < WIRE_HEAD + size) {
            break;
        }

        if (l.seat == 0 && m[4] != 0) {
            pass(m[4], m[5], m[6], m + WIRE_HEAD, size);
        }

        if (m[4] == 0xFF || m[4] == l.seat) {
            keep(m, size);
        }

        at += WIRE_HEAD + size;
    }

    memmove(w->bytes, w->bytes + at, w->size - at);
    w->size -= at;
}

static size_t wire_receive(int* from, int* channel, uint8_t bytes[COOP_STATE_MOST]) {
    if (l.seat == 0) {
        accept_one();
    } else if (l.wire[0].fd < 0) {
        call_host(s_port);
    }

    for (int i = 0; i < COOP_SEATS; i++) {
        if (l.wire[i].fd >= 0) {
            read_wire(&l.wire[i]);
        }
    }

    if (l.first == l.end || l.late[l.first % KEPT].due > openrac_net_ms()) {
        return 0;
    }

    struct late* late = &l.late[l.first++ % KEPT];
    const size_t size = late->size;

    *from = late->from;
    *channel = late->channel;
    memcpy(bytes, late->bytes, size);
    free(late->bytes);
    return size;
}

static size_t link_receive(int* from, int* channel, uint8_t bytes[COOP_STATE_MOST]) {
    size_t size;

    direct_tick();

    if ((size = coop_direct_receive(from, direct_here(), bytes)) != 0) {
        *channel = COOP_INPUT;
        return size;
    }

    while ((size = wire_receive(from, channel, bytes)) != 0) {
        if (*channel != COOP_CONTROL || !coop_direct_message(*from, bytes, size)) {
            return size;
        }
    }

    return 0;
}

/* Waits for the wires, `ms` at the most; returns whether one has something. */
static int wait_wires(int ms) {
    struct pollfd fds[COOP_SEATS + 1];
    int count = 0;

    for (int i = 0; i < COOP_SEATS; i++) {
        if (l.wire[i].fd >= 0) {
            fds[count++] = (struct pollfd){.fd = l.wire[i].fd, .events = POLLIN};
        }
    }

    if (l.first != l.end) {
        const int64_t left = l.late[l.first % KEPT].due - openrac_net_ms();

        ms = left < 0 ? 0 : left < ms ? (int)left : ms;
    }

    return poll(fds, (nfds_t)count, ms) > 0;
}

static void link_wait(int ms) {
    const int64_t until = openrac_net_ms() + ms;

    for (;;) {
        direct_tick();

        const int64_t left = until - openrac_net_ms();

        if (coop_direct_pending() != 0 || left <= 0) {
            return;
        }
        /* With a direct way, the wires and the direct socket take turns. */
        if (coop_direct_reached() == 0) {
            wait_wires((int)left);
            return;
        }
        if (wait_wires(0)) {
            return;
        }

        coop_direct_wait(1);
    }
}

static unsigned link_here(void) {
    unsigned here = 1u << l.seat;

    for (int i = 0; i < COOP_SEATS; i++) {
        here |= l.wire[i].fd >= 0 ? 1u << i : 0;
    }

    return here;
}

/* Whose program ends has left his seat. Only the host knows of the other guests. */
static unsigned link_seated(void) {
    return l.seat == 0 || l.wire[0].fd < 0 ? link_here() : (1u << l.seats) - 1u;
}

static void link_loads(int on) {
    (void)on;
}

const struct coop_link* coop_link_test(int port, int seat, int seats, int ms, int lost) {
    static const struct coop_link link =
        {link_send, link_receive, link_wait, link_here, link_seated, link_loads};

#ifdef _WIN32
    WSADATA wsa;

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        return NULL;
    }
#endif

    l.seat = seat;
    l.seats = seats;
    l.ms = ms;
    l.lost = lost;
    l.random = 77u + (unsigned)seat;
    s_port = port;

    for (int i = 0; i < COOP_SEATS; i++) {
        l.wire[i].fd = -1;
    }

    if (seat == 0) {
        struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)};
        const int on = 1;

        at.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        l.listener = (int)socket(AF_INET, SOCK_STREAM, 0);
        setsockopt(l.listener, SOL_SOCKET, SO_REUSEADDR, (const char*)&on, sizeof on);

        if (bind(l.listener, (struct sockaddr*)&at, sizeof at) != 0 || listen(l.listener, 4) != 0) {
            return NULL;
        }

        nonblocking(l.listener);
    }

    return &link;
}
