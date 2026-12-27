# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
#
# One TLS client on desktop and mobile. The release archive includes the generated PSA sources.
include(FetchContent)
FetchContent_Declare(mbedtls
  URL https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2
  URL_HASH SHA256=bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
FetchContent_Declare(openrac_ca
  URL https://curl.se/ca/cacert-2026-12-03.pem
  URL_HASH SHA256=e356a5219f234da64b8589947e3a6f1ed9fc0906358c8d354d804bf3c0ff2f12
  DOWNLOAD_NAME cacert.pem DOWNLOAD_NO_EXTRACT TRUE)

# Keep the library's generic option names local to its subdirectory.
function(openrac_transport_dependencies)
  set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
  set(ENABLE_PROGRAMS OFF)
  set(ENABLE_TESTING OFF)
  set(MBEDTLS_FATAL_WARNINGS OFF)
  set(USE_SHARED_MBEDTLS_LIBRARY OFF)
  set(USE_STATIC_MBEDTLS_LIBRARY ON)
  # Clang's GNU driver on Windows simulates MSVC, so mbedTLS takes it for MSVC and adds /W3 /utf-8,
  # which that driver reads as files. Without the simulated name, mbedTLS sees Clang.
  if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    set(CMAKE_C_SIMULATE_ID "")
  endif()
  # The console is neither Unix nor Windows: its entropy and clock come from the port.
  if(OPENRAC_SWITCH2)
    set(MBEDTLS_USER_CONFIG_FILE "${CMAKE_CURRENT_LIST_DIR}/../platform_switch2/mbedtls_config_switch2.h"
        CACHE FILEPATH "Mbed TLS user config file (appended to default)." FORCE)
  endif()
  FetchContent_MakeAvailable(mbedtls openrac_ca)
  if(OPENRAC_SWITCH2)
    target_sources(mbedcrypto PRIVATE "${CMAKE_CURRENT_LIST_DIR}/../platform_switch2/mbedtls_switch2.c")
  endif()
  configure_file("${mbedtls_SOURCE_DIR}/LICENSE" "${CMAKE_BINARY_DIR}/licenses/mbedtls/LICENSE.txt" COPYONLY)
  # A byte array avoids string literal size limits and needs no installed path on phones.
  file(READ "${openrac_ca_SOURCE_DIR}/cacert.pem" roots HEX)
  string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," roots "${roots}")
  string(REPLACE "0x0a," "0x0a,\n" roots "${roots}")
  file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/generated/openrac_ca.h"
       CONTENT "static const unsigned char openrac_ca[] = { @roots@ 0 };\n" @ONLY)
endfunction()
openrac_transport_dependencies()

# The parts of a link every game's online play shares: frames, clock, keep-alive (openrac/net_frame.h).
# Tests compile them against a stream of their own.
add_library(openrac_transport STATIC game/common/net/transport.c game/common/net/pins.cpp
            game/common/net/frame.c game/common/net/pulse.c game/common/net/repeat.c
            game/common/net/compact.c game/common/net/wanted.c game/common/net/hits.c game/common/net/stream.c
            game/common/net/replay.c game/common/net/timeline.c
            game/common/net/playback.c game/common/net/p2p.c
            game/common/net/code.c game/common/net/upnp.c game/common/net/relay.c)
