// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
// mbedTLS on Switch 2, added to its default configuration. The console is neither Unix nor
// Windows: its random bytes come from the system's csrng service and its milliseconds from the
// monotonic clock (mbedtls_switch2.c). The port brings its own sockets and timers.
#undef MBEDTLS_NET_C
#undef MBEDTLS_TIMING_C
#define MBEDTLS_NO_PLATFORM_ENTROPY
#define MBEDTLS_ENTROPY_HARDWARE_ALT
#define MBEDTLS_PLATFORM_MS_TIME_ALT
