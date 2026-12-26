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
    "coop_weapon": "void * coop_weapon(void *, int)",
    "coop_start": "void * coop_start(void *, int)",
    "coop_limit": "int coop_limit(int)",
    "coop_forget": "int coop_forget(void *, void *, int)",
    "coop_progress": "void coop_progress(void)",
    "coop_history": "void *coop_history(void *, int)",
    "coop_level": "void coop_level(void)",
}

EDITS = {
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
         "func_00453718(dest, src, n); if (dest == (u8 *)0x171B40) coop_progress();"),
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
    "L00_00664CB8": [
        ('func_005BCAE0(&D_307B30, 0, 0x470);', 'func_005BCAE0(&D_307B30, 0, 0x470); coop_level();'),
    ],
}


def path_for(name: str) -> str:
    folder = "overlays/shared" if name.startswith("L") else "game"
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
