#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Puts the pinned ftojke/BMW-iDrive6-CarPlay-HUD with our patch into build/src.
# usage: ./prepare.sh [a local clone of it, instead of GitHub]
set -eu
cd "$(dirname "$0")"
from=${1:-https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD.git}
pin=e138c59
rm -rf build/src
mkdir -p build
git clone -q -c core.autocrlf=false "$from" build/src
git -C build/src checkout -q "$pin"
git -C build/src apply --whitespace=nowarn "$PWD/patches/0001-second-look.patch"
rm -f build/src/build/*          # their binaries: ours are built from the source
cp src/our_hud.hpp build/src/src/
echo "ready: $PWD/build/src"
