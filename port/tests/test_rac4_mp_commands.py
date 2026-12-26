# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Every command the online screens can send is carried out by Deadlocked's host."""
import re
import unittest
from pathlib import Path

PORT = Path(__file__).resolve().parents[1]
COMMAND = r"OPENRAC_FRONT_DO_[A-Z0-9_]+"
NOT_CARRIED_OUT = {"OPENRAC_FRONT_DO_NOTHING"}


def text_of(folder: str, *endings: str) -> str:
    # The demo answers everything by itself, without a server.
    files = [path for path in sorted((PORT / folder).rglob("*"))
             if path.suffix in endings and not path.stem.endswith("_demo")]
    return "\n".join(path.read_text() for path in files)


class Commands(unittest.TestCase):
    def setUp(self):
        contract = (PORT / "mpui/front/contract.h").read_text()
        self.known = set(re.findall(rf"^    ({COMMAND})", contract, re.M)) - NOT_CARRIED_OUT
        self.sent = set(re.findall(COMMAND, text_of("mpui", ".cpp"))) - NOT_CARRIED_OUT
        host = text_of("game/rac4-ntsc/host", ".c") + text_of("game/common/lib", ".c", ".cpp")
        self.done = set(re.findall(rf"(?:case|[!=]=) ({COMMAND})", host))

    def test_what_the_screens_send(self):
        self.assertGreater(len(self.sent), 40)
        self.assertEqual(self.sent - self.known, set())
        self.assertEqual(sorted(self.sent - self.done), [])

    def test_nothing_is_forgotten(self):
        self.assertEqual(sorted(self.known - self.sent), [])


if __name__ == "__main__":
    unittest.main()
