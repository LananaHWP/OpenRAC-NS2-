# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Deadlocked's room catalogue, without a game or a disc."""
import json
import re
import unittest
from pathlib import Path

GAME = Path(__file__).resolve().parents[1] / "game/rac4-ntsc"
WIDE = json.loads((GAME / "mp/wide.json").read_text())
EDITS = [line.split("\t") for line in (GAME / "mp/wide_c.tsv").read_text().splitlines()
         if line and not line.startswith("#")]


class Rooms(unittest.TestCase):
    def test_table_numbers(self):
        header = (GAME / "host/mp_wide.h").read_text()
        tables = re.findall(r"^    X\((\w+),", header, re.M)
        self.assertEqual(tables, list(WIDE["storage"]))
        specials = re.findall(r"^    WIDE_(\w+)", header, re.M)
        self.assertEqual(tables + specials, WIDE["tables"])

    def test_random_picks(self):
        # The spawn loop is named after its C in level 0. Its map copy is at 00624090.
        self.assertIn("bound", WIDE["functions"].get("func_L00_006FCB68", "").split("; "))
        # The two scans in 00541B68 are comparisons. The random pick is an argument.
        self.assertIn(["func_00541B68", "bound", "func_00472560(10)"], EDITS)
        self.assertIn(["func_00544548", "not bound", "j < 9"], EDITS)

    def test_new_match(self):
        # The record reset counts down from the last index, outside a for initializer.
        self.assertIn(["func_0015E718", "bound", "i = 9"], EDITS)
        for name, column in (("func_0015E718", "NET_RECORDS"),
                             ("func_L00_0075C110", "NET_SAVED")):
            rules = WIDE["functions"][name].split("; ")
            self.assertIn("bound", rules)
            self.assertIn("ea " + column, rules)

    def test_kill_text(self):
        # 00541060 indexes the 26 variants from 00519958, independently of the players.
        for name, storage in WIDE["storage"].items():
            if name.startswith("COLOR_"):
                self.assertNotRegex(storage, "003DDA40|00397F60")


if __name__ == "__main__":
    unittest.main()