target_include_directories(openrac_transport PUBLIC game/common/include
                           PRIVATE runtime/include game/common "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(openrac_transport PRIVATE MbedTLS::mbedtls Threads::Threads)
if(WIN32)
  target_link_libraries(openrac_transport PRIVATE ws2_32)
endif()
openrac_warnings(openrac_transport)

# Python's TLS server uses the upstream test pair. All connections stay on loopback.
FetchContent_GetProperties(mbedtls SOURCE_DIR mbedtls_root)
openrac_add_test(transport NO_TEST LIBS openrac_transport Threads::Threads)
add_test(NAME transport COMMAND "${Python3_EXECUTABLE}"
  "${PROJECT_SOURCE_DIR}/tests/transport_loopback.py" "$<TARGET_FILE:transport_test>"
  "${mbedtls_root}/framework/data_files")
set_tests_properties(transport PROPERTIES TIMEOUT 30)

# The co-op relay for players no direct way reaches (openrac/net_relay.h): a program of its own.
add_executable(openrac-relay tools/relay/relay_main.c)
target_link_libraries(openrac-relay PRIVATE openrac_transport)
openrac_warnings(openrac-relay)

# Direct links between players (openrac/net_p2p.h), on loopback with a STUN server of the test's.
openrac_add_c_test(net_p2p LIBS openrac_transport MbedTLS::mbedtls)
set_tests_properties(net_p2p PROPERTIES TIMEOUT 30)

# Deadlocked's online client without the game, for tests/rac4_mp_live.py and a server's jar.
openrac_add_c_test(rac4_mp_live NO_TEST
  SOURCES tests/rac4_mp_live_test.c tests/rac4_mp_live_talk.c tests/rac4_mp_live_udp.cpp
          voice/transport.cpp game/common/lib/mp_talk.c game/common/lib/mp_pings.c game/common/lib/mp_text.c
          voice/datagram.cpp game/rac4-ntsc/host/mp_client.c game/rac4-ntsc/host/mp_validate.c
          game/rac4-ntsc/host/mp_ids.c game/rac4-ntsc/host/mp_objects.c
  INCLUDES game/rac4-ntsc/host game/common/include runtime/include game/common "${PROJECT_SOURCE_DIR}"
           "${PROJECT_SOURCE_DIR}/../sdk/include"
  DEFINITIONS MP_ROOM_LIMIT=24
  LIBS openrac_words openrac_common openrac_transport MbedTLS::mbedtls Threads::Threads)

# The online screens on that client and a real server, for tests/rac4_mp_front_live.py.
openrac_add_c_test(rac4_mp_front_live NO_TEST NO_STRICT_ALIASING
  SOURCES tests/rac4_mp_front_live_test.c tests/rac4_mp_live_udp.cpp voice/transport.cpp voice/datagram.cpp
          game/rac4-ntsc/host/mp_client.c game/rac4-ntsc/host/mp_validate.c game/rac4-ntsc/host/mp_ids.c
          game/rac4-ntsc/host/mp_wide.c game/rac4-ntsc/host/mp_report.c game/rac4-ntsc/host/mp_front_state.c
          game/rac4-ntsc/host/mp_front_drive.c game/rac4-ntsc/host/mp_front_servers.c
          game/rac4-ntsc/host/mp_front_link.c game/rac4-ntsc/host/mp_front_person.c
          game/rac4-ntsc/host/mp_front_tab.c game/rac4-ntsc/host/mp_front_words.c
          game/rac4-ntsc/host/mp_front_create.c game/rac4-ntsc/host/mp_front_filter.c
          game/rac4-ntsc/host/mp_front_letters.c game/common/lib/mp_server.c game/common/lib/mp_staff.c
          game/common/lib/mp_listing.c game/common/lib/mp_ladder.c game/common/lib/mp_hub.c
          game/common/lib/mp_talk.c game/common/lib/mp_pings.c game/common/lib/mp_front_people.c
          game/common/lib/mp_front_settings.c game/common/lib/mp_filter_rows.c game/common/lib/mp_known.c
          game/common/lib/mp_rules.c game/common/lib/mp_status.c game/common/lib/mp_text.c
          game/common/lib/mp_ui.cpp runtime/ps2float.cpp common/ps2_float.cpp
  INCLUDES game/rac4-ntsc/host game/common/include runtime/include game/common "${PROJECT_SOURCE_DIR}"
           "${PROJECT_SOURCE_DIR}/../sdk/include"
  DEFINITIONS MP_ROOM_LIMIT=24
  LIBS openrac_mpui openrac_words openrac_common openrac_transport MbedTLS::mbedtls Threads::Threads)
