<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
<!-- Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) -->
# Vector HUD: Android Auto maneuvers drawn for the HUD

With a Screen-based **Cluster map profile** (BMW G30, Toyota Supra (J29), Automatic, Rolls-Royce IC High HUD), the
phone's cluster map shows in the HUD's 277 × 160 inset. Shrunk that far, the map is hard to read, and a roundabout
does not show its exits. With `NBT_KOMBI_HUD_VECTOR=1`, kombi-player draws the next maneuver itself instead, from
the same Android Auto navigation data the cluster/HUD arrows use:

- **Roundabouts:** the ring, with the entry at the bottom. The way round is drawn anticlockwise in right-hand
  traffic and clockwise in left-hand traffic, ending at the exit at its exact exit angle. The exit arm has a head,
  short grey stubs mark where the usual other exits are, and the exit number sits inside the ring. Without an exit
  angle, only the way round is shown: a number alone never invents an exit direction.
- **Other maneuvers:** straight, slight / normal / sharp turns, U-turns, keep and fork, motorway exits, merges and
  the destination flag.
- **Text and bars:** the distance in large figures with the phone's own unit, a bar that shrinks over the last
  500 m, the phone's lanes (the lanes to take in amber) and the road name. The road name is cut with "..." to fit,
  and Polish and other Latin Extended-A letters are built into the font.
- **Cruise card** (optional): while the next maneuver is far away, the maneuver is shown small with its distance,
  together with the oil, coolant and outside temperature and the track title.

![HUD previews](hud-preview/vector-hud-277x160.png)

The same picture is drawn at the size of whichever destination the car selects: the HUD's 277 × 160 or the Supra's
460 × 237, each copied unscaled, or the cluster's 620 × 313.

## Settings (`nbt-aad.env`, all off by default)

| Setting | Effect |
| --- | --- |
| `NBT_KOMBI_HUD_VECTOR=1` | Draws the maneuver instead of the phone's map while an Android Auto route is up (Google Maps, Waze or any other navigation app on channel 10). |
| `NBT_KOMBI_HUD_IDLE_DIST_M=1000` | Shows the cruise card while the next maneuver is more than this many metres away. It returns to the maneuver as soon as the maneuver is within that distance, and leaves it again only beyond that distance + 10 %. `0` or unset = always the maneuver. This setting also starts the temperature reader. |
| `NBT_KOMBI_HUD_ALPHA=0..255` | The background's alpha. The default, 255, is opaque black, which the HUD shows as see-through, as for the media card. Try `0` if the car needs a transparent background. |

## Who gets the picture

Nothing changes in [the cluster picture's tiers](cluster-picture.md): the vector HUD is only how tier 4
(**Navigation**) is drawn.

- The factory navigation (tier 1) and other programs (tier 2) still make nbt-aad step back.
- The temperatures page (tier 3) still comes first, and **Media card before navigation** still swaps tiers 4 and 5.
- While the vector HUD is up, the phone's map frames are acknowledged but not drawn, as for the media card. When the
  route ends, the map returns with the phone's next keyframe.
- A reroute (the phone says REROUTING for a few seconds) keeps the last maneuver up for 8 s, so the map does not
  flash in between.

Log lines: `[AA cluster] vector HUD on: ...` from nbt-aad, and `AA_CLUSTER_NAV renderer=basic size=277x160 ...` from
kombi-player when it first draws (and whenever a picture takes 100 ms or more).

## How it works

| Part | Where |
| --- | --- |
| Android Auto's view → packet fields | `src/cluster/video/nav_vector_view.hpp`, called from `KombiNav::navStatusCallback` (`src/cluster/nav_core.cpp`) |
| Packet (protocol kind 6, versioned, bounds-checked, TLV extensions) | `src/cluster/video/nav_vector.hpp` |
| When it is sent: tier 4, on a change, at most every 250 ms and at least once a second | `src/cluster/video/bridge.cpp` |
| Settings | `src/cluster/video/hud_settings.hpp` |
| Drawing: anti-aliased strokes, arcs and polygons (libm only), the media card's fonts | `src/cluster/video/hud_raster.hpp`, `hud_renderer.hpp` |
| Presenting at the destination's own size | `src/cluster/video/player.cpp`, `native/native_screen.hpp` (`packed_inset`) |

## Stage 5: real junction geometry (reserved)

The packet has room for junction geometry from an outside source, such as OpenStreetMap or a companion app: the
`Junction` extension, with the source, a confidence from 0 to 100, the kind (roundabout, 2.5D junction, motorway
split) and up to 8 arms with their headings and points. A `Shields` extension carries road refs such as `S8`.
Nothing sends them yet.

`ExternalGeometryRenderer` draws the geometry only when all of these hold:

- the source is external
- the confidence is at least 80
- it was made for the current step
- its age when sent plus the time since is under 3 s

Otherwise `BasicManeuverRenderer` draws the whole picture. The choice is made before a pixel is drawn, so the two
never mix. Today the external renderer only draws a roundabout's real arms; it is the hook for later work.

## Checks

```sh
make -C milestone-7/tests check-cluster-video   # packet, renderer, player lifecycle, C++98 header check, previews
make -C milestone-7/tests hud-vector-preview    # PNG + PPM previews in tests/build/cluster_video/hud-vector-preview
```

The previews show the renderer's own pixels, not the HUD's optics, brightness or colours, which are still a car
check. So is how the factory HUD treats the background alpha.
