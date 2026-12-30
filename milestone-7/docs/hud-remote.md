<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
<!-- Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) -->
# The HUD on command, over SSH

For visual work in the parked car: send a few words over the SSH access that is already there, and exactly that is on
the HUD a moment later. No route, no new build. It belongs to the debug build, not to the normal one.

**Before use**

1. iDrive: Settings > HUD > Debug > Tests > **HUD control over SSH** (off by default; "Turn all tests off" switches it off too).
2. Android Auto connected and its picture on the HUD.
3. The car stands in **P**. As soon as it moves or leaves P, the made-up picture goes and the real one is back.
   Everything also ends after `time` seconds (120 unless given), when the factory navigation takes the picture, and
   when nbt-aad or kombi-player stops.

**How**

```sh
ssh <car> 'sh -s show "turn = roundabout; exit = 3; dist = 200 m; road = Wolska"' < tools/hud-remote.sh
ssh <car> 'sh -s off' < tools/hud-remote.sh
ssh <car> 'sh -s picture' < tools/hud-remote.sh     # saves /tmp/aa-hud-picture.png, the picture as sent to the HUD
```

Each call prints the answer: `on for 120 s: page`, `refused: ...`, `error: ...` (what was up stays), `off: ...`.
Without the script: write the words to a new file, `mv` it to `/tmp/aa-hud-remote`, read `/tmp/aa-hud-remote.status`.

The words are `key = value`, separated by `;` or line ends. A command **adds** to what is up; `reset` starts anew,
`off` ends it.

## Place and size

Pixels of the 277 x 160 picture; `x` to the right, `y` down, `size` in per cent (20-300).

| Key | |
| --- | --- |
| `all.x`, `all.y` | the whole picture, e.g. `all.y = 12` puts everything 12 pixels lower |
| `NAME.x`, `NAME.y`, `NAME.size` | one element |
| `grid = on` | a border at the picture's edge and numbered lines every 20 pixels: shows what the car cuts off |
| `layout = 2` | `0` as designed; 20 lower with `1` the same sizes, `2` a larger maneuver and distance (Damian's choice, the default here), `3` more room between the lines |
| `mark = 2` | a small number (1-99) in the top right corner, to name the look when several are compared |

`NAME` is one of:
`icon exit dist unit bar route lanes next time status shields road address`,
`alert alert_small alert_icon alert_dist alert_sign`,
`cruise_icon cruise_dist cruise_temps cruise_line`, `idle idle_line`.

Sent alone, these change the **real** page that is on the HUD (a maneuver, an alert, the page without a destination).
With the keys below they change the made-up one. The same keys work in `hud-vector.conf`, also while driving: values
found here go there to stay. `look.KEY = VALUE` tries any other key of that file (`look.icon = 90`).

Seen in a G31 (2026-12-27): rows 5 to 145 of the 160 are visible, the lower right corner only to about x 240. So what
stands below 128 ends at x 238, and a page with an address or artist line moves down only until that line is at 140.

What cannot be moved is the inset itself: the car chooses its size and where it is on the windscreen, and nothing we
send holds coordinates. Only what is inside its 277 x 160 pixels can move.

## Our picture, made up

| Key | Value |
| --- | --- |
| `turn` | `straight left right slight_left slight_right sharp_left sharp_right uturn_left uturn_right keep_left keep_right ramp_left ramp_right exit_left exit_right fork_left fork_right merge_left merge_right roundabout roundabout_cw destination`, or Android Auto's number |
| `exit`, `angle` | roundabout or motorway exit number; the exit's angle, 0-360 |
| `dist`, `road`, `address` | `200 m`, `1,2 km`; the road's name; the address at the destination |
| `lanes` | `left straight+right* right`: lanes from the left, `*` = the way to take; `off` |
| `next`, `arrive`, `minutes`, `to_go` | the maneuver after this one; `15:31`; minutes left; `20 km` |
| `alert` | `police unmarked camera red_light average accident roadwork hazard other`, `off` |
| `alert_dist`, `alert_limit`, `alert_avg`, `alert_text`, `alert_age`, `alert_plate`, `alert_dir`, `alert_small` | its details; `alert_dir` in eighths of a turn, clockwise |
| `dot`, `dpf`, `hot_oil`, `hot_coolant` | `cold yellow green off`; degrees or `off`; `dpf ok` = finished, `dpf 92%` = near |
| `page` | `route`, `card` (the long stretch card), `info`, `ice`, `track`, `empty`, `alert` |
| `oil`, `coolant`, `outside`, `title`, `artist` | for those pages |
| `image` | the path of a PNG or JPEG on the head unit, at most 277 x 160 and 256 KB, instead of a page; `off` |

## BMW's own arrow, below the orange line

The car's own guidance graph carries our picture. These keys fill in what the car itself can draw from it. Whether a
G30/G31 HUD shows that together with our picture is what this is here to find out; nothing of it is proven in a car.

| Key | Value |
| --- | --- |
| `bmw` | a `turn` name, or the cluster's own code 0-255; `off` takes all of it back |
| `bmw.dist`, `bmw.road`, `bmw.bar`, `bmw.lanes` | `200 m`; the road; 0-100 %; as `lanes` |
| `ours` | `hide` takes our picture out of the graph, `on` puts it back: does BMW's arrow come only without it? |

Seen in a G31 (2026-12-27): with only `bmw.lanes`, the car draws its lane row **below** the orange line and our picture
stays whole above it; six lanes fit. Its arrow and distance (`bmw`, `bmw.dist`) are drawn **above** the line, over ours.
It draws one arrow a lane: of several directions the one to take, else the first.

`lanes_bmw = on` in `hud-vector.conf` (Settings > HUD > Debug > Looks being tried > "Lanes below the HUD's line (test)", off by default) puts the
phone's real lanes there while driving. Not proven: on its first drive (2026-12-27) the car took the lanes, but the row was
of no use to the driver. Since then the route position is repeated every second while lanes are up, and our own row stays
in the picture as well. More than six lanes, or one without an arrow of the car's, are not sent (`hud_bmw_lanes.hpp`).

The answer then ends in `the car took BMW's part` or `the car refused BMW's part`. "Took" means that the car accepted
the data, not that it draws it. A refused part is tried three times.

## For the code

`hud_remote.hpp` reads the words and builds the cluster's frames, `hud_remote_feed.hpp` is nbt-aad's side (file, status,
when it may run), `protocol.hpp` `Remote` is the packet, `player.cpp` `RemoteShow` draws it over the current picture
and brings that back. nbt-aad reports every second; without that the player ends it alone after 2.5 s.
Tests: `test_hud_remote.cpp`, `test_player_lifecycle.cpp`.
