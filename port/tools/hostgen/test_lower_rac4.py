# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Tests for the statements and addresses lower.py reads for Deadlocked's C: each made-up program is
translated, built and run. No disc and no decompilation.

    python3 -m unittest port/tools/hostgen/test_lower_rac4.py
"""
from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import test_hostgen  # noqa: E402

PLACES = ("# name\tkind\tsize\tfingerprint\tremnant\tlevels\tplaces\n"
          "func_L01_00500000\tlevel\t16\t-\t0\t1\t01:00500000\n"
          "func_L01_00500100\tlevel\t16\t-\t0\t1\t01:00500100\n")


@unittest.skipUnless(test_hostgen.have_compiler(), "needs Clang on a POSIX host")
class Rac4(unittest.TestCase):
    run_program = test_hostgen.Translate.run_program

    def test_a_value_or_another_when_it_is_zero(self):
        out = self.run_program({"main.c": """
            static s32 next(s32 *calls) { (*calls)++; return *calls - 1; }
            static s32 other(s32 *calls) { *calls += 100; return 7; }
            s32 test_main(void) {
                s32 calls = 0, word = 5, *none = 0;
                test_print(next(&calls) ?: other(&calls));
                test_print(next(&calls) ?: other(&calls));
                test_print(calls);
                test_print(*(none ?: &word));
                test_print_float(0.0f ?: 2.5f);
                return 0;
            }
        """})
        # Its first value is worked out once, and the second only when that is 0.
        self.assertEqual(out, ["7", "101", "102", "5", "2.500"])

    def test_a_function_declared_by_a_datums_name_is_the_function_there(self):
        out = self.run_program({
            "00400000.c": "s32 func_00400000(s32 a) { return a + 1; }\n",
            "main.c": """
                extern s32 D_00400000();
                s32 test_main(void) {
                    s32 (*call)(s32) = (s32 (*)(s32))D_00400000;
                    test_print(call(41));
                    test_print((u32)D_00400000 == 0x00400000);
                    return 0;
                }
            """})
        self.assertEqual(out, ["42", "1"])

    def test_a_datums_name_with_no_function_there_is_still_a_stub(self):
        self.run_program({"main.c": """
            extern s32 D_00400010();
            s32 nowhere(void) { return (s32)D_00400010; }
            s32 test_main(void) { return 0; }
        """}, stubs=1)
        self.assertIn("the address of D_00400010, which has none", str(self.last_report["stub_reasons"]))

    def test_a_level_files_datum_name_is_that_levels_function(self):
        self.run_program({
            "levels/L01_00500000.c": "s32 func_L01_00500000(s32 a) { return a + 2; }\n",
            "levels/L01_00500100.c": "extern s32 D_00500000();\ns32 func_L01_00500100(void) { return (s32)D_00500000; }\n",
            "main.c": "s32 test_main(void) { return 0; }\n",
        }, places=PLACES)
        self.assertRegex(self.last_generated, r"func_L01_00500100\(void\)\n\{[^}]*0x00500000u")


if __name__ == "__main__":
    unittest.main()
