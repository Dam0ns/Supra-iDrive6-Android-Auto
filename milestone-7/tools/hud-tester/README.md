<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
     Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) -->

# HUD tester

One HTML file that shows the vector HUD and the HUD beta at a desk. The renderer, the `hud-vector.conf` parser, the icon
cutter and the warm-up rules are the car's own sources, compiled to WebAssembly. Nothing of the HUD is drawn a second
time in JavaScript.

```sh
apt install clang lld wasi-libc libclang-rt-18-dev-wasm32   # Ubuntu 24.04
make -C milestone-7/tests hud-tester                        # -> tests/build/hud-tester/tester-hud.html
```

Open the file in a browser; it needs no server and no network. The page is in Polish and English
(PL / EN at the top; it starts in the browser's language). A new text goes into `EN` in `page.html` too. It can:

- play eight made-up drives (town, motorway, cold start, overheating, Waze, road alerts, an average speed section, no destination), up to 30x, and jump to any place in them
- set the maneuver, lanes, road alert, speed, temperatures, filter and "no destination" by hand
- change every `hud-vector.conf` key live, beside the picture before the changes, and copy the file for the car
- show 20 situations at once and mark the ones that reach the bottom the car covers
- open a moment saved in the car (Debug > Save this moment): choose all files of its folder. It is drawn from the car's own
  packet, map and settings, and the settings can then be changed beside it
- play the maneuvers and road alerts of an `nbt-aad.log`, and cut the icon out of real `aa-frames` pictures (they stay in the browser)

## What it does not show

- The G31's speed, sign, red line and covered bottom are placed by eye from two photos. The colours and brightness of the
  real HUD are not simulated.
- The order of the steps between a phone message and a picture is copied from `bridge.cpp` into `tester_frame()`.
  Change both together.
- Nothing of QNX is here: MOST, Screen, the video decoder, timing, or who owns the picture. `kombi-player` waits for two
  equal readings before it takes an icon; the tester takes the first.
- A new icon position needs a new key in `hud_options.hpp`; the page only sets what the car already understands.

## Checks

`tests/cluster_video/test_hud_tester.cpp` runs with `make check-cluster-video`. `make hud-tester` also compares the
WebAssembly build's pictures with the native build's, when node is installed.
