/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * See openrac/net_upnp.h. The UPnP Device Architecture 1.1 and the WANIPConnection service, as small as
 * a client of one mapping needs: no XML parser, the few elements are found by their names. */
#include "openrac/net_upnp.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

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
#include <netinet/in.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int socket_t;
#define NO_SOCKET (-1)
#define close_socket close
#endif

#if defined(OPENRAC_SWITCH2)
void openrac_switch2_net_init(void); /* platform_switch2/compat.c */
#endif

#define FIND_MS 2500
#define TALK_MS 3000
#define LEASE 7200
#define TRIES 8 /* outside ports from the wanted one up, when another has it */
#define PAGE_MOST 65536

struct openrac_upnp {
    atomic_int refs, state;
    uint16_t port, outside_port;
    uint32_t lan, outside;
    char what[64];
    /* The router's service, once found. */
    char host[64];
    uint16_t host_port;
    char control[256];
    char service[96];
};

static void drop(openrac_upnp* u) {
    if (atomic_fetch_sub(&u->refs, 1) == 1) {
        free(u);
    }
}

static void timeouts(socket_t fd, int ms) {
#ifdef _WIN32
    const DWORD t = (DWORD)ms;
#else
    const struct timeval t = {ms / 1000, (ms % 1000) * 1000};
#endif
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, (const char*)&t, sizeof t);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, (const char*)&t, sizeof t);
}

static int64_t clock_ms(void) {
#ifdef _WIN32
    return (int64_t)GetTickCount64();
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
#endif
}

/* `text` up to the end of the line after `name:` (any case), into `out`. */
static int header(const char* text, const char* name, char* out, size_t size) {
    const size_t length = strlen(name);

    for (const char* line = text; line != NULL && *line != '\0';) {
        if (
#ifdef _WIN32
            _strnicmp(line, name, length) == 0
#else
            strncasecmp(line, name, length) == 0
#endif
            && line[length] == ':') {
            const char* at = line + length + 1;

            while (*at == ' ') {
                at++;
            }

            size_t n = strcspn(at, "\r\n");

            if (n >= size) {
                n = size - 1;
            }

            memcpy(out, at, n);
            out[n] = '\0';
            return 1;
        }

        line = strchr(line, '\n');
        line = line != NULL ? line + 1 : NULL;
    }

    return 0;
}

/* "http://host:port/path": its parts. */
static int split_url(const char* url, char* host, size_t host_size, uint16_t* port, char* path, size_t path_size) {
    if (strncmp(url, "http://", 7) != 0) {
        return 0;
    }

    const char* at = url + 7;
    const size_t n = strcspn(at, ":/");

    if (n == 0 || n >= host_size) {
        return 0;
    }

    memcpy(host, at, n);
    host[n] = '\0';
    at += n;
    *port = 80;

    if (*at == ':') {
        *port = (uint16_t)strtoul(at + 1, NULL, 10);
        at += strcspn(at, "/");
    }

    snprintf(path, path_size, "%s", *at == '/' ? at : "/");
    return *port != 0;
}

/* Finds the router: the LOCATION of the first answer to M-SEARCH. */
static int find_router(openrac_upnp* u, char* location, size_t size) {
    static const char* const wanted[] = {
        "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
        "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANPPPConnection:1"
    };
    const socket_t fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in here = {0}, group = {0};
    int found = 0;

    if (fd == NO_SOCKET) {
        return 0;
    }

    /* From this computer's LAN address, so the search leaves by the network the router is on. */
    here.sin_family = AF_INET;
    here.sin_addr.s_addr = u->lan;
    bind(fd, (const struct sockaddr*)&here, sizeof here);
    timeouts(fd, 250);
    group.sin_family = AF_INET;
    inet_pton(AF_INET, "239.255.255.250", &group.sin_addr);
    group.sin_port = htons(1900);

    const int64_t until = clock_ms() + FIND_MS;

    for (int round = 0; !found && clock_ms() < until; round++) {
        if (round % 4 == 0) {
            for (size_t i = 0; i < sizeof wanted / sizeof wanted[0]; i++) {
                char ask[256];
                const int n = snprintf(
                    ask, sizeof ask,
                    "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\n"
                    "MX: 2\r\nST: %s\r\n\r\n",
                    wanted[i]
                );

                sendto(fd, ask, n, 0, (const struct sockaddr*)&group, sizeof group);
            }
        }

        char answer[2048];
        const int n = (int)recv(fd, answer, sizeof answer - 1, 0);

        if (n > 0) {
            answer[n] = '\0';
            found = header(answer, "LOCATION", location, size);
        }
    }

    close_socket(fd);
    return found;
}

