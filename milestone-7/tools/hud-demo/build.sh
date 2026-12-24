#!/bin/sh
# Builds the HUD demo page: tools/hud-demo/build.sh OUT.html. Ubuntu 24.04: apt install clang lld wasi-libc libclang-rt-18-dev-wasm32
set -e
here=$(cd "$(dirname "$0")" && pwd); out=$1; tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
clang++ --target=wasm32-wasi -std=gnu++11 -O3 -ffast-math -Wall -fno-exceptions -fno-rtti -fno-threadsafe-statics -fvisibility=hidden \
  -I"$here/../../src" -nostdlib++ -mexec-model=reactor "$here/hud_demo.cpp" -Wl,--export-dynamic,--strip-all -o "$tmp/demo.wasm"
python3 - "$here/page.html" "$tmp/demo.wasm" "$out" <<'PY'
import base64, sys
page = open(sys.argv[1], encoding='utf-8').read()
open(sys.argv[3], 'w', encoding='utf-8').write(page.replace('@WASM@', base64.b64encode(open(sys.argv[2], 'rb').read()).decode()))
PY
