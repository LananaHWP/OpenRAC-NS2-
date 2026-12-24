// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
// What mbedTLS asks of the platform on Switch 2 (mbedtls_config_switch2.h).
#include <stddef.h>
#include <time.h>

#include <switch.h>

#include <mbedtls/platform_time.h>

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen);

int mbedtls_hardware_poll(void* data, unsigned char* output, size_t len, size_t* olen) {
    static int ready;
    (void)data;
    *olen = 0;
    if (!ready) {
        if (R_FAILED(csrngInitialize())) {
            return -0x003C;  // MBEDTLS_ERR_ENTROPY_SOURCE_FAILED
        }
        ready = 1;
    }
    if (R_FAILED(csrngGetRandomBytes(output, len))) {
        return -0x003C;
    }
    *olen = len;
    return 0;
}

mbedtls_ms_time_t mbedtls_ms_time(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return (mbedtls_ms_time_t)time(NULL) * 1000;
    }
    return (mbedtls_ms_time_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}
