#!/usr/bin/env python3
"""Packs what mpui_shots draws with from a Deadlocked disc: the fonts, the pictures the online
menus show and the texts, all languages.

    python3 extractor/extract.py pictures DISC.iso assets/rac4-pictures
    /usr/bin/env python3 port/tools/mpui_shots/pack.py DISC.iso assets/rac4-pictures OUT

Needs Pillow only to read the PNGs back. OUT/index.txt has a line for each thing, OUT/*.rgba the
pictures. Disc data: never commit any of it.
"""
import json
import struct
import sys
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "extractor"))

import disc as discs  # noqa: E402
import level as levels  # noqa: E402
import wads  # noqa: E402

LANGUAGES = {1: 0, 2: 2, 3: 4, 4: 3, 5: 5}  # the port's number: the disc's
LEVELS = (1, 2, 4, 5, 6, 7, 8, 10, 11, 13, 14)
WEAPONS = (95549, 95553, 95552, 95554, 95550, 95546, 95547, 95548)
MAP_PHOTO, WEAPON, BANNER, BACKGROUND = 1, 64, 0x7E00, 0x7E01


def texts(source, language: int) -> dict[int, bytes]:
    """Level 0's texts in one language (extractor: a gameplay file's head has their places)."""
    data = levels.load_wad_level(source, source.level(0)).gameplay
    at, = struct.unpack_from("<I", data, 0xc + 4 * language)
    count, = struct.unpack_from("<I", data, at)
    out = {}
    for n in range(count):
        offset, number = struct.unpack_from("<Ii", data, at + 8 + 16 * n)
        start = at + 8 + offset
        out[number & 0xffff] = data[start:data.index(b"\0", start)]
    return out


def main() -> None:
    iso, pictures, out = map(Path, sys.argv[1:4])
    out.mkdir(parents=True, exist_ok=True)
    listing = json.loads((pictures / "pictures.json").read_text(encoding="utf-8"))
    lines = []

    def add(key: str, file: str, side: int = 0) -> None:
        image = Image.open(pictures / file).convert("RGBA")
        if side:
            image = image.resize((side, side * image.height // image.width), Image.BOX)
        name = key.replace(" ", "_") + ".rgba"
        (out / name).write_bytes(image.tobytes())
        lines.append(f"image {key} {image.width} {image.height} {name}")

    groups: dict[str, dict[int, str]] = {}
    for entry in listing["pictures"]:
        groups.setdefault(entry["group"], {})[entry.get("number", len(groups.get(entry["group"], {})))] = entry["file"]
    for n, number in enumerate(LEVELS):
        add(f"picture {MAP_PHOTO + n}", f"loading/map_{number:02}.png", 256)
    for n, number in enumerate(WEAPONS):
        add(f"picture {WEAPON + n}", f"hud/{number}.png")
    add(f"picture {BANNER}", "menu/menu_12.png")
    add(f"picture {BACKGROUND}", "menu/menu_16.png")
    # The front end's fonts: its wide one is the disc's second, its plain one the first (mp_front.c).
    for mine, theirs in ((0, 1), (1, 0)):
        font = listing["fonts"][theirs]
        for page, file in font["pages"].items():
            add(f"page {mine} {page}", file)
        for code, g in font["glyphs"].items():
            lines.append(f"glyph {mine} {code} {g['page']} {g['x']} {g['y']} {g['width']} {g['height']}"
                         f" {g['left']} {g['right']} {g['top']}")
            for after, by in g.get("kerning", {}).items():
                lines.append(f"kern {mine} {code} {after} {by}")
    source_disc = discs.Disc(iso)
    source = wads.WadDisc(source_disc, wads.identify(source_disc))
    for mine, theirs in LANGUAGES.items():
        for number, text in texts(source, theirs).items():
            lines.append(f"text {mine} {number} {text.hex()}")
    (out / "index.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")


main()
