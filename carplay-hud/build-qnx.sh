#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# QNX build with the same image and licence folder as ../build.sh; run ./prepare.sh first. Results: build/qnx/
set -eu
cd "$(dirname "$0")/.."
: "${QNX_LICENSE_DIR:?set it to the directory holding your QNX licenses file}"
[ -f carplay-hud/build/src/src/our_hud.hpp ] || { echo "build-qnx.sh: run carplay-hud/prepare.sh first" >&2; exit 1; }
cp carplay-hud/src/our_hud.hpp carplay-hud/build/src/src/
docker run --rm -u "$(id -u):$(id -g)" -v "$PWD":/src -v "$(cd "$QNX_LICENSE_DIR" && pwd)":/etc/qnx/license \
    "${QNX_IMAGE:-qnx650-sdk}" make -f carplay-hud/qnx.mk
sha256sum carplay-hud/build/qnx/cphud-* carplay-hud/build/qnx/*.so
