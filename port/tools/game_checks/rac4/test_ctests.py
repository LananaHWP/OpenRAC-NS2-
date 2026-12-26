# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""The standalone runner's choice of tests, build commands and failures."""

import io
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ctests  # noqa: E402


class Checks(unittest.TestCase):
    def test_cmake(self):
        tests = ctests.tests()
        for disc in ("ntsc", "pal"):
            movie = tests["rac4_movie_" + disc]
            self.assertIn("-Igame/rac4-" + disc + "/host", movie.flags)
        self.assertIn("openrac_runtime", tests["rac4_controls"].libraries)
        self.assertIn("openrac_words", tests["rac4_options"].libraries)
        words, _ = ctests.library("openrac_words", None)
        self.assertIn("mpui/words_table.cpp", words)
        self.assertIn("-fwrapv", tests["rac4_mp_match"].flags)
        self.assertIn("-fno-strict-aliasing", tests["rac4_mp_match"].flags)
        self.assertEqual(tests["frame_record"].sources, ["tests/frame_record_test.cpp"])
        self.assertIn("game/common/frontend/display_list.cpp", tests["display_list"].sources)
        self.assertIn("screen_effect", tests)
        self.assertIn("view_mobys", tests)
        self.assertIn("rac4_script", ctests.tests(Path("luau")))

    def test_tether_links_only_the_functions_it_calls(self):
        """The placement and roster files also contain unrelated calls into the game."""
        tether = ctests.tests()["rac4_coop_tether"]
        strip = "-Wl,-dead_strip" if sys.platform == "darwin" else "-Wl,--gc-sections"
        self.assertIn(strip, tether.link)
        self.assertIn("game/rac4-ntsc/host/coop_place.c", tether.sources)
        self.assertIn("game/rac4-ntsc/host/coop_heroes.c", tether.sources)

    def test_loop_uses_its_own_items(self):
        self.assertEqual(ctests.expand_discs(
            "foreach(disc IN ITEMS one two three)run(${disc})endforeach()"),
            "run(one)\nrun(two)\nrun(three)")

    def test_no_silent_skips(self):
        for args in (["LIBS", "unknown"], ["SOURCES", "${files}"], ["NO_TEST"]):
            with self.assertRaises(ValueError):
                ctests.entry("rac4_new", True, args)
        with patch.object(sys, "argv", ["ctests.py", "rac4_misspelt"]), redirect_stderr(io.StringIO()):
            self.assertEqual(ctests.main(), 1)

    def test_failed_steps(self):
        # Two programs use the same source. Even a shared build failure counts against both.
        test = ctests.entry("sample", True, ["SOURCES", "same.c"])
        for failure in ("clang", "clang++", "first", ""):
            calls = []

            def command(args, *unused):
                calls.append(args)
                return "failed" if Path(args[0]).name == failure else ""

            with self.subTest(failure=failure), tempfile.TemporaryDirectory() as folder:
                output = io.StringIO()
                programs = {"first": test, "second": test}
                with patch.object(ctests, "command", command), redirect_stderr(io.StringIO()), redirect_stdout(output):
                    result = ctests.run(programs, Path(folder), 1, True, False)
                self.assertEqual(result, int(bool(failure)))
                self.assertEqual(sum(args[0] == "clang" for args in calls), 1)
                for args in calls:
                    if args[0] in ("clang", "clang++"):
                        self.assertIn("-fsanitize=address,undefined", args)
                        self.assertIn("-fno-sanitize-recover=all", args)
                if failure == "first":
                    self.assertIn("1 ok, 1 bad", output.getvalue())
                elif failure:
                    self.assertIn("0 ok, 2 bad", output.getvalue())


if __name__ == "__main__":
    unittest.main()
