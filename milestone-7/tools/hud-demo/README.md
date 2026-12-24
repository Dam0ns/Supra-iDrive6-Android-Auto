# HUD demo

A light show for the 277 x 160 HUD: twelve scenes and the cuts between them, drawn by `src/cluster/video/demo/` (header
only, C++ for the head unit's GCC 4.4, libm only). `kombi-player` plays it on the HUD
([docs/hud-vector.md](../../docs/hud-vector.md#the-demo)); not run on a head unit yet.

- `build.sh OUT.html` builds one page that plays the show in a browser, from the same code as WebAssembly.
- `still.cpp` draws chosen moments as PPM pictures and times every scene on the host:
  `g++ -std=gnu++0x -O2 -Isrc tools/hud-demo/still.cpp -o /tmp/still && /tmp/still /tmp`.

The caller gives the time, so a slow car skips pictures instead of slowing down. The readings in the scenes are made up.
