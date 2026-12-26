#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Packs extracted level folders into one archive each, for the Switch 2.

Each folder with a manifest.json in a parent folder (the extracted game's
data/port/<version>, a custom maps' maps/port) becomes <folder>.pak beside it,
which the Switch 2 build reads as if it were the folder (port/platform_switch2/
paks.cpp): a level's thousand files copy onto a card as one. A folder that
still has its manifest.json wins over its archive on the console, so a packed
folder is moved out of the way (--move-loose-to), never deleted.

The archive (little-endian): "OPAK", u32 version 1, u32 file count, u32 names'
size, u64 the data's start; per file u64 offset, u64 size, u32 name offset,
u32 name length; the names (paths in the folder, '/' between parts); the
files' bytes.

Usage:
  pack_levels.py PARENT [PARENT...] [--move-loose-to DIR] [--only NAME...]
"""
from __future__ import annotations

import argparse
import os
import shutil
import struct
import sys
from pathlib import Path

MAGIC = b"OPAK"
VERSION = 1
HEAD = struct.Struct("<4sIIIQ")
ROW = struct.Struct("<QQII")
# The console's file system takes paths up to 0x300 bytes.
MOST_PATH = 0x300


def files_of(folder: Path) -> list[tuple[str, Path]]:
    """Every file in `folder`, by its path in it, sorted."""
    out = []
    for root, dirs, files in os.walk(folder):
        dirs.sort()
        for name in files:
            path = Path(root) / name
            out.append((path.relative_to(folder).as_posix(), path))
    out.sort(key=lambda item: item[0].encode("utf-8"))
    return out


def pack(folder: Path) -> Path:
    """Writes folder.pak from `folder` and checks it against the files; returns its path."""
    files = files_of(folder)
    names = bytearray()
    rows = []
    for name, path in files:
        encoded = name.encode("utf-8")
        rows.append((len(names), len(encoded), path.stat().st_size))
        names += encoded
    start = HEAD.size + ROW.size * len(files) + len(names)
    target = folder.with_name(folder.name + ".pak")
    partial = target.with_name(target.name + ".partial")
    with open(partial, "wb") as out:
        out.write(HEAD.pack(MAGIC, VERSION, len(files), len(names), start))
        offset = start
        for name_at, name_size, size in rows:
            out.write(ROW.pack(offset, size, name_at, name_size))
            offset += size
        out.write(names)
        for _, path in files:
            with open(path, "rb") as source:
                shutil.copyfileobj(source, out, 1 << 20)
    check(partial, folder, files)
    os.replace(partial, target)
    return target


def check(archive: Path, folder: Path, files: list[tuple[str, Path]]) -> None:
    """Reads the archive back and compares every file with its source; raises on a difference."""
    with open(archive, "rb") as pak:
        magic, version, count, names_size, start = HEAD.unpack(pak.read(HEAD.size))
        if magic != MAGIC or version != VERSION or count != len(files):
            raise RuntimeError(f"{archive}: its head does not match what was written")
        rows = [ROW.unpack(pak.read(ROW.size)) for _ in range(count)]
        names = pak.read(names_size)
        for (offset, size, name_at, name_size), (name, path) in zip(rows, files):
            if names[name_at:name_at + name_size].decode("utf-8") != name:
                raise RuntimeError(f"{archive}: {name} is named differently in it")
            pak.seek(offset)
            if pak.read(size) != path.read_bytes():
                raise RuntimeError(f"{archive}: {name} differs from {path}")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("parents", nargs="+", type=Path, help="folders holding level folders")
    parser.add_argument("--move-loose-to", type=Path, help="move each packed folder into this folder")
    parser.add_argument("--only", nargs="+", default=None, help="pack only these level folders")
    args = parser.parse_args()

    packed = 0
    for parent in args.parents:
        if not parent.is_dir():
            print(f"{parent}: not a folder", file=sys.stderr)
            return 1
        for folder in sorted(p for p in parent.iterdir() if p.is_dir()):
            if args.only and folder.name not in args.only:
                continue
            if not (folder / "manifest.json").is_file():
                continue
            # The console's longest path: the card's folders plus the longest name in the level.
            longest = max((len(n.encode("utf-8")) for n, _ in files_of(folder)), default=0)
            if longest + 200 > MOST_PATH:
                print(f"{folder}: a path of {longest} bytes may be too long for the console", file=sys.stderr)
            archive = pack(folder)
            packed += 1
            print(f"{archive.name}: {archive.stat().st_size / 1e6:.1f} MB")
            if args.move_loose_to:
                place = args.move_loose_to / parent.resolve().parent.name / parent.resolve().name / folder.name
                place.parent.mkdir(parents=True, exist_ok=True)
                if place.exists():
                    print(f"{place}: already there, {folder} left in place", file=sys.stderr)
                    continue
                shutil.move(str(folder), str(place))
    print(f"{packed} folders packed")
    return 0


if __name__ == "__main__":
    sys.exit(main())
