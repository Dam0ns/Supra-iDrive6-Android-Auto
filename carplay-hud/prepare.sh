#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Puts the two pinned projects with our patches into build/: src (ftojke/BMW-iDrive6-CarPlay-HUD) and link
# (only rghook.c of st1ng/nbtevo-carplay-advanced).
# usage: ./prepare.sh [local clone of ftojke's] [local clone of st1ng's]      (instead of GitHub)
set -eu
cd "$(dirname "$0")"
hud=${1:-https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD.git}
link=${2:-https://github.com/st1ng/nbtevo-carplay-advanced.git}
rm -rf build/src build/link
mkdir -p build
git clone -q -c core.autocrlf=false "$hud" build/src
git -C build/src checkout -q e138c59
for p in 0001-second-look 0002-link-hook; do
    git -C build/src apply --whitespace=nowarn "$PWD/patches/$p.patch"
done
rm -f build/src/build/*          # their binaries: ours are built from the source
cp src/our_hud.hpp build/src/src/
git clone -q -c core.autocrlf=false "$link" build/link
git -C build/link checkout -q 9234ed9
git -C build/link apply --whitespace=nowarn "$PWD/patches/0003-rghook.patch"
echo "ready: $PWD/build"
