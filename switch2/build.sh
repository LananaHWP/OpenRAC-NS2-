#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 the OpenRAC contributors
# Builds OpenRAC (Ratchet & Clank 3, PAL) for the Nintendo Switch 2 in Docker: writes switch2/out/openrac-rac3.nro.
#
#   OPENRAC_RAC3_ISO=/path/to/your/disc.iso switch2/build.sh [ninja targets...]     (default target: openrac-rac3-pal)
#
# The first run builds the image `openrac-switch2-builder-py312` (switch2/Dockerfile: devkitA64, OunceDevKit, Clang, Python 3.12). Sources are
# copied into a Docker volume (`openrac-src-rac3`) first: building from a Windows bind mount is far too slow for CMake and ninja. The build
# lives in the volume `openrac-build-rac3`, so later runs only rebuild what changed. hostgen needs your own disc image: it translates the
# decompilation, and the few functions the decompilation has no C for, from it. Nothing of the disc is written outside the Docker volumes.
#
# Environment: CFG=1 forces a fresh configure; LOG=file keeps the build output (default switch2/build.log); NINJA_J the compile jobs (3:
# the code generator needs about 5 GB a worker).
set -u
HERE="$(cd "$(dirname "$0")" && pwd)"
REPO="$(cd "$HERE/.." && pwd)"
ISO="${OPENRAC_RAC3_ISO:-}"
if [ -z "$ISO" ] || [ ! -f "$ISO" ]; then
  echo "Set OPENRAC_RAC3_ISO to the image (.iso) of your own Ratchet & Clank 3 (PAL, SCES-52456) disc." >&2
  exit 2
fi
IMAGE="${IMAGE:-openrac-switch2-builder-py312}"
LOG="${LOG:-$HERE/build.log}"
TARGETS="${*:-openrac-rac3-pal}"
mkdir -p "$HERE/out"
if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
  docker build -t "$IMAGE" -f "$HERE/Dockerfile" "$HERE"
fi
path() { if command -v cygpath >/dev/null 2>&1; then cygpath -m "$1"; else echo "$1"; fi; }
MSYS_NO_PATHCONV=1 docker run --rm --name openrac-build-rac3 -e CMAKE_BUILD_PARALLEL_LEVEL="${NINJA_J:-3}" -e HOSTGEN_JOBS="${HOSTGEN_JOBS:-2}" \
  -v "$(path "$REPO"):/src:ro" -v "openrac-src-rac3:/work/openrac" -v "openrac-build-rac3:/build" -v "$(path "$HERE/out"):/out" \
  -v "$(path "$HERE/icon.jpg"):/icon.jpg:ro" -v "$(path "$ISO"):/work/openrac/baserom/SCES_524.56.iso:ro" -w /work/openrac \
  "$IMAGE" bash -c '
set -e
rm -rf /work/openrac/port
cd /src && tar --exclude=./baserom --exclude=./build --exclude=./.git --exclude=./dist --exclude=./switch2/out --exclude=./games/rac3/decomp/.git \
  --exclude=./games/rac3/decomp/build --exclude="*.iso" -cf - port tools sdk docs extractor games/rac3 games/*/game.json CONTRIBUTING.md 2>/dev/null \
  | tar -xf - -C /work/openrac
mkdir -p /work/openrac/games/rac3/decomp/baserom
ln -sfn /work/openrac/baserom/SCES_524.56.iso /work/openrac/games/rac3/decomp/baserom/SCES_524.56.iso
cd /work/openrac
# The image has Clang 14, which refuses a label right before a closing brace (newer Clang accepts it): the label gets an empty statement, in
# the copy in the volume only.
grep -rlE "^drop:\$" games/rac3/decomp/src | while read -r f; do sed -i "s/^drop:\$/drop: ;/" "$f"; done
if [ ! -f /build/s2/build.ninja ] || [ "'"${CFG:-0}"'" = 1 ]; then
  cmake -S port -B /build/s2 -G Ninja -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/libounce/cmake/Switch2.cmake -DCMAKE_BUILD_TYPE=Release \
    -DPython3_EXECUTABLE=/usr/local/bin/python3 -DOPENRAC_PORT_WINDOW=ON -DOPENRAC_VULKAN=ON -DOPENRAC_SHARED_SHADER_PACKAGE=OFF \
    -DOPENRAC_SHADER_PACKAGE=OFF -DOPENRAC_ENHANCED_RENDERING=OFF -DOPENRAC_SWITCH2_HOME=openrac-rac3 \
    -DOPENRAC_RAC3_PAL_RETAIL_IMAGE=/work/openrac/baserom/SCES_524.56.iso 2>&1 | tail -40
fi
set +e
# The code generator runs the two programs (the game and its multiplayer) one after the other: both at once ran Docker out of memory.
ninja -C /build/s2 games/rac3-pal/gen/hostgen.stamp && ninja -C /build/s2 games/rac3-pal/gen/mp/hostgen.stamp \
  && ninja -C /build/s2 -j "'"${NINJA_J:-3}"'" -k 0 '"$TARGETS"'
rc=$?
if [ $rc -eq 0 ] && [ -f /build/s2/openrac-rac3-pal.elf ]; then
  /opt/devkitpro/tools/bin/nacptool --create "OpenRAC (Ratchet & Clank 3)" "Lanana420" "'"${VERSION:-0.4}"'" /out/openrac-rac3.nacp
  /opt/devkitpro/tools/bin/elf2nro /build/s2/openrac-rac3-pal.elf /out/openrac-rac3.nro --nacp=/out/openrac-rac3.nacp --icon=/icon.jpg \
    && ls -l /out/openrac-rac3.nro
fi
echo "build-exit $rc"
' 2>&1 | tee "$LOG"
