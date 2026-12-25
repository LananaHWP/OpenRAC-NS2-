#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
"""Collects the Switch 2 setup (tools/switch2_setup.py) into a folder to give to players: the setup itself, the extractors it runs, and
the bundle it copies onto the SD card (the program, the pictures, the optional mods).

    python tools/make_switch2_bundle.py [--nro PATH/openrac.nro] [--nro-rac2 PATH/openrac-rac2.nro] [--nro-rac3 PATH/openrac-rac3.nro]
                                        [--textures DIR] [--mods DIR] [--version 0.5] [--out DIR]

  --nro       Ratchet & Clank's program; --nro-rac2 Going Commando's, --nro-rac3 Ratchet & Clank 3's (PAL). At least one; the setup
              installs only the games whose program the bundle holds
  --textures  the texture pack folder (its rac1-ntsc/Interface/*.png: the Switch button prompts' help screen, the preview and the logo)
  --mods      a folder of mod folders (each with its openrac-mod.json: arsenal-mastery, quickselect-pause, steady-strafe, rac3-health), each a choice
              in the setup (default: switch2/mods); --no-mods leaves them out. --mod DIR adds one mod folder, under the folder's own name

The folder holds nothing of the game itself, only OpenRAC's own program and the pictures made for it.
"""
import argparse
import pathlib
import shutil

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent

SKIP = shutil.ignore_patterns("__pycache__", "*.pyc", "test_*.py", "tests", "*.orig")

BAT = """@echo off
rem OpenRAC for Switch 2: puts the game on your console from your own disc image (an SD card in this PC, or over FTP).
where py >nul 2>nul
if %errorlevel%==0 (
  py -3 "%~dp0switch2_setup.py" %*
) else (
  python "%~dp0switch2_setup.py" %*
)
if errorlevel 1 (
  echo.
  echo The setup needs Python 3.9 or newer: https://www.python.org/downloads/ ^(tick "Add python.exe to PATH"^).
  pause
)
"""

SH = """#!/bin/sh
# OpenRAC for Switch 2: puts the game on your console from your own disc image (an SD card in this PC, or over FTP).
# A window opens when python3-tk is installed; otherwise it asks its questions here in the terminal.
here="$(cd "$(dirname "$0")" && pwd)"
if command -v python3 >/dev/null 2>&1; then
  exec python3 "$here/switch2_setup.py" "$@"
fi
echo "The setup needs Python 3.9 or newer: install python3 (for example: sudo apt install python3 python3-tk)." >&2
exit 1
"""

README = """OpenRAC for the Nintendo Switch 2 - setup
==========================================

Each game from your own disc image (.iso):
  Ratchet & Clank, NTSC-U (SCUS-97199)
  Ratchet & Clank: Going Commando, PAL (SCES-51607, sold as Ratchet & Clank 2: Locked and Loaded)
  Ratchet & Clank 3, PAL (SCES-52456, sold in America as Up Your Arsenal)
Only the games whose program is in this bundle's folder can be installed.

You need about 6 GB of free space on the console's SD card (exFAT) for each game (8 GB for Ratchet & Clank 3), and Python 3.9 or newer
on this PC.

  Windows:  double-click install.bat
  Linux, macOS: sh install.sh   (a window needs python3-tk; without it the setup asks its questions in the terminal)

Pick a disc image: the setup sees which game it is. For more than one game, run it once for each. Then pick how the game gets to the console:

  Over FTP (the console on your network)
    Start an FTP server homebrew on the console, note the address it shows (the default port is 1337, with no user name or password), and type it in.
    The setup checks the disc, exports the levels on this PC and uploads everything to the game's folder under switch/ on the SD card, about 5 GB.
    An upload that stops is resumed: run the setup again. The work folder (about 1 GB, 2 GB for Going Commando) is made next to the disc image and
    deleted afterwards.

  Onto an SD card in this PC
    Put the card in the PC, pick its drive or folder, and the files are written straight onto it.

  Into a folder on this PC
    Pick any folder: the setup writes the card's switch folder into it, and you copy that onto the SD card's root yourself
    (a card reader, FileZilla, a file manager).

Nothing is written to the console's own storage: everything is in the game's own folder on the card, switch/openrac (Ratchet & Clank),
switch/openrac-rac2 (Going Commando) or switch/openrac-rac3 (Ratchet & Clank 3). Start the game from the homebrew menu.

Ratchet & Clank 3's levels are packed into one file each (level_01.pak, ...) in its data/port/pal folder: a card copies them far faster.

All three programs draw with the Vulkan renderer and keep their memory cards in one shared folder on the SD card, sdmc:/openrac-memcard.
Levels exported by an earlier version of this setup may not load: run the setup again for each game you update.

The mods are optional, each its own tick box in the setup (all unticked is the original game).
  Ratchet & Clank:
    Arsenal Mastery     weapon and health levels as in Ratchet & Clank 3 (from rac-rs)
    Quick Select pause  the world stands still while the Quick Select ring is up (from rac-rs)
    Steady strafe       hold R2 to strafe facing the camera, as in Ratchet & Clank 2 (from rac-rs; USA disc)
  Going Commando:
    RAC3-style health   health as a number, from 10 up to 200, in a box like the ammo box; enemy hits and health pickups grow with it
To turn one off later, delete its folder in the game's data/plugins on the card, or set "enabled" to false in plugins.json there.

Logs are off. To make one for a bug report, create an empty file debug.txt in the game's folder on the card (over FTP too), play, and fetch
boot.txt from that folder and the log files in its data folder. Delete debug.txt afterwards.

Hold + and - together for OpenRAC's own menu. The game's A and B swap in menus (A confirms, B goes back).

From a terminal (both systems):
  python3 switch2_setup.py --cli --iso GAME.iso --ftp 192.168.1.50:1337
  python3 switch2_setup.py --cli --iso GAME.iso --sd E:\\
  python3 switch2_setup.py --cli --iso GAME.iso --folder D:\\OpenRAC-out
"""


