# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Deadlocked campaign accesses in the address view.

The same C runs at different addresses in each level. Pass its own relocated base to a
small host import. This also handles local pvars and computed pointers, which have no
single address in the multiplayer table catalogue. Require every edit to match.
"""
from __future__ import annotations

import re

IMPORTS = {
    "coop_bag": "int coop_bag(void *, int, void *, int)",
    "coop_held": "void * coop_held(void *, int)",
    "coop_pickup": "void * coop_pickup(void *, int)",
    "coop_other": "int coop_other(void *, int, int)",
    "coop_turrets": "void * coop_turrets(void *, int)",
    "coop_clear_turrets": "void coop_clear_turrets(void *)",
    "coop_release": "void coop_release(void *, int)",
    "coop_candidate": "int coop_candidate(void *, int, int)",
    "coop_lost": "int coop_lost(void *)",
    "coop_ratio": "void * coop_ratio(void *, int)",
    "coop_clear_ratios": "void coop_clear_ratios(void *)",
    "coop_vital": "void * coop_vital(void *, int)",
    "coop_sample": "void coop_sample(void *)",
    "coop_damaged": "int coop_damaged(void *)",
    "coop_credit": "void coop_credit(void *, int)",
    "coop_results": "void coop_results(void *)",
    "coop_clear_kills": "void coop_clear_kills(void)",
    "coop_winner": "int coop_winner(void *, int)",
    "coop_kill_text": "int coop_kill_text(void *)",
    "coop_stats": "void * coop_stats(void *, int)",
    "coop_stat_slot": "int coop_stat_slot(int)",
    "coop_compare": "void coop_compare(void)",
    "coop_changed": "int coop_changed(int, int)",
    "coop_sum": "int coop_sum(void *)",
    "coop_backup": "void coop_backup(int)",
    "coop_weapon": "void * coop_weapon(void *, int)",
    "coop_start": "void * coop_start(void *, int)",
    "coop_limit": "int coop_limit(int)",
    "coop_forget": "int coop_forget(void *, void *, int)",
    "coop_progress": "void coop_progress(void)",
    "coop_history": "void *coop_history(void *, int)",
    "coop_prepare": "void coop_prepare(void)",
    "coop_level": "void coop_level(void)",
    "coop_page_hero": "int coop_page_hero(int)",
    "coop_extra_up": "int coop_extra_up(void)",
    "coop_slot_of": "int coop_slot_of(void *)",
    "coop_slot_in": "int coop_slot_in(int, int)",
    "coop_hunted": "int coop_hunted(void)",
    "coop_nearest": "int coop_nearest(void *)",
    "coop_boss": "int coop_boss(void *)",
    "coop_pad_row": "void *coop_pad_row(void *, int)",
    "coop_bolt_row": "void *coop_bolt_row(void *, int)",
}

EDITS = {
    "L01_004AF358": [
        ("        do {", "        if (!coop_bag(p, i, q, 0)) do {"),
        ("p->f80[i]", "*(s32 *)coop_held(p, i)"),
        ("p->f88[i]", "*(s32 *)coop_pickup(p, i)"),
    ],
    "L01_004AF1F0": [
        ("(s32 *)(linked + 0x88) + i", "coop_pickup(linked, i)"),
    ],
    "L01_004AF530": [
        ("if (d->f88[idx] != -1)", "if (coop_pickup(d, idx) && d->f88[idx] != -1)"),
        ("d->f88[idx]", "*(s32 *)coop_pickup(d, idx)", 3),
        ("if (func_00547EC8(p->f26E4, item))",
         "if (!coop_limit(0) || !coop_other(d, idx, item)) { if (func_00547EC8(p->f26E4, item))"),
        ("func_00547DC8(p->f26E4, item, 0);", "func_00547DC8(p->f26E4, item, 0); }"),
    ],
    "L01_004AF620": [
        ("linked = arg0->fAC;", "linked = arg0->fAC; if (!coop_pickup(linked, arg1)) return;"),
        ("linked->f88[alt] == arg2", "coop_other(linked, arg1, arg2)"),
        ("linked->f88[alt] != linked->f88[arg1]", "!coop_other(linked, arg1, linked->f88[arg1])"),
        ("linked->f88[arg1]", "*(s32 *)coop_pickup(linked, arg1)", 4),
        ("    s32 alt;", ""),
        ("    alt = (arg1 ^ 1) & 1;", ""),
    ],
    "L01_004AF7E0": [
        ("for (j = 0x1F; j >= 0; j--)", "if (!coop_bag(linked, i, q, 1)) for (j = 0x1F; j >= 0; j--)"),
        ("*(s32 *)((u32)slots + (i << 2))", "*(s32 *)coop_held(linked, i)"),
    ],
    "L01_00507260": [
        ("vars->f738 = 0;", "vars->f738 = 0; coop_clear_turrets(&vars->f734);"),
    ],
    "L01_0050EA18": [
        # Keep the two frame slots and the scoring loop. Read later candidates directly.
        ("for (i = 0; i < 2; i++) {",
         "for (s32 pass = 0; pass < (coop_limit(0) ? 2 : 1); pass++) "
         "for (i = 0; i < coop_limit(2); i++) {"),
        ("d->count[i] < 2", "coop_candidate(d->count, i, pass)"),
        ("Player *p = players[i];", "Player *p = i < 2 ? players[i] : func_00510BE8(i);"),
        ("if (!(p->f2E20", "if (p && !(p->f2E20"),
        ("p2 = players[i];", "p2 = p;"),
        ("d->count[i]++;", "(*(s32 *)coop_turrets(d->count, i))++;"),
    ],
    "L01_0050D520": [
        ("if (target == 0) {", "if (coop_limit(0)) { coop_release(&owner->f734, target); } else if (target == 0) {"),
        ("vars->f47C != 0 && vars->f47C != 1", "(u32)vars->f47C >= (u32)coop_limit(2)"),
        ("if (D_003660F8[vars->f47C] == NULL) {",
         "if (D_003660F8[vars->f47C] == NULL || coop_lost(D_003660F8[vars->f47C])) {"
         " if (coop_limit(0)) { release(moby, vars->f47C); vars->f47C = -1; }"),
    ],
    "L15_004D91F0": [
        ("vars->f1BC = 0;", "vars->f1BC = 0; coop_clear_ratios((u8 *)vars + 0x258);"),
    ],
    "L15_004D97B8": [
        ("for (i = 0, p = D_00362C38[0]; i < 10; i++, p = D_00362C38[i]) {",
         "for (i = 0; i < coop_limit(10); i++) { p = D_00362C38[i];"),
        ("if (i >= 3)", "if (i >= coop_limit(3))"),
        ("s->f258[i]", "*(f32 *)coop_ratio(s->f258, i)", 3),
        ("s->f258[1] = 0.0f;", "s->f258[1] = 0.0f; coop_clear_ratios(s->f258);"),
    ],
    "L01_00497790": [
        ("*(f32 *)(sub + 0xC) = *(f32 *)((u8 *)func_006658C0(1) + 0x2E20);",
         "*(f32 *)(sub + 0xC) = *(f32 *)((u8 *)func_006658C0(1) + 0x2E20); coop_sample(sub + 8);"),
    ],
    "L01_00497878": [
        ("s0->fC = *(f32 *)((u8 *)func_006658C0(1) + 0x2E20);",
         "s0->fC = *(f32 *)((u8 *)func_006658C0(1) + 0x2E20); coop_sample(&s0->f8);"),
    ],
    "L01_00497A98": [
        ("func_00510BE8(1)->f2E20 < vars->fC",
         "func_00510BE8(1)->f2E20 < vars->fC || coop_damaged(&vars->f8)"),
    ],
    "L01_0049A8F0": [
        ("v->unk1C = func_00510BE8(1)->unk2E20;",
         "v->unk1C = func_00510BE8(1)->unk2E20; coop_sample(&v->unk18);"),
    ],
    "L01_0049A7E8": [
        ("v->unk1C = func_006658C0(1)->unk2E20;",
         "v->unk1C = func_006658C0(1)->unk2E20; coop_sample(&v->unk18);"),
    ],
    "L01_0049A9C0": [
        ("for (j = 0, player = D_003660F8[0]; j < 10; player = D_003660F8[++j]) {\n"
         "                if (player != NULL &&\n                    state->f18[j]",
         "for (j = 0; j < coop_limit(10); ++j) { player = D_003660F8[j];\n"
         "                if (player != NULL &&\n                    *(f32 *)coop_vital(state->f18, j)"),
    ],
    "004FC6F0": [
        ("func_00472560(2) : 0", "func_00472560(coop_limit(2)) : 0"),
        ("D_00329B00.fC[idx]++;", "coop_credit(D_00329B00.fC, idx);"),
    ],
    "L01_0064F6C8": [
        ("func_L00_005BCAE0(&D_359440, 0, 0x74);",
         "func_L00_005BCAE0(&D_359440, 0, 0x74); coop_clear_kills();"),
    ],
    "004FC160": [
        ("*(State *)state = D_00329B00;", "*(State *)state = D_00329B00; coop_results(state);"),
    ],
    "004B4348": [
        ("s2 = func_004989C0(1, 0);", "s2 = func_004989C0(coop_winner(&D_003096A8.f14, 1), 0);"),
        ("s2 = func_004989C0(0, 0);", "s2 = func_004989C0(coop_winner(&D_003096A8.f14, 0), 0);"),
        ("? 0x3474 : 0x1336", "&& !coop_limit(0) ? 0x3474 : 0x1336"),
        ("0x32, 0x3475);", "0x32, coop_limit(0) ? 0x1336 : 0x3475);"),
    ],
    "004B2C28": [
        ("func_0011D920(p + 8,", "if (!coop_kill_text(p)) func_0011D920(p + 8,"),
    ],
    "004D64F0": [
        ("total_ += D_0020B480[1].field;",
         "total_ += D_0020B480[1].field + coop_sum(&D_0020B480[0].field);"),
    ],
    "L15_004EC300": [
        ("func_L00_005BCBF0(save7, D_20B480, 0x540);",
         "func_L00_005BCBF0(save7, D_20B480, 0x540); coop_backup(0);"),
        ("func_L00_005BCBF0(D_20B480, save7, 0x540);",
         "func_L00_005BCBF0(D_20B480, save7, 0x540); coop_backup(1);"),
    ],
    "L01_00498D70": [
        ("D_0039DEA8 = *b;", "D_0039DEA8 = *b; coop_compare();"),
    ],
    "L01_00497EC0": [
        ("< s->previous[1]", "< s->previous[1] || coop_damaged(s->previous)"),
        # Retain the disc's first pair, object tests, and type vs group distinction.
        ("!= liveTotal(1)", "!= liveTotal(1) || coop_changed(0, 0)"),
        ("!= liveOther(1)", "!= liveOther(1) || coop_changed(16, 16)"),
        ("!= liveType(1, i)", "!= liveType(1, i) || coop_changed(0xB4 + 4*i, 0xB4 + 4*i)"),
        ("!= liveType(1, s->exclude)",
         "!= liveType(1, s->exclude) || coop_changed(0xB4 + 4*s->exclude, 0xB4 + 4*s->exclude)"),
        ("!= liveGroup(1, i)", "!= liveGroup(1, i) || coop_changed(0x218 + 4*i, 0x218 + 4*i)", 2),
        ("== liveType(1, s->type)",
         "== liveType(1, s->type) && !coop_changed(0xB4 + 4*s->type, 0xB4 + 4*s->type)"),
        ("== liveGroup(1, s->group)",
         "== liveGroup(1, s->group) && !coop_changed(0x218 + 4*s->type, 0x218 + 4*s->group)"),
    ],
    "L00_006E8DC8": [
        ("D_00220690[hero->f2FEA] = hero->f2318;",
         "s32 *item = coop_weapon(D_00220690, hero->f2FEA); if (item) *item = hero->f2318;"),
    ],
    "00511608": [
        ("D_00171B40.f27[hero->f2F10]", "*(u8 *)coop_start(D_00171B40.f27, hero->f2F10)", 2),
        ("if (D_0021EDD4 != 1 && *(u8 *)coop_start",
         "if (D_0021EDD4 != 1 && coop_start(D_00171B40.f27, hero->f2F10) && *(u8 *)coop_start"),
    ],
    "00516C30": [
        ("D_00171B40.f27[hero->f2F10] = hero->f24B0[0];",
         "u8 *start = coop_start(D_00171B40.f27, hero->f2F10); if (start) *start = hero->f24B0[0];"),
    ],
    "005271E8": [
        ("if (*var_s2 == var_s1[2])",
         "if (!coop_forget(&D_00220D70, base + 0x27, var_s1[2]) && *var_s2 == var_s1[2])"),
        ("if (var_s1[0] == var_s1[2])", "if (coop_limit(0) == 0 && var_s1[0] == var_s1[2])"),
    ],
    "L01_00690CF8": [
        ("*r = k;", "*(s32 *)coop_weapon(&D_00220810, i) = k;"),
        ("D_171B67[i] = k;", "*(u8 *)coop_start(D_171B67, i) = k;"),
        ("++r;", "if (i >= coop_limit(10)) break; ++r;"),
        ("while (i < 10);", "while (i < coop_limit(10));"),
    ],
    "00468E58": [
        ("func_00453718(dest, src, n);",
         "func_00453718(dest, src, n); if (table[i].tag == 39) coop_progress();"),
    ],
    "L00_005DC9A8": [
        ('(*(s32 *)(arg0 + 0x2F10) * 0x110 + D_00247C80)',
         'coop_history(D_00247C80, *(s32 *)(arg0 + 0x2F10))'),
        ('Entry *e = r->e;', 'if (!r) return; Entry *e = r->e;'),
    ],
    "L00_005DCC30": [
        ('((*(s32 *)(arg0 + 0x2F10) * 0x110) + D_L00_00247C80);',
         'coop_history(D_L00_00247C80, *(s32 *)(arg0 + 0x2F10)); if (!ptr2) return 0;'),
    ],
    "00464980": [
        ("func_00453608(D_003367B8, 0, sizeof(s32));",
         "func_00453608(D_003367B8, 0, sizeof(s32)); coop_prepare();"),
    ],
    "L00_00664CB8": [
        ('func_005BCAE0(&D_307B30, 0, 0x470);', 'func_005BCAE0(&D_307B30, 0, 0x470); coop_level();'),
    ],
    # The heroes share their weapons: a kill pays no more of them than with two.
    "004729D8": [
        ("for (i = first; !none && i < D_0021DDA4[0]; i++) {",
         "for (i = first; !none && i < D_0021DDA4[0] && (i < first + 2 || (u32)(weapon - 2) >= 18); i++) {"),
    ],
    # More health for all comes with all their health.
    "L00_006D1EF8": [
        ("func_L00_00573220(D_00343E7C[0]);",
         "func_L00_00573220(D_00343E7C[0]);\n"
         "                for (s32 i = 2; i < coop_limit(0); i++) func_L00_00573220(D_00343E7C[i - 1]);"),
    ],
    # The levels' own rules for the second hero (host/coop_rules.c).
    "0046B5B8": [
        ('            table += hero->f2F10;', '            table = coop_history(D_00242080, hero->f2F10);'),
    ],
    "005185D0": [
        ('            func_00496F10(1, D_00171B40.f1E + 1);', '            for (s32 i = 1; i < coop_limit(2); i++) func_00496F10(i, D_00171B40.f1E + 1);'),
    ],
    "L01_004E0558": [
        ('D_003660F8[1]->health <= 0.0f)', 'D_003660F8[1]->health <= 0.0f && !coop_extra_up())'),
    ],
    "L01_004E2FD8": [
        ('*(f32 *)(D_003660F8[1] + 0x2E20) <= f20)', '*(f32 *)(D_003660F8[1] + 0x2E20) <= f20 && !coop_extra_up())'),
    ],
    "L01_00504D48": [
        ('D_003660F8[1]->health <= 0.0f)', 'D_003660F8[1]->health <= 0.0f && !coop_extra_up())'),
    ],
    "L01_00506848": [
        ('*(f32 *)(D_003660F8[1] + 0x2E20) <= 0.0f)', '*(f32 *)(D_003660F8[1] + 0x2E20) <= 0.0f && !coop_extra_up())'),
    ],
    "L01_00509890": [
        ('*(f32 *)(D_003660F8[1] + 0x2E20) <= 0.0f)', '*(f32 *)(D_003660F8[1] + 0x2E20) <= 0.0f && !coop_extra_up())'),
    ],
    "L01_00509E68": [
        ('*(f32 *)(D_003660F8[1] + 0x2E20) <= 0.0f)', '*(f32 *)(D_003660F8[1] + 0x2E20) <= 0.0f && !coop_extra_up())'),
    ],
    "L01_00503A68": [
        ('D_003660F8[1]', 'D_003660F8[coop_slot_of(vars->target)]', 6),
    ],
    "L05_004D21E8": [
        ('target = D_00363038[1]->moby;', 'target = D_00363038[coop_hunted()]->moby;'),
    ],
    "L05_004D6DC0": [
        ('D_00363038[1]->health <= 0.0f)', 'D_00363038[1]->health <= 0.0f && !coop_extra_up())'),
    ],
    "L05_004DA3E0": [
        ('D_00363038[1]->health <= 0.0f)', 'D_00363038[1]->health <= 0.0f && !coop_extra_up())'),
    ],
    "L15_004D74D0": [
        ('D_00362C38[1]->health <= 0.0f)', 'D_00362C38[1]->health <= 0.0f && !coop_extra_up())'),
    ],
    "L15_004DD590": [
        ('(s32)D_0021E6D8 == 1) {', '(s32)D_0021E6D8 == 1) {\n        if (coop_boss(vars)) return;'),
    ],
    "L15_004E3F40": [
        ('                vars->player = to_first < to_second ? first : second;', '                vars->player = to_first < to_second ? first : second;\n                if (coop_limit(0)) {\n                    vars->player = func_00510BE8(coop_nearest(moby));\n                    vars->target = vars->player->moby;\n                }'),
    ],
    "L06_0049AFE8": [
        ('i < 2', 'i < coop_limit(2)'),
        ('mask == 3', 'mask == (1 << coop_limit(2)) - 1'),
        ('        i = mask & 1;\n        mask = 1;', '        i = coop_slot_in(mask, 0);\n        mask = coop_slot_in(mask, 1);'),
        ('func_00510BE8(mask - i)', 'func_00510BE8(mask)'),
    ],
    "L06_004BF208": [
        ('i < PLAYER_COUNT', 'i < coop_limit(PLAYER_COUNT)'),
        ('mask == 3', 'mask == (1 << coop_limit(PLAYER_COUNT)) - 1'),
        ('inside = (mask ^ 1) & 1;', 'inside = coop_slot_in(mask, 1);'),
        ('last = PLAYER_COUNT - 1;', 'last = coop_slot_in(mask, 0);'),
        ('func_00510BE8(last - inside)', 'func_00510BE8(last)'),
    ],
    "L01_0064EEA8": [
        ('(*(u16 *)D_00171DE0 == 0 ||', '((*(u16 *)D_00171DE0 == 0 && (coop_limit(0) < 3 || D_00171DE0[2] == 0) && (coop_limit(0) < 4 || D_00171DE0[3] == 0)) ||'),
        ('func_L01_0064EE58(1) != 0)', 'func_L01_0064EE58(1) != 0\n                    || (coop_limit(0) > 2 && func_L01_0064EE58(2) != 0) || (coop_limit(0) > 3 && func_L01_0064EE58(3) != 0))'),
    ],
    "L01_003FFC88": [
        ('                *(s16 *)(D_003660F8[1] + 0x41C) = 180;', '                for (s32 slot = 1; slot < coop_limit(2); slot++) *(s16 *)(D_003660F8[slot] + 0x41C) = 180;'),
    ],
    "L01_00400100": [
        ('            D_003660F8[1]->f40A = 1800;\n            D_003660F8[1]->f2FB0 = 4.0f;', '            for (s32 slot = 1; slot < coop_limit(2); slot++) {\n                D_003660F8[slot]->f40A = 1800;\n                D_003660F8[slot]->f2FB0 = 4.0f;\n            }'),
    ],
    # A mission's end clears every hero's sights and messages.
    "L01_003CB160": [
        ("        func_L00_0061E868(1);\n        func_L00_0061E678(1, 0);",
         "        for (s32 slot = 1; slot < coop_limit(2); slot++) {\n"
         "            func_L00_0061E868(slot);\n            func_L00_0061E678(slot, 0);\n        }"),
    ],
    # The third and fourth view's buffers for drawing the ties, half a megabyte each: a campaign level has no room for
    # them (24 ran over the second skin), and the port draws the ties itself. They get the first view's.
    "L00_005D4570": [
        ("            D_00222E58[0] = heap;\n            heap += 0x80000;",
         "            D_00222E58[0] = coop_limit(0) ? (char *)D_0023FF00.f14 : heap;\n"
         "            heap += coop_limit(0) ? 0 : 0x80000;"),
        ("            D_00222E5C[0] = heap;\n            heap += 0x80000;",
         "            D_00222E5C[0] = coop_limit(0) ? (char *)D_0023FF00.f14 : heap;\n"
         "            heap += coop_limit(0) ? 0 : 0x80000;"),
    ],
    # An objective's counter and clock: shown to the second hero, they are shown to the rest.
    "L01_005D7518": [
        ("    return func_L01_005E6178",
         "    if (a1 == 1) for (s32 i = 2; i < coop_limit(2); i++) func_L01_005E6178(i, a2, a3, a4, -1);\n"
         "    return func_L01_005E6178"),
    ],
    "L01_005D74F0": [
        ("    func_005E6028(a0, a1, a2, -1);",
         "    if (a0 == 1) for (s32 i = 2; i < coop_limit(2); i++) func_005E6028(i, a1, a2, -1);\n"
         "    func_005E6028(a0, a1, a2, -1);"),
    ],
    # The bike comes back while any of the others rides.
    "0053F6B0": [
        ("        other = other_player(player);",
         "        other = other_player(player);\n"
         "        for (i = 0; i < coop_limit(0); i++) {\n"
         "            if (&D_00339500[i] != player && may_call(player->f2F50, D_00220DD0, D_0021DDB8, &D_00339500[i])) {\n"
         "                other = &D_00339500[i];\n                break;\n            }\n        }"),
        ("    Player *other;\n\n    if (D_0021EDD4", "    Player *other;\n    s32 i;\n\n    if (D_0021EDD4"),
    ],
    # A page that waits for the partner waits for every hero.
    "0049A438": [
        ("func_0049A3A8(idx == 0)",
         "(func_0049A3A8(idx == 0) && (!coop_limit(0) || (func_0049A3A8(1) && func_0049A3A8(2)"
         " && (coop_limit(0) < 4 || func_0049A3A8(3)))))"),
    ],
    "0049B2F8": [
        ("func_0049B2B8(arg0 == 0)",
         "(func_0049B2B8(arg0 == 0) && (!coop_limit(0) || (func_0049B2B8(1) && func_0049B2B8(2)"
         " && (coop_limit(0) < 4 || func_0049B2B8(3)))))"),
    ],
    # The controls page: the first hero's, or another's.
    "004B8158": [
        ("(D_0021F840 != 1)", "(coop_page_hero(D_0021F840))"),
    ],
    "004B83C8": [
        ("? D_0021F840 != 1", "? coop_page_hero(D_0021F840)"),
    ],
    "004B84D0": [
        ("(D_0021F840 != 1)", "(coop_page_hero(D_0021F840))"),
    ],
    "004B85D8": [
        ("(D_0021F840 != 1)", "(coop_page_hero(D_0021F840))"),
    ],
    "004B8788": [
        ("(D_0021F840 != 1)", "(coop_page_hero(D_0021F840))"),
    ],
    # The bolts, whose panel with the multiplier only the campaign's HUD has: two rows on the disc.
    "004AD7E0": [
        ("func_00453608(&D_3091A0, 0, 0xA0);", "func_00453608(&D_3091A0, 0, 0xA0);"
         "\n    for (s32 i = 2; i < coop_limit(2); i++) func_00453608(coop_bolt_row(&D_3091A0, i), 0, 0x50);"),
    ],
    "004AD868": [
        ("(D_3091A0 + (arg0 * 0x50))", "coop_bolt_row(D_3091A0, arg0)"),
    ],
    "L00_006356E8": [  # the levels' own C of 004AD868
        ("(D_0030EFA0 + (arg0 * 0x50))", "coop_bolt_row(D_0030EFA0, arg0)"),
    ],
    "004AD888": [
        ("func_00505B20() * 0x50;", "func_00505B20();"),
        ("(char *)D_3091A0 + idx", "coop_bolt_row(D_3091A0, idx)"),
    ],
    "004AD918": [
        ("(u8 *)D_003091A0 + func_00505B20() * 0x50", "coop_bolt_row(D_003091A0, func_00505B20())"),
    ],
    "004ADDE0": [
        ("&D_3091A0[arg0]", "(St_4ADDE0 *)coop_bolt_row(D_3091A0, arg0)"),
        ("extern u8 D_0021F710[];", "extern u8 D_0021F710[];\nextern s32 func_0011D920(s8 *arg0, s8 *arg1, ...);"),
    ],
    "004ADA00": [
        ("&D_003091A0[func_00505B20()]", "(State *)coop_bolt_row(D_003091A0, func_00505B20())"),
    ],
    "004ADA88": [
        ("&D_003091A0[func_00505B20()]", "(State *)coop_bolt_row(D_003091A0, func_00505B20())"),
    ],
    "004ADC10": [
        ("&D_003091A0[func_00505B20()]", "(State *)coop_bolt_row(D_003091A0, func_00505B20())"),
    ],
    "004ADE58": [
        ("&D_003091A0[func_00505B20()]", "(State *)coop_bolt_row(D_003091A0, func_00505B20())"),
    ],
    # The four weapons beside the pad's cross, which only the campaign's HUD has: two rows on the disc.
    "004AE190": [
        ("i < 2", "i < coop_limit(2)"),
        ("D_003092A0[i].", "((Group *)coop_pad_row(D_003092A0, i))->", 4),
    ],
    "004AE280": [
        ("(u8 *)&D_3092A0 + (arg0 * 0x64)", "(u8 *)coop_pad_row(&D_3092A0, arg0)"),
    ],
    "004AE2A0": [
        ("D_003092A0 + ctx * 0x64", "(u8 *)coop_pad_row(D_003092A0, ctx)"),
    ],
    "004AE448": [
        ("D_003092A0 + ctx * 0x64", "(u8 *)coop_pad_row(D_003092A0, ctx)"),
    ],
    "004AE708": [
        ("address(address((u32)D_003092A0, (u32)context * 0x64), 8)",
         "address((u32)coop_pad_row(D_003092A0, context), 8)"),
    ],
    "004AE778": [
        ("D_003092A0 + func_00505B20() * 0x64", "(u8 *)coop_pad_row(D_003092A0, func_00505B20())"),
    ],
    "004AE910": [
        ("D_003092A0 + func_00505B20() * 0x64", "(u8 *)coop_pad_row(D_003092A0, func_00505B20())"),
    ],
    "004AEBF8": [
        ("D_003092A0 + func_00505B20() * 0x64", "(u8 *)coop_pad_row(D_003092A0, func_00505B20())"),
    ],
    "004AEE80": [
        ("&D_003092A0[r]", "(Hud *)coop_pad_row(D_003092A0, r)"),
    ],
    "004AF168": [
        ("    p[29] = b | 1;",
         "    p[29] = b | 1;\n"
         "    for (s32 i = 2; i < coop_limit(2); i++) ((s32 *)coop_pad_row(p, i))[4] |= 1;"),
    ],
    "004AF280": [
        ("&D_003092A0[idx]", "(S4AF280_A *)coop_pad_row(D_003092A0, idx)"),
    ],
    "004AF338": [
        ("&D_003092A0[player]", "(HudRecord *)coop_pad_row(D_003092A0, player)"),
    ],
    "004AF508": [
        ("D_003092A0[player].", "((D_003092A0_t *)coop_pad_row(D_003092A0, player))->", 2),
    ],
}


for unit, totals in (("004FC6F0", "D_00329B00"), ("L01_004FA678", "D_00359440")):
    for who, count in (("pl->f2F10", 1), ("other->f2F10", 2), ("0", 1)):
        EDITS.setdefault(unit, []).append(
            (f"{totals}.fC[{who}]++;", f"coop_credit({totals}.fC, {who});", count))


# Only the guards paired with writes to these rows. Several units use a different
# name for the same 2A0-byte layout.
for unit, index, kind, guards, writes in (
    ("00415F40", "idx", "Stats", 2, 2),
    ("004FC6F0", "idx", "Stats", 4, 6),
    ("005185D0", "hero->index", "PlayerStat", 1, 1),
    ("00519958", "hero->index", "PlayerStat", 1, 1),
    ("005274A0", "p->f2F10", "PlayerStats", 1, 1),
    ("L00_006E9E28", "hero->f2F10", "Stats", 2, 2),
    ("L01_003D2D68", "p->index", "Stats", 1, 1),
    ("L01_003D7900", "player->index", "Stats", 1, 1),
    ("L01_003E85C8", "player", "PlayerStat", 2, 2),
    ("L01_003F3928", "index", "Stats", 2, 2),
    ("L01_00406F30", "player", "Stats", 2, 2),
    ("L01_0040E5B8", "index", "Stats", 2, 2),
    ("L01_00415060", "player", "Stats", 2, 2),
    ("L01_00425200", "player->index", "Stats", 1, 1),
    ("L01_0044ECC0", "i", "Stats", 4, 4),
    ("L01_004FA678", "idx", "Stats", 4, 6),
):
    EDITS.setdefault(unit, []).extend([
        (f"{index} < 2)", f"coop_stat_slot({index}))", guards),
        (f"D_0020B480[{index}].", f"(({kind} *)coop_stats(D_0020B480, {index}))->", writes),
    ])


def path_for(name: str) -> str:
    folder = "overlays/shared" if name.startswith("L") else "game"
    if name in ("L15_004D91F0", "L15_004D97B8", "L15_004D74D0", "L15_004E3F40"):
        folder = "overlays/l15_control_level"
    if name in ("L05_004D21E8", "L05_004D6DC0", "L05_004DA3E0"):
        folder = "overlays/l05_dark_cathedral"
    if name in ("L01_00507260", "L01_0050EA18", "L01_0050D520", "L01_004E0558", "L01_004E2FD8",
                "L01_00503A68", "L01_00504D48", "L01_00506848", "L01_00509890", "L01_00509E68"):
        folder = "overlays/l01_dreadzone_station"
    return f"src/{folder}/{name}.c"


FILES = {path_for(name): edits for name, edits in EDITS.items()}


def redirect(path: str, text: str) -> str:
    if path not in FILES:
        return text
    for edit in FILES[path]:
        old, new, *count = edit
        if text.count(old) != (count or [1])[0]:
            raise ValueError(f"{path}: campaign access changed: {old!r}")
        text = text.replace(old, new)
    names = sorted(set(re.findall(r"\b(coop_\w+)\(", text)))
    decl = " ".join(f"extern {IMPORTS[name]};" for name in names)
    return text.replace("\n\n", f"\n{decl}\n", 1) if "\n\n" in text else decl + "\n" + text
