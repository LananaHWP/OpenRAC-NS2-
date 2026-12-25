// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors

// The secure datagrams of rac4_mp_live: voice/transport.cpp, as the game's window has them.
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>

#include "openrac/game_host.h"
#include "openrac/host_env.h"
#include "openrac/player_login.h"
#include "openrac/transport.h"
#include "program/options.h"
#include "voice/transport.h"

namespace {
    std::optional<openrac::voice::Transport> udp;
}

extern "C" {
void live_udp_open(openrac_transport* link, int32_t session, const uint8_t* offer, size_t size) {
    openrac_peer peer{};
    udp.reset();
    if (openrac_transport_peer(link, &peer)) {
        udp.emplace().setup(peer, {offer, size}, static_cast<std::uint32_t>(session));
    }
}

void live_udp_close() {
    udp.reset();
}

int live_udp_send(void*, const uint8_t* body, size_t size) {
    return udp && udp->send(openrac::voice::Kind::State, {body, size});
}

size_t live_udp_receive(void*, uint8_t* body, size_t capacity) {
    unsigned dropped = 0;
    return udp ? udp->state({body, capacity}, dropped) : 0;
}
}

// What the runtime and the launcher give the client.
namespace openrac::program {
    std::filesystem::path data_home() {
        return openrac_env_string("OPENRAC_LIVE_HOME");
    }
}  // namespace openrac::program

extern "C" {
uint8_t* openrac_guest_base;

const char* openrac_build_commit(void) {
    return "live";
}

const char* openrac_env_string(const char* name) {
    return std::getenv(name);
}

openrac_online_mod openrac_game_online_mod(unsigned) {
    return {};
}

openrac_login_result openrac_player_answer(
    int, const char*, size_t, char* answer, size_t capacity
) {
    std::snprintf(answer, capacity, "%s", std::getenv("OPENRAC_LIVE_GUEST"));
    return OPENRAC_LOGIN_GUEST;
}
}