CREDITS = """OpenRAC for the Nintendo Switch 2 {version}

Source code (GPL-3.0-or-later; openrac.nro, openrac-rac2.nro and openrac-rac3.nro are built from it): https://github.com/LananaHWP/OpenRAC-NS2-
The license text is in COPYING. Files keep the license of the folder they come from; see LICENSE.md and THIRD_PARTY_NOTICES.md in the source.

Credits
- OpenRAC and its contributors: https://github.com/OpenRAC/OpenRAC (the decompilations, the tools and the renderer this is built on)
- rac-rs by AsobiCodes: https://github.com/AsobiCodes/rac-rs. Arsenal Mastery (bundle/mods/arsenal-mastery) is theirs,
  https://github.com/AsobiCodes/arsenal-mastery, MIT, Copyright (c) 2026 AsobiCodes (its LICENSE is in the folder).
  Quick Select pause and Steady strafe (bundle/mods) are rac-rs's "Quick Select pauses the game" and its Steady strafe aiming written as script
  mods for OpenRAC, using rac-rs's addresses and findings: GPL-3.0-or-later, like rac-rs.
- RAC3-style health (bundle/mods/rac3-health, for Going Commando) was written for this port: GPL-3.0-or-later.
- Switch Button Icons and Controls by Zacksly (CC BY 3.0 Licensed | zacksly.itch.io), https://zacksly.itch.io,
  https://creativecommons.org/licenses/by/3.0/. The button icons in the game and the help screen pictures in
  bundle/texture_packs are based on it and were changed: cut to shape, scaled, the logo on the controller covered, labels added.
- OunceDevKit (libounce, OunceVK, libkaihen) by ouncebrew: https://github.com/ouncebrew/ounce-devkit, on devkitPro.
- SDL (zlib license), https://libsdl.org. Orbitron (SIL Open Font License) lettered the help screen.

Ratchet & Clank belongs to Sony Interactive Entertainment and Insomniac Games; Nintendo Switch belongs to Nintendo. This is a fan
project. No part of the game is included: the setup reads the disc image you give it.
"""

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--nro")
    ap.add_argument("--nro-rac2")
    ap.add_argument("--nro-rac3")
    ap.add_argument("--version", default="0.5")
    ap.add_argument("--textures")
    ap.add_argument("--mod")
    ap.add_argument("--mods", default=str(ROOT / "switch2" / "mods"))
    ap.add_argument("--no-mods", action="store_true")
    ap.add_argument("--out", default=str(ROOT / "dist" / "OpenRAC-Switch2-Setup"))
    args = ap.parse_args()
    if not (args.nro or args.nro_rac2 or args.nro_rac3):
        ap.error("give at least one program: --nro, --nro-rac2 or --nro-rac3")
    out = pathlib.Path(args.out)
    if out.exists():
        shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True, exist_ok=True)
    # the setup and what it runs
    shutil.copy2(HERE / "switch2_setup.py", out / "switch2_setup.py")
    (out / "tools").mkdir(exist_ok=True)
    shutil.copy2(HERE / "extractor.py", out / "tools" / "extractor.py")
    shutil.copytree(HERE / "openrac_common", out / "tools" / "openrac_common", ignore=SKIP, dirs_exist_ok=True)
    shutil.copy2(HERE / "pack_levels.py", out / "tools" / "pack_levels.py")
    shutil.copytree(ROOT / "extractor", out / "extractor", ignore=shutil.ignore_patterns("__pycache__", "*.pyc", "test_*.py", "tests", "*.orig", "*.md"), dirs_exist_ok=True)
    # the games' tables the extractors read
    for game in (ROOT / "games").glob("*/game.json"):
        target = out / "games" / game.parent.name
        target.mkdir(parents=True, exist_ok=True)
        shutil.copy2(game, target / "game.json")
    # what goes on the card
    bundle = out / "bundle"
    bundle.mkdir(exist_ok=True)
    if args.nro:
        shutil.copy2(args.nro, bundle / "openrac.nro")
    if args.nro_rac2:
        shutil.copy2(args.nro_rac2, bundle / "openrac-rac2.nro")
    if args.nro_rac3:
        shutil.copy2(args.nro_rac3, bundle / "openrac-rac3.nro")
    if args.textures:
        shutil.copytree(args.textures, bundle / "texture_packs", ignore=SKIP, dirs_exist_ok=True)
    if args.mod:
        shutil.copytree(args.mod, bundle / "mods" / pathlib.Path(args.mod).name, ignore=SKIP, dirs_exist_ok=True)
    if args.mods and not args.no_mods:
        for folder in sorted(pathlib.Path(args.mods).iterdir()):
            if (folder / "openrac-mod.json").is_file():
                shutil.copytree(folder, bundle / "mods" / folder.name, ignore=SKIP, dirs_exist_ok=True)
    # the marker that tells the tools this is a copy of OpenRAC, not a checkout (tools/openrac_common/paths.py)
    (out / "STANDALONE").write_text("", encoding="utf8")
    (out / "CREDITS.txt").write_text(CREDITS.replace("{version}", args.version), encoding="utf8", newline="\r\n")
    shutil.copy2(ROOT / "COPYING", out / "COPYING")
    (out / "install.bat").write_text(BAT, encoding="utf8", newline="\r\n")
    (out / "install.sh").write_text(SH, encoding="utf8", newline="\n")
    (out / "README.txt").write_text(README, encoding="utf8", newline="\r\n")
    print("bundle written to", out)


main()
