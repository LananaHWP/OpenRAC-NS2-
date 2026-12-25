# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Tests for copy_tables_rac4.py on programs made up here: no disc and no decompilation.

    python3 -m unittest port/tools/hostgen/test_copy_tables_rac4.py
"""
from __future__ import annotations

import contextlib
import io
import json
import struct
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parent))

import copy_tables_rac4 as tables  # noqa: E402

NOP, JR_RA, GP = 0, 0x03E00008, 0x0022597F
MAIN, FRONT = tables.MAIN, tables.rac4_view.FRONT_END


def jal(target: int) -> int:
    return 0x0C000000 | target >> 2


def j(target: int) -> int:
    return 0x08000000 | target >> 2


def load(address: int) -> tuple[int, int]:
    """lui $3 / lw $2: the global at ADDRESS."""
    high = (address + 0x8000) >> 16
    return 0x3C030000 | high, 0x8C620000 | address & 0xFFFF


def code(size: int, *words: int) -> bytes:
    return struct.pack(f"<{size // 4}I", *words, *(NOP,) * (size // 4 - len(words)))


# Level 1 and level 2 have every function; the main image has those named without a level.
PROGRAMS = {
    MAIN: [(0x400000, code(8, j(0x403000), NOP)), (0x400100, code(16, jal(0x400000), NOP, JR_RA, NOP)),
           (0x400200, code(80, jal(0x403000), NOP, *load(0x21E500), JR_RA, NOP)),
           (0x403000, code(64, JR_RA)), (0x403100, code(64, JR_RA, 0x24020001))],
    1: [(0x500000, code(8, j(0x503000), NOP)), (0x500100, code(16, jal(0x500000), NOP, JR_RA, NOP)),
        (0x500200, code(80, jal(0x503000), NOP, *load(0x21E700), JR_RA, NOP)),
        (0x500300, code(80, *load(0x21E800), *load(0x21E800), JR_RA, NOP)),
        (0x500400, code(8, j(0x503008), NOP)),
        (0x503000, code(64, JR_RA)), (0x503100, code(64, JR_RA, 0x24020001))],
    # Level 2's wrapper goes to the other leaf, and one global of level 1 is two here.
    2: [(0x600000, code(8, j(0x603100), NOP)), (0x600100, code(16, jal(0x600000), NOP, JR_RA, NOP)),
        (0x600200, code(80, jal(0x603100), NOP, *load(0x21E900), JR_RA, NOP)),
        (0x600300, code(80, *load(0x21EA00), *load(0x21EB00), JR_RA, NOP)),
        (0x600400, code(8, j(0x603008), NOP)),
        (0x603000, code(64, JR_RA)), (0x603100, code(64, JR_RA, 0x24020001))],
    FRONT: [(0x700200, code(80, jal(0x703000), NOP, *load(0x21E600), JR_RA, NOP)), (0x703000, code(64, JR_RA))],
}


def row(name: str, size: int, *places: str) -> str:
    return "\t".join([name, "main", str(size), "-", "0", str(len(places)), ",".join(places)])


CATALOGUE = [
    row("func_00400000", 8, "01:00500000", "02:00600000"),
    row("func_00400100", 16, "01:00500100", "02:00600100"),
    row("func_00400200", 80, "01:00500200", "02:00600200"),
    row("func_L01_00500300", 80, "01:00500300", "02:00600300"),
    row("func_L01_00500400", 8, "01:00500400", "02:00600400"),
    row("func_00403000", 64, "01:00503000", "02:00603000"),
    row("func_00403100", 64, "01:00503100", "02:00603100"),
]
MAIN_CODE = {0x400000: 8, 0x400100: 16, 0x400200: 80, 0x403000: 64, 0x403100: 64}


class CopyTables(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as tmp:
            source, game = Path(tmp) / "decomp", Path(tmp) / "game"
            files = {
                "config/us/functions.tsv": "\n".join(CATALOGUE),
                "config/us/frontend_pairs.tsv": "func_FB_00700200\tfunc_00400200\nfunc_FB_00703000\tfunc_00403000",
                "config/us/inventory.tsv": "\n".join(
                    [f"main\t.text\t{at:08X}\t{size}\tfunction" for at, size in MAIN_CODE.items()]
                    + ["frontbin\t.text\t00700200\t80\tfunction", "frontbin\t.text\t00703000\t64\tfunction"]),
                # The one C of func_00400200 is the front end's copy.
                "config/us/map.tsv": "func_FB_00700200\tsrc/frontbin/FB_00700200.c\tmatch\tfunc_FB_00700200\t-\t100.00\n"
                                     "func_L01_00500300\tsrc/overlays/L01_00500300.c\tmatch\tfunc_L01_00500300\t-\t100.00",
                # A file named after level 1 that says one global of level 2's code, and a record's start.
                "src/overlays/L01_00500300.c": "extern int D_0021EB00, D_L01_0021E7F0, D_0021F000;",
                "src/frontbin/FB_00700200.c": "extern int D_FB_0021E600; int func_FB_00700200(void) { return D_FB_0021E600; }",
            }
            for name, text in files.items():
                (source / name).parent.mkdir(parents=True, exist_ok=True)
                (source / name).write_text(text + "\n", encoding="utf-8")
            game.mkdir()
            (game / "hostgen.json").write_text(json.dumps({"relocate": [0x21E180, 0x780000], "asm": {"gp": hex(GP)}}))
            levels = {level: programs for level, programs in PROGRAMS.items() if level not in (MAIN, FRONT)}
            with mock.patch.object(tables, "level_programs", lambda folder: levels), \
                    mock.patch.object(tables, "elf_sections", lambda p: PROGRAMS[MAIN if p.name == "main.elf" else FRONT]), \
                    mock.patch.object(sys, "argv", ["x", "--source", str(source), "--game", str(game / "hostgen.json")]), \
                    contextlib.redirect_stderr(io.StringIO()):
                tables.main()
            cls.rows = {path.stem: [line.split("\t") for line in path.read_text().splitlines() if not line.startswith("#")]
                        for path in (game / "tables").glob("*.tsv")}

    def test_a_wrapper_is_split_by_the_function_it_jumps_to_and_so_is_its_caller(self):
        self.assertEqual(self.rows["split_places"], [["func_00400000", "func_L02_00600000", "02:00600000"],
                                                     ["func_00400100", "func_L02_00600100", "02:00600100"]])

    def test_no_wrapper_is_left_whose_copies_call_different_functions(self):
        self.assertEqual(self.rows["variant_callees"], [])

    def test_a_larger_function_keeps_its_copies_and_lists_the_calls_that_differ(self):
        # Caller, callee, home, canon, size, own, the main image's, words: a row for each callee.
        self.assertEqual([r for r in self.rows["call_copies"] if r[0] == "func_00400200"],
                         [["func_00400200", "func_00403000", "1", "00500200", "80", "00503000", "00403000", "0"],
                          ["func_00400200", "func_00403100", "2", "00600200", "80", "00603100", "00403000", "0"]])

    def test_a_global_that_is_two_in_another_level_is_listed(self):
        self.assertEqual([r for r in self.rows["data_copies"] if len(r) == 2], [["func_L01_00500300", "0021E800"]])

    def test_the_globals_of_a_function_with_only_the_front_ends_c_are_the_front_ends(self):
        # And one the C names after another level's code is that level's: func_L01_00500300's.
        self.assertEqual([r for r in self.rows["data_copies"] if len(r) == 4],
                         [["func_L01_00500300", "0021EB00", "2", "0021EB00"],
                          ["func_L99_00700200", "0021E600", "99", "0021E600"]])

    def test_a_jump_inside_the_function_is_no_call(self):
        self.assertEqual(tables.callees(0x1000, (jal(0x2000), j(0x1008), j(0x3000), JR_RA)), [0x2000, 0x3000])


if __name__ == "__main__":
    unittest.main()
