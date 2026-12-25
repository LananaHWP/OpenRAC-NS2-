# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""rac4-decomp as hostgen reads it: the front end as one more level program (decomp_view.py).

Deadlocked's main image carries the front end's code linked at its own addresses. frontbin, the program
loaded when a level is left, is the same code linked a second time over it, and 3,500 of its functions
are in each level's program too. So frontbin is to the main image what a level is, and hostgen's level
relocation (guest.h) serves it as it stands. The view gives it a level's number, 99, which no level has:

- `func_FB_X` and `D_FB_X` are `func_L99_X` and `D_L99_X`, and src/frontbin/FB_X.c is
  src/levels/99_front_end/L99_X.c;
- src/overlays/ is src/levels/, where hostgen looks for level files;
- config/us/functions.tsv, the level catalogue, also has frontbin's places (99:X), from
  config/us/frontend_pairs.tsv, and rows for the functions that only the main image and frontbin
  have, or frontbin alone, from config/us/inventory.tsv.

PAL's program (rac4-pal, release_rac4.py) is read through the same view: src/pal/overlays/ and src/pal/frontbin/
move alike, and config/pal/ gets the same tables from its own.
"""
from __future__ import annotations

import re
from pathlib import Path

FRONT_END = 99
_OWN = re.compile(r"\b(func|D)_FB_(?=[0-9A-F]{8})")
VERSIONS = ("us", "pal")
CATALOGUE = "config/{}/functions.tsv"
PAIRS = "config/{}/frontend_pairs.tsv"
INVENTORY = "config/{}/inventory.tsv"
# Tables of library functions: the path, and the columns of the name and the address.
LIBRARY_NAMES = {"us": (("config/library_callees.tsv", 0, 1), ("config/libgcc.tsv", 1, 2), ("config/libm.tsv", 1, 2)),
                 "pal": (("config/pal/library_callees.tsv", 0, 1),)}
MAP = "config/{}/map.tsv"  # each function of src/ by NTSC-U's name, and the disc's function it is
EXECUTABLE = "config/{}/executable.tsv"  # written by the view: hostgen.json's catalogue


def is_rac4(source: Path) -> bool:
    """Whether SOURCE is rac4-decomp with its level catalogue, and not the view of it."""
    return (source / PAIRS.format("us")).is_file() and (source / "src/overlays").is_dir()


def own_name(text: str) -> str:
    """TEXT with frontbin's own names spelled as level 99's."""
    return _OWN.sub(rf"\1_L{FRONT_END}_", text)


def paths(source: Path) -> dict[str, str]:
    """Each file the view moves -> its path there."""
    out = {}
    for top in ("src", "src/pal"):
        for path in (source / top / "overlays").rglob("*"):
            if path.is_file():
                rel = path.relative_to(source / top / "overlays").as_posix()
                # l01_dreadzone_station/ as 01_dreadzone_station/, as rac3-decomp's levels are.
                out[f"{top}/overlays/{rel}"] = f"{top}/levels/" + re.sub(r"^l(\d\d_)", r"\1", rel)
        for path in (source / top / "frontbin").glob("FB_*.c"):
            out[f"{top}/frontbin/{path.name}"] = f"{top}/levels/{FRONT_END}_front_end/L{FRONT_END}_{path.name[3:]}"
    return out


def _rows(path: Path) -> list[list[str]]:
    return [line.split("\t") for line in path.read_text(encoding="utf-8").splitlines()
            if line.strip() and not line.startswith("#")]


def catalogue(source: Path, version: str = "us") -> str:
    """The level catalogue of a disc with frontbin's places."""
    pairs, inventory, functions = (source / table.format(version) for table in (PAIRS, INVENTORY, CATALOGUE))
    sizes = {(program, int(address, 16)): size for program, _section, address, size, *_ in _rows(inventory)}
    remnants = {(program, int(address, 16)) for program, _section, address, _size, kind in _rows(inventory)
                if kind == "remnant"}
    twin = {}      # a main image function -> frontbin's address of it
    for theirs, ours in _rows(pairs):
        at = int(theirs.removeprefix("func_FB_"), 16)
        if ("frontbin", at) not in remnants:
            twin[ours] = at
    lines = [line for line in functions.read_text(encoding="utf-8").splitlines() if line.startswith("#")]
    seen, placed = set(), set(twin.values())
    for name, kind, size, fingerprint, remnant, levels, where in _rows(functions):
        if remnant == "1":
            continue  # bytes the linker left behind a function it dropped: nothing calls them
        at = twin.get(name)
        if name.startswith("func_FB_"):
            at = int(name.removeprefix("func_FB_"), 16)
            placed.add(at)
        if at is not None:
            where = f"{FRONT_END}:{at:08X},{where}"
            levels = str(int(levels) + 1)
        seen.add(name)
        lines.append("\t".join([own_name(name), kind, size, fingerprint, remnant, levels, where]))
    for name, at in sorted(twin.items()):
        if name not in seen:
            size = sizes.get(("main", int(name.removeprefix("func_"), 16))) or sizes.get(("frontbin", at), "")
            lines.append("\t".join([name, "main", size, "-", "0", "1", f"{FRONT_END}:{at:08X}"]))
    for (program, at), size in sorted(sizes.items()):
        if program == "frontbin" and at not in placed and (program, at) not in remnants:
            lines.append("\t".join([f"func_L{FRONT_END}_{at:08X}", "level", size, "-", "0", "1", f"{FRONT_END}:{at:08X}"]))
    return "\n".join(lines) + "\n"


