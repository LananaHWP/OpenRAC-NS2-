# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Disc-free checks for the PAL audit."""
import struct
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rac4_pal_check as check  # noqa: E402


class Audit(unittest.TestCase):
    def test_save_folder_uses_the_boot_line_and_the_programs_default_region(self):
        template = b"/BA****-*****EXAMPLE"
        self.assertEqual(check.save_folder(template, b" " * 16 + b"SCES_111.22"), "BESCES-11122EXAMPLE")
        self.assertEqual(check.save_folder(template, b" " * 16 + b"SCUS_333.44"), "BASCUS-33344EXAMPLE")

    def test_call_positions_are_the_union_of_a_callers_copies(self):
        code = {1: [(0x500000, struct.pack("<3I", 0x0C140008, 0, 0x0C140010))],
                2: [(0x600000, struct.pack("<3I", 0x0C180008, 0, 0x0C180010))]}
        row = ["caller", "callee", "1", "00500000", "12", "00500020", "00000000", "0,2"]
        sites = {"caller": [(1, 0x500000), (2, 0x600000)]}
        names = {(1, 0x500020): "callee", (2, 0x600040): "callee"}
        self.assertEqual(check.calls(code, [row], "copies", (names, sites)), 2)
        with self.assertRaisesRegex(ValueError, "word 2"):
            check.calls(code, [row], "misnamed")
        with self.assertRaisesRegex(ValueError, "no copy"):
            check.calls(code, [row], "copies", ({}, sites))
        with self.assertRaisesRegex(ValueError, "no jal"):
            check.calls(code, [row[:-1] + ["1"]], "copies", (names, sites))

    def test_save_size_uses_the_sentinel_and_rounds_each_chunk(self):
        data = struct.pack("<12I", 44, 5, 0, 0, 88, 9, 3, 0, 0, 0, 0, 0)
        self.assertEqual(check.chunks([(0x5000, data)], 0x5000), ({0: 5, 3: 9}, 52))
        with self.assertRaisesRegex(ValueError, "missing save descriptor"):
            check.chunks([(0x5000, data[:-16])], 0x5000)

    def test_stale_table_reports_first_changed_row_without_writing(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "example.tsv"
            path.write_text("a\nb\n")
            with self.assertRaisesRegex(ValueError, "example.tsv:2:"):
                check.compare({path: "a\nc\n"})
            self.assertEqual(path.read_text(), "a\nb\n")

    def test_language_offsets_are_relative_to_the_first_record(self):
        data = bytearray(96)
        struct.pack_into("<8I", data, 12, *([48] * 8))
        struct.pack_into("<III", data, 48, 1, 0, 16)
        check.text_layout(data, 1)
        struct.pack_into("<I", data, 56, 40)
        with self.assertRaisesRegex(ValueError, "text outside"):
            check.text_layout(data, 1)