/* An HTTP exchange with host:port; the whole answer, its status. 0 when there was none. */
static int http(const char* host, uint16_t port, const char* request, size_t request_size, char* page, size_t page_size) {
    const socket_t fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in to = {0};
    size_t have = 0;
    int status = 0;

    if (fd == NO_SOCKET) {
        return 0;
    }

    to.sin_family = AF_INET;
    to.sin_port = htons(port);
    timeouts(fd, TALK_MS);

    if (inet_pton(AF_INET, host, &to.sin_addr) == 1 && connect(fd, (const struct sockaddr*)&to, sizeof to) == 0
        && send(fd, request, (int)request_size, 0) == (int)request_size) {
        int n;

        while (have + 1 < page_size && (n = (int)recv(fd, page + have, (int)(page_size - 1 - have), 0)) > 0) {
            have += (size_t)n;
        }
    }

    page[have] = '\0';
    close_socket(fd);

    if (have > 12 && strncmp(page, "HTTP/1.", 7) == 0) {
        status = atoi(page + 9);
    }

    return status;
}

/* The text of the first <name>…</name> at or after `from`, before `end` when one is given. */
static int element(const char* from, const char* end, const char* name, char* out, size_t size) {
    char open[64], close[64];

    snprintf(open, sizeof open, "<%s>", name);
    snprintf(close, sizeof close, "</%s>", name);

    const char* start = strstr(from, open);

    if (start == NULL || (end != NULL && start > end)) {
        return 0;
    }

    start += strlen(open);

    const char* stop = strstr(start, close);

    if (stop == NULL || (size_t)(stop - start) >= size) {
        return 0;
    }

    memcpy(out, start, (size_t)(stop - start));
    out[stop - start] = '\0';
    return 1;
}

/* Reads the router's description: the service that maps ports, and where it is asked. */
static int read_description(openrac_upnp* u, const char* location) {
    char path[256], request[512];
    char* page = malloc(PAGE_MOST);
    int found = 0;

    if (page == NULL || !split_url(location, u->host, sizeof u->host, &u->host_port, path, sizeof path)) {
        free(page);
        return 0;
    }

    const int n = snprintf(
        request, sizeof request, "GET %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\n\r\n", path,
        u->host, u->host_port
    );

    if (http(u->host, u->host_port, request, (size_t)n, page, PAGE_MOST) == 200) {
        static const char* const services[] = {
            "urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANIPConnection:1",
            "urn:schemas-upnp-org:service:WANPPPConnection:1"
        };

        for (size_t i = 0; !found && i < sizeof services / sizeof services[0]; i++) {
            const char* const at = strstr(page, services[i]);
            char control[256];

            if (at == NULL || !element(at, strstr(at, "</service>"), "controlURL", control, sizeof control)) {
                continue;
            }

            snprintf(u->service, sizeof u->service, "%s", services[i]);

            /* A full URL names its own host; a path is the description's host's. */
            if (strncmp(control, "http://", 7) == 0) {
                found = split_url(control, u->host, sizeof u->host, &u->host_port, u->control, sizeof u->control);
            } else {
                snprintf(u->control, sizeof u->control, "%s%s", control[0] == '/' ? "" : "/", control);
                found = 1;
            }
        }
    }

    free(page);
    return found;
}

/* A SOAP action of the service, its arguments' XML. Returns the HTTP status, with the answer. */
static int soap(openrac_upnp* u, const char* action, const char* arguments, char* page, size_t size) {
    char body[1024], request[2048];
    const int body_size = snprintf(
        body, sizeof body,
        "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:%s xmlns:u=\"%s\">%s</u:%s>"
        "</s:Body></s:Envelope>\r\n",
        action, u->service, arguments, action
    );
    const int n = snprintf(
        request, sizeof request,
        "POST %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
        "SOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
        u->control, u->host, u->host_port, u->service, action, body_size, body
    );

    if (body_size <= 0 || n <= 0 || n >= (int)sizeof request) {
        return 0;
    }

    return http(u->host, u->host_port, request, (size_t)n, page, size);
}

static int add_mapping(openrac_upnp* u, uint16_t outside, int lease, char* page, size_t size) {
    char arguments[512], lan[INET_ADDRSTRLEN] = "";
    struct in_addr at;

    at.s_addr = u->lan;
    inet_ntop(AF_INET, &at, lan, sizeof lan);
    snprintf(
        arguments, sizeof arguments,
        "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>"
        "<NewInternalPort>%u</NewInternalPort><NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled>"
        "<NewPortMappingDescription>%s</NewPortMappingDescription><NewLeaseDuration>%d</NewLeaseDuration>",
        outside, u->port, lan, u->what, lease
    );

    return soap(u, "AddPortMapping", arguments, page, size);
}

