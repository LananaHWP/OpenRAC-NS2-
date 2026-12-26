// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
// OpenRAC on Switch 2: newlib's <sys/types.h>, without its BSD macros `quad` and `physadr`, which
// would rename the port's own `quad` members and functions wherever the header comes in late.
// No include guard: newlib's has one, and a partial include (__need_inttypes) must not stop the full one.
#include_next <sys/types.h>
#undef quad
#undef physadr
