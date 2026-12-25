/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Plays an online match with no menu and nobody there, for a test on this computer: off unless
 * OPENRAC_RAC4_MP_PLAY is set. The menus use mp_net.h and mp_match.h just as this does. */
#ifndef OPENRAC_RAC4_MP_PROBE_H
#define OPENRAC_RAC4_MP_PROBE_H

/* Each frame, from net_update's wrap. */
void rac4_mp_probe(void);

#endif