static void delete_mapping(openrac_upnp* u) {
    char arguments[256], page[2048];

    snprintf(
        arguments, sizeof arguments,
        "<NewRemoteHost></NewRemoteHost><NewExternalPort>%u</NewExternalPort><NewProtocol>UDP</NewProtocol>",
        u->outside_port
    );
    soap(u, "DeletePortMapping", arguments, page, sizeof page);
}

/* An address of a network behind another router (a second NAT, or the provider's): no use outside. */
static int private_address(uint32_t address) {
    const uint32_t a = ntohl(address);

    return a == 0 || (a >> 24) == 10 || (a >> 20) == 0xAC1 || (a >> 16) == 0xC0A8 || (a >> 22) == (100u << 2 | 1u);
}

static int map(openrac_upnp* u) {
    char location[256], page[4096], text[64];

    if (!find_router(u, location, sizeof location) || !read_description(u, location)) {
        return 0;
    }

    for (int i = 0; i < TRIES; i++) {
        const uint16_t outside = (uint16_t)(u->port + i);
        int status = add_mapping(u, outside, LEASE, page, sizeof page);

        /* OnlyPermanentLeasesSupported: a lease of 0. */
        if (status == 500 && strstr(page, "<errorCode>725</errorCode>") != NULL) {
            status = add_mapping(u, outside, 0, page, sizeof page);
        }
        if (status == 200) {
            u->outside_port = outside;
            break;
        }
        /* Only a port somebody else has is tried again with the next. */
        if (status != 500 || strstr(page, "<errorCode>718</errorCode>") == NULL) {
            return 0;
        }
    }

    if (u->outside_port == 0) {
        return 0;
    }
    struct in_addr outside;

    if (soap(u, "GetExternalIPAddress", "", page, sizeof page) != 200
        || !element(page, NULL, "NewExternalIPAddress", text, sizeof text)
        || inet_pton(AF_INET, text, &outside) != 1 || private_address(u->outside = outside.s_addr)) {
        delete_mapping(u);
        u->outside_port = 0;
        return 0;
    }

    return 1;
}

#ifdef _WIN32
static DWORD WINAPI map_thread(void* arg)
#else
static void* map_thread(void* arg)
#endif
{
    openrac_upnp* const u = arg;

    atomic_store(&u->state, map(u) ? OPENRAC_UPNP_MAPPED : OPENRAC_UPNP_FAILED);
    drop(u);
    return 0;
}

#ifdef _WIN32
static DWORD WINAPI unmap_thread(void* arg)
#else
static void* unmap_thread(void* arg)
#endif
{
    openrac_upnp* const u = arg;

    delete_mapping(u);
    drop(u);
    return 0;
}

static int start(openrac_upnp* u,
#ifdef _WIN32
                 DWORD(WINAPI* run)(void*)
#else
                 void* (*run)(void*)
#endif
) {
    atomic_fetch_add(&u->refs, 1);
#ifdef _WIN32
    const HANDLE thread = CreateThread(NULL, 0, run, u, 0, NULL);

    if (thread != NULL) {
        CloseHandle(thread);
        return 1;
    }
#else
    pthread_t thread;

    if (pthread_create(&thread, NULL, run, u) == 0) {
        pthread_detach(thread);
        return 1;
    }
#endif
    drop(u);
    return 0;
}

openrac_upnp* openrac_upnp_map(uint16_t port, uint32_t lan, const char* what) {
    if (port == 0 || lan == 0) {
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

    openrac_upnp* const u = calloc(1, sizeof *u);

    if (u == NULL) {
        return NULL;
    }

    atomic_init(&u->refs, 1);
    atomic_init(&u->state, OPENRAC_UPNP_WORKING);
    u->port = port;
    u->lan = lan;
    snprintf(u->what, sizeof u->what, "%s", what != NULL ? what : "OpenRAC");

    if (!start(u, map_thread)) {
        free(u);
        return NULL;
    }

    return u;
}

int openrac_upnp_state(openrac_upnp* u, uint32_t* address, uint16_t* port) {
    const int state = u != NULL ? atomic_load(&u->state) : OPENRAC_UPNP_FAILED;

    if (state == OPENRAC_UPNP_MAPPED) {
        *address = u->outside;
        *port = u->outside_port;
    }

    return state;
}

void openrac_upnp_close(openrac_upnp* u) {
    if (u == NULL) {
        return;
    }
    /* A mapping that was made goes again; one still being made is left to its lease. */
    if (atomic_load(&u->state) == OPENRAC_UPNP_MAPPED) {
        start(u, unmap_thread);
    }

    drop(u);
}
