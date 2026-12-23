#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Names the Switch 2 profiler's addresses (port/platform_switch2/profiler.c, profile.txt) by the
program's symbols, and lists the functions the game's thread spent its time in.

    profile_report.py PROFILE SYMBOLS [--top N]

SYMBOLS is `nm -n -C --defined-only` of the build's ELF (the build that wrote PROFILE). Its
openrac_switch2_profile_here places the profile's anchor, so run-time addresses become the ELF's.
A function's own time is the samples at its addresses; its time with what it calls adds the
samples in which one of its call sites was on the stack. Both are given as a share of the samples
and as milliseconds a game frame (the profile's seconds over its frames).
"""
from __future__ import annotations

import argparse
import bisect
import re
from pathlib import Path

ANCHOR = "openrac_switch2_profile_here"
CODE = set("TtWw")


def read_symbols(path: Path) -> tuple[list[int], list[str], int]:
    """The code symbols' addresses (ascending) and names, and the anchor's address."""
    addresses, names, anchor = [], [], None
    line_form = re.compile(r"^([0-9a-fA-F]+) (\w) (.+)$")
    for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
        match = line_form.match(line)
        if match is None or match.group(2) not in CODE:
            continue
        address, name = int(match.group(1), 16), match.group(3)
        if name == ANCHOR:
            anchor = address
        addresses.append(address)
        names.append(name)
    if anchor is None:
        raise SystemExit(f"{path}: no {ANCHOR}: not this build's symbols?")
    order = sorted(range(len(addresses)), key=addresses.__getitem__)
    return [addresses[i] for i in order], [names[i] for i in order], anchor


def read_profile(path: Path) -> tuple[dict[str, str], list[tuple[int, int, int]]]:
    header, rows = {}, []
    for line in path.read_text(encoding="utf-8").splitlines():
        parts = line.split()
        if len(parts) == 2:
            header[parts[0]] = parts[1]
        elif len(parts) == 3:
            rows.append((int(parts[0], 16), int(parts[1]), int(parts[2])))
    return header, rows


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("profile", type=Path)
    parser.add_argument("symbols", type=Path)
    parser.add_argument("--top", type=int, default=40)
    args = parser.parse_args()

    addresses, names, anchor = read_symbols(args.symbols)
    header, rows = read_profile(args.profile)
    shift = anchor - int(header["anchor"], 16)
    samples = max(int(header["samples"]), 1)
    seconds, frames = float(header["seconds"]), max(int(header["frames"]), 1)

    own: dict[str, int] = {}
    total: dict[str, int] = {}
    unknown = 0
    for address, self_count, stack_count in rows:
        at = bisect.bisect_right(addresses, address + shift) - 1
        if at < 0:
            unknown += self_count
            continue
        name = names[at]
        own[name] = own.get(name, 0) + self_count
        total[name] = total.get(name, 0) + self_count + stack_count

    print(f"{samples} samples over {seconds:.1f} s and {frames} game frames "
          f"({seconds * 1000.0 / frames:.2f} ms a frame); {header.get('failed', '0')} failed, "
          f"{header.get('lost', '0')} lost, {unknown} outside the symbols")
    per_frame = seconds * 1000.0 / frames / samples

    def table(title: str, counts: dict[str, int]) -> None:
        print(f"\n{title}")
        print(f"{'share':>7} {'ms/frame':>9}  function")
        for name, count in sorted(counts.items(), key=lambda kv: -kv[1])[:args.top]:
            print(f"{100.0 * count / samples:6.2f}% {count * per_frame:9.3f}  {name}")

    table("Own time (the thread was in the function itself)", own)
    table("With what it calls", total)


if __name__ == "__main__":
    main()