def executable(source: Path, version: str = "us") -> str:
    """The main image's functions: name, address, size (without the linker's remnants); then the names the C
    also calls some by, the compiler's libraries' and those in LIBRARY_NAMES."""
    own = {int(address, 16): size for program, _section, address, size, kind in _rows(source / INVENTORY.format(version))
           if program == "main" and kind != "remnant"}
    out = [f"func_{at:08X}\t0x{at:08X}\t{size}\n" for at, size in own.items()]
    for table, name, address in LIBRARY_NAMES[version]:
        for row in _rows(source / table) if (source / table).is_file() else ():
            at = int(row[address], 16)
            if at in own:
                out.append(f"{row[name]}\t0x{at:08X}\t{own[at]}\n")
    if version != "us":
        # NTSC-U's tables name the rest: the C calls __ieee754_expf by it for either disc.
        named = {line.split("\t")[0] for line in out}
        path = source / MAP.format(version)
        twins = {row[0]: int(row[3][5:], 16) for row in (_rows(path) if path.is_file() else ())
                 if row[2] == "match" and re.fullmatch("func_[0-9A-F]{8}", row[3])}
        for table, name, address in LIBRARY_NAMES["us"]:
            for row in _rows(source / table) if (source / table).is_file() else ():
                at = twins.get(f"func_{int(row[address], 16):08X}")
                if at in own and row[name] not in named:
                    out.append(f"{row[name]}\t0x{at:08X}\t{own[at]}\n")
                    named.add(row[name])
    return "".join(out)


def export(source: Path, folder: Path) -> None:
    """Writes the files the view changes under FOLDER, by their paths in SOURCE."""
    for top in ("src", "include"):
        for path in (source / top).rglob("*.[ch]"):
            text = path.read_bytes()
            if b"_FB_" in text:
                out = folder / path.relative_to(source)
                out.parent.mkdir(parents=True, exist_ok=True)
                out.write_bytes(own_name(text.decode("utf-8", "surrogateescape")).encode("utf-8", "surrogateescape"))
    for version in VERSIONS:
        if (source / CATALOGUE.format(version)).is_file():
            out = folder / CATALOGUE.format(version)
            out.parent.mkdir(parents=True, exist_ok=True)
            out.write_text(catalogue(source, version), encoding="utf-8", newline="\n")
            (folder / EXECUTABLE.format(version)).write_text(executable(source, version), encoding="utf-8", newline="\n")
