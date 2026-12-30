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
  angle, the whole ring is amber with one white chevron at the top showing the way round, and the exit number
  inside: a number alone never invents an exit direction.
- **Other maneuvers:** straight, slight / normal / sharp turns, U-turns, keep and fork, motorway exits, merges and
  the destination flag.
- **Text and bars:** the distance in large figures with the phone's own unit, a bar that shrinks over the last
  500 m, the phone's lanes (the lanes to take in amber) and the road name. A road name that does not fit is first
  abbreviated the Polish way ("Aleja Generała" → "Al. gen."), then drawn one size smaller, and only then cut with
  "...". Polish and other Latin Extended-A letters are built into the font.
- **Safe area:** a G31's HUD covers the lowest part of the inset with its own speed line (seen in the car: a road
  name with its baseline at 152 of 160 was cut). The lowest text therefore stands on 118, the icon is 72 px, and both sides keep 16 px. A
  leading "w kierunku:" is left out of the road name.
  `road_y` and `icon` in `hud-vector.conf` change both.
- **Cruise card** (optional): while the next maneuver is far away, the maneuver is shown small with its distance,
  together with the oil, coolant and outside temperature and the track title.

![HUD previews](hud-preview/vector-hud-277x160.png)

The same picture is drawn at the size of whichever destination the car selects: the HUD's 277 × 160 or the Supra's
460 × 237, each copied unscaled, or the cluster's 620 × 313.

Why 277 × 160: the G30 "MapG30" profile has two sinks. The cluster inset is `VideoProfile::ContentWidth ×
ContentHeight` = 620 × 313; the HUD inset is `HudWidth × HudHeight` = 277 × 160, and that is what the G30/G31 HUD
shows. The phone's map is normally scaled down into it; the vector HUD is drawn at 277 × 160 directly and copied
row by row (`packed_inset`), so there is no scaling and no aspect change. At another size the 277 × 160 design is
scaled by one factor for both axes and centred, never stretched.

## Settings (`nbt-aad.env`, all off by default)

These are the defaults. The test options file below wins over them while nbt-aad runs.

| Setting | Effect |
| --- | --- |
| `NBT_KOMBI_HUD_VECTOR=1` | Draws the maneuver instead of the phone's map while an Android Auto route is up (Google Maps, Waze or any other navigation app on channel 10). |
| `NBT_KOMBI_HUD_IDLE_DIST_M=1000` | Default 20000, 0 = never. Shows the cruise card while the next maneuver is more than this many metres away. It returns to the maneuver once that is nearer than 90 % of the distance (20 km: at 18). `0` or unset = always the maneuver. This setting also starts the temperature reader. |
| `NBT_KOMBI_HUD_ALPHA=0..255` | The background's alpha. The default, 255, is opaque black, which the HUD shows as see-through, as for the media card. Try `0` if the car needs a transparent background. |

## Test options: `hud-vector.conf` (the debug menu for now)

Until the final iDrive menu exists, every look can be changed in `hud-vector.conf` in the data dir
(`/var/opt/aa`, or the NBTApps package's data dir) or the app dir (`/opt/aa`). nbt-aad checks the file once a
second and reads it again when it changes, so a look can be tried in the car without a restart. The look travels
with every packet (the `Style` extension), so kombi-player needs nothing.

A file with every key and its default is in [`hud-vector.conf.example`](hud-vector.conf.example). In short:

| Key | Default | Effect |
| --- | --- | --- |
| `vector` | `NBT_KOMBI_HUD_VECTOR` | the vector HUD on or off |
| `frames` | off | saves raw pictures of the phone's map to the USB stick ([below](#raw-map-pictures-on-the-usb-stick)) |
| `alerts` | off | shows road alerts an app on the phone sends over UDP ([road-alerts.md](road-alerts.md)) |
| `alert_show_s`, `alert_remind_m`, `alert_remind_s`, `alert_quiet_m` | 4, 300, 3, 150 | when an alert is folded near a maneuver ([road-alerts.md](road-alerts.md)) |
| `alert_hint_gap` | 5 | seconds (2 to 5) the picture's thread may stand still before the section hint is given up; 2: as before |
| `alert_car`, `alert_car_s`, `alert_age`, `alert_dim`, `alert_dim_min`, `alert_dim_rating` | on, 7, on, on, 60, 3 | an unmarked car's model and plate, a report's age, old or badly rated ones dimmed ([road-alerts.md](road-alerts.md#details-of-a-report)) |
| `fast_card` | on | HUD beta: the quicker search for the card on the phone's map; `off`: the search as before |
| `alert_passed_m` | 50 | an alert whose place is behind the car is hidden after this many metres more (0 to 5000); 0: never |
| `alert_from_m` | 0 | an alert farther ahead waits until it is this near (0 to 20000 m); 0: shown from any distance |
| `cruise_m` / `cruise_km` | `NBT_KOMBI_HUD_IDLE_DIST_M`, else 20 km | the cruise card beyond this distance (e.g. `cruise_km = 20` on the motorway) |
| `alpha` | `NBT_KOMBI_HUD_ALPHA`, else 255 | the background's alpha |
| `line`, `text` | 100 | line width (50..200 %), the road name's size (50..150 %) |
| `icon` | 100 | the maneuver's size (50..120 %) |
| `road_y` | 118 | the height of the bottom line, 90 (high) .. 152 (low) of the HUD's 160 |
| `entry` | 17 | a roundabout's entry below the ring (0..25 units of the icon's 100) |
| `bar_m` | 500 | the bar's range in metres |
| `bar_speed` | on | the bar's range from the car's speed instead: 300 m below 60 km/h, 600 m to 90, 1000 m above. The bar takes the place of the route's time from twice that on, and keeps it until the next maneuver |
| `route`, `next`, `shields` | on | the rest of the route when far away, the maneuver after this one, road numbers as shields |
| `status` | on | the car status: warm-up dot, particulate filter |
| `warm_oil` | 80 | the dot goes green at this oil temperature (65..110 °C) |
| `warm_gearbox` | 40 | ... and this gearbox oil temperature, when the car tells it (20..70 °C) |
| `hot_oil`, `hot_coolant` | 130, 115 | too hot from here on (111..160, 95..140 °C) |
| `cold` | `5aaaff` | a cold engine's colour |
| `cruise_when` | auto | the cruise card only with a reason, or `always` |
| `cruise_ice` | on | 3 °C and less outside is such a reason |
| `idle` | quiet | no destination set: `quiet`, `info` or `map` ([below](#no-destination)) |
| `idle_track`, `idle_ice` | on | the track, and 3 °C or less outside, on those pages |
| `lanes`, `bar`, `road`, `exit_number`, `unit` | on | parts of the maneuver page |
| `other_exits` | off | grey stubs on a drawn roundabout, as if it had four exits; Android Auto does not say where they are |
| `roundabout` | color | with the icon from the phone's map: `color` its roundabout, the way round in the accent colour; `phone` as it is, white; `drawn` ours, when the exit's angle is known |
| `roundabout_hold` | on | the roundabout stays with "0 m" until the car has left it (GPS heading; 90 m at most), unless the next maneuver is within 50 m |
| `osm_rings` | on | a roundabout's real exits, from the OpenStreetMap base ([below](#roundabouts-from-the-map)); `check`: only in the log, the picture stays as without it (what the iDrive box writes when it is cleared); `off` |
| `cruise_maneuver`, `cruise_temps`, `cruise_title` / `cruise_road` | on / off | parts of the cruise card |
| `primary`, `accent`, `muted` | ffffff, ffa600, 606060 | colours |
| `night` | auto | warm amber instead of white: `auto` while the car says it is night (iDrive's day/night signal), `day` never, `night` always; on the navigation and no-destination pages. Alerts, traffic, the engine's dot, shields and signs keep their colours |
| `night_primary`, `night_accent`, `night_muted` | ffc480, ff7a00, 604a30 | the night colours |
| `jam` | ff5040 | the remaining time's colour when Google Maps shows it in red |
| `abbreviate`, `comma`, `lang` | on, off, en | road name abbreviations, a decimal comma, `pl` labels (Olej, Płyn, Zewn.) |
| `time_near` | off | the remaining time near a maneuver too, not only far from it |
| `arrival`, `rest` | on | far from the maneuver: the time of arrival, the distance left to the destination |
| `bar_colour` | off | the approach bar in the accent colour, else in the text's |
| `lane_lines` | off | lines between the lanes |
| `alert_word` | off | an alert's word and age ("Policja 3 min"); an unmarked car's name always stays |
| `alert_frame` | on | an alert ahead in a thin red frame; meanwhile the road name stands below the bar (lanes and "Then" go before it) |
| `large_dist` | on | a larger distance to the maneuver |
| `debug` | off | the raw Android Auto fields instead of the road name (below) |
| `label` | off (on while cycling) | the profile's name in the bottom right corner |

`[name]` starts a profile: the lines above any section, then its own. `profile = name` picks one;
`cycle = default, big, debug` with `cycle_s = 8` takes turns, to compare looks while driving. Unknown keys and bad
values are skipped, and nbt-aad logs the first one: `[AA cluster] vector HUD options read from ...`.

## Roundabouts from the map

Android Auto says which exit to take, not where the other exits are or which road the car comes in by. With
`roundabouts.bin` in `/var/opt/nbtapp/data/com.github.sq00ky.android-auto/` (made by `tools/osm-roundabouts`) nbt-aad
finds the roundabout and the way in from the car's GPS position, heading and the distance to the maneuver, counts the
exits from there and draws them where they are (`ring_guide.hpp`). It draws only when it is sure: the same way in from two
fixes in a row, the exit's angle within 60 degrees of the phone's (Google Maps), or no service road before the exit when the
phone sends no angle (Waze). Otherwise the picture is as without the file. That works from about 200 m before.

With `roundabout-ways.bin` beside it (made for the same `roundabouts.bin` by `ways.py`) this starts up to 6 km before: the file
says for every stretch of road which way in it leads to and how far that is, and the phone's distance, exit number and
angle have to fit (`roundabout_ways.hpp`). Near the roundabout the position checks it again. iDrive: Settings > HUD > Navigation > "Real roundabouts from the map". A new file is taken within 10 s, without a restart.

In nbt-aad.log, without positions or names: `[AA rings] base loaded: ...` or `no base: ...`, `roads loaded: ...` or `no roads: ...`, and one line after each
roundabout with what the phone sent, what was drawn or why not, the way the car really drove and the totals so far.

## Google Maps and Waze: what Android Auto sends

Both apps send the next maneuver on channel 10, either as `NavigationState` (0x8006, with lanes) or as the older
`NextTurnEvent` (0x8004). What each app fills in differs (exit angles, exit numbers, lanes, the distance text and
unit), so the HUD can only show what the phone sends. To see it:

- nbt-aad logs every new step: `[AA cluster] nav step: 8006 t35 a270 n3 L4 u2 0,3 #12, 300 m, road 17 bytes`
  (the message, maneuver type, exit angle, exit number, lane count, unit, the phone's distance text, step). The road
  name itself is logged only with `NBT_VERBOSE=1`.
- `[KombiNav] step message 0x8006: 74 bytes, fields 1:60b, step 1:2b 2:20b 4:30b, maneuver 1` once per layout: the field
  numbers and sizes, without the texts. An icon would show as a large field, and `0x8004` says `with an image`.
- `debug = on` shows the same line on the HUD in place of the road name.

The same route driven once with each app gives a direct comparison.

## HUD beta: the phone's own maneuver icon

iDrive: **Settings > HUD > New HUD (beta)**, for the picture while a route is up:

- off (default): the phone's whole map as before.
- on: the vector HUD's layout, but with the maneuver icon cut out of the phone's map. Google
  Maps draws it on a green card; it shows what the navigation data leaves out, such as a roundabout's real exits.

The choice applies within a second, without a restart of nbt-aad; going back to the map takes up to 3 s.

At a roundabout the exit number from the navigation data is drawn in the middle of the phone's ring (`exit_number`),
whose place is looked for in the cut icon. Without a number, or without a closed ring, the middle stays empty.

### Car status

A small place above the road name (on the cruise card: top right) for what the car has to say. Empty most of the time;
while it is, lanes may use it.

- **Warm-up dot:** blue below 60 °C engine oil, yellow until the oil has `warm_oil` (80 °C) and, when known, the gearbox
  `warm_gearbox` (40 °C), then green for 10 s, then gone. Each step back needs 4 °C more (green to yellow below 76 °C), so a value that
  wobbles does not flicker. Once gone it comes back only below 50 °C, and an engine that is already warm when the route
  starts shows nothing. No oil temperature: no dot.
- `warmup = off`, `dpf = off` and `dpf_soon = off` hide the dot, the regeneration and its notice; an engine that is too hot shows even then
  (`status = off` hides all three).
- **Too hot:** `OLEJ 132°C` / `PŁYN 117°C` in red from `hot_oil` (130 °C) or `hot_coolant` (115 °C), held for
  16 s, until 4 °C below. It goes before everything else here. Red means only this; cold is blue (`cold`), on the
  cruise card too.
- **`DPF 610°C`:** only while the particulate filter is being burned clean, to its end. Then a green `DPF OK` for 15 s: the engine may be switched off. `DPF` that goes without it was cut short.
- **`DPF 92%`** in white: a regeneration is near. It stays from 90 % on until the regeneration
  starts; only `DPF OK` goes by itself. It is no reason for the cruise card. The 90 is a guess: a G31 has only been seen at 100 % during a regeneration and 18 % after it. Both DPF signs need the car data reader ([car-data.md](car-data.md)), off by default.

With `cruise_when = auto` (default) the cruise card comes up beyond `cruise_m` only with a reason: one of the above, or
3 °C or less outside (until above 4 °C). It then shows the route's time and arrival in its last line. Without a reason
the maneuver page stays. `cruise_when = always` is the card as before, with the track; with a
small `cruise_km` it is also the quickest way to look at the card.

Oil comes from the MOST reader of the temperatures page (`car/engine_temps_observer.hpp`: a read-only Get of 05/00 fkt
CB8 every 2 s). `status` starts that reader without the temperatures page. The log has a `[Temps]` line a minute and
`[AA cluster] car status: dot ...` at every change.

What MOST does not carry comes from `car-data-reader` ([car-data.md](car-data.md)), a separate process that writes `/tmp/aa-car-status`
(`src/car/car_status.hpp` has the format). nbt-aad reads the file every 2 s on the temperature reader's thread, never on
the picture's, and believes it only while its `seq` keeps counting: a collector that hangs, dies or never ran costs
nothing but its values. A value also goes 90 s after the car last said it, a regeneration after 35 s. To see the pictures in a parked car with a route on, without a collector:

```sh
n=1; while [ $n -lt 30 ]; do printf 'v=1\nseq=%d\noil=85\nregen=1\negt=610\n' $n > /tmp/aa-cs.new
mv /tmp/aa-cs.new /tmp/aa-car-status; n=$((n+1)); sleep 2; done; rm /tmp/aa-car-status
```

![The car status, made-up data](hud-preview/hud-status.png)

`NBT_KOMBI_HUD_BETA=1` / `0` in `nbt-aad.env` wins over the menu. The vector HUD (`vector = on`) goes before the beta.

How the icon is made (`banner_icon.hpp`):

1. kombi-player reads the phone's picture at its full 800 × 480, up to 5 times a second, in place of the scaled map.
2. The card is found by its colour (`#006D6F`, by day and at night), so its place and size may change.
3. The first white shape at its left becomes a mask; the green and the map around it drop out.
4. It is used once two readings in a row (0.2 s apart) agree: while Google Maps moves the card or fades its parts, the
   last icon stays. After a new step it stays a second at most, then the HUD shows its own arrow.
5. The mask is scaled once, when the HUD is drawn, in the look's primary colour.

The distance, bar, lanes and road name come from Android Auto's data, as text drawn for the HUD, with the options of
`hud-vector.conf` below. When there is no card or no icon on it (Waze), the HUD shows its own arrow
instead. The log line `AA_HW_ICON` gives the card, the icon and the time it took.

**Remaining time:** the bar under the card starts with it, written in green, orange or red for the traffic on the way.
It is cut out like the icon, up to the dot before the distance, and drawn under the approach bar in the same colour
(brighter for the HUD). `eta = off` hides it.

**Below the bar** there is one thing at a time: the phone's lanes, else the maneuver after this one ("Then"), else the
remaining time. Google Maps sends only one maneuver, so the next one's icon is cut from the card's "then" row, which it
shows only when that maneuver follows soon. An app that sends a second step gets it drawn.

**Far from the maneuver** (more than twice the bar's range), or when there is nothing to count down to, the bar's place
shows the remaining time, the arrival time and the remaining distance. Each comes from the phone's data when it sends it
(0x8007), else from the bar in its picture.

**The approach bar** is grey while the maneuver is further than its range, amber within it, and light amber for the last
40 m or 4 s. The range follows the car's wheel speed (MOST, already read for Android Auto) and stays the same once the
maneuver is within it, so braking does not refill the bar.

**The road name** (`road_text.hpp`): "w kierunku:", "Kieruj się na", "ul.", "al." at its start and a cut "/..." at its end
are dropped. Polish road numbers at the start become shields: A1..A8, A18, S1..S86 and DK numbers red, European ones (E30) green, three-digit ones
yellow. A bare one- or two-digit number is a national road before a place ("60 Ciechanów"), not in a street's name
("3 Maja", "36 Pułku Piechoty"), also after a road number ("627 3 Maja": only 627 is a shield). A number after a street is an address.
"Netto / Fabryczna 82", and a destination with its address, take two lines.

**Kept free:** 56 x 28 px at the right, above the road name, for warnings from the car and phone (`HudStatusOverlay`, not
drawn yet). Until they are, a road with many lanes may use it. The bottom right corner is no use for them: the car covers it.

Without a card on the map (Waze) the HUD draws its own arrow, with lines 10 % wider than the vector HUD's.

![The HUD beta's pages, made-up data](hud-preview/hud-nav.png)

The sheet is drawn by `make -C milestone-7/tests hud-nav-preview`.

Raw pictures on the USB stick (`frames = on`) work in both views.

To see what a drive's pictures give, on a PC:

```sh
make -C milestone-7/tests hud-beta-preview
milestone-7/tests/build/cluster_video/hud_beta_preview OUTDIR path/to/aa-frames
```

## No destination

Without a route the HUD shows a page of ours instead of the phone's map (`idle`, iDrive: HUD > Navigation > No
destination). It needs the HUD beta or the vector HUD.

![No destination, made-up data](hud-preview/hud-idle.png)

- **quiet** (default): empty. It shows the warm-up dot with the oil temperature, the filter's regeneration, a new track for
  5 s, 3 °C or less outside (5 s large, then a small sign until it is above 4 °C) and too hot until it is over.
- **info**: oil, coolant and outside temperature and the track all the time; ice (5 s) and too hot take the page.
- **map**: the phone's map, as before.

A road alert goes before all of them, and so do the media card and the temperatures page when they are on. The
priorities in "Who gets the picture" do not change: the page stands where the map would.

Only the HUD changes. The car gives the picture either to the HUD or to the cluster; kombi-player tells nbt-aad which
(one byte, `SinkByte`), and the cluster keeps the map. The car says it only once the first picture is there, so the map
can show for a moment after Android Auto starts. An empty page is our black picture, which the HUD shows as nothing; the
area is not handed back to the car. The HUD simulation works on these pages too, without a route.

## The iDrive pages

Everything is under **Settings > HUD**. nbt-aad reads it once a second, so a change shows at once and leaving Settings
does not restart it. Rows that do nothing while another one is off are hidden.

| Page | Rows |
|---|---|
| **HUD** | New HUD (beta) · Look > · Navigation > · Alerts > · Car data > · Demo on the HUD (in P) · Reset HUD settings (two presses) · Debug > |
| Look | the sets full / minimal / mine · colours automatic / day / night (`night`) |
| Navigation | `route`, `eta`, `next`, `lanes`, `shields`, `osm_rings`, `exit_number`, `bar`, `comma` · Long stretch card > (`cruise_km` never / 5 / 10 / 20 / 40, `cruise_when`, `cruise_ice`) · No destination > (`idle` quiet / info / map, `idle_track`, `idle_ice`) |
| Alerts | Road alerts (Yanosik) (`alerts`) · `alert_colour`, `alert_hint`, `alert_amber` 0 / 5, `alert_red` 10 / 15 / 20 |
| Car data | Warm-up dot (`warmup`) · Read the car (flag `car-data`, [car-data.md](car-data.md)) · DPF: show a regeneration (`dpf`) · DPF: say when one is near (`dpf_soon`) · Gearbox in the warm-up (`car-no-gearbox`) |
| **Debug** | whether there is a USB stick and which tests are on · Save this moment (USB) · Turn all tests off (all but the USB log) · Logs > · Looks being tried > · Tests > |
| Logs | Save logs to USB · Record MOST messages · Log extra car data · Save map pictures to USB (`frames`) |
| Looks being tried | Parts of the simpler look > (`time_near`, `arrival`, `rest`, `bar_colour`, `lane_lines`, `alert_word`, `alert_frame`, `large_dist`) · Sizes > (`icon`, `text`, `line`, `road_y` in steps) · Lanes below the HUD's line (`lanes_bmw`) · HUD drawn completely (`vector`) · Raw navigation data (`debug`) |
| Tests | HUD simulation > · Car data: tests > (the reader's state, one probe in P with two presses, `car-rate`, `car-log`) · Load on the head unit > ([load.md](load.md)) · HUD control over SSH (`remote`, [hud-remote.md](hud-remote.md)) |

A **set** writes the on/off rows listed in `kHudSetKeys` (iDrive app) into the menu's file; sizes, distances and colours stay. "Minimal" is
the default look (the alert in a frame), "full" the look before it.
"Mine" is the last look put together by hand: it is kept in `hud-set-mine.conf`, so trying another set does not lose it.
Something new to try goes under Debug; what proves itself moves up.

The pages write their own file, `hud-menu.conf` in the data dir, with the keys of `hud-vector.conf`, which they never
change. Order: defaults, `hud-vector.conf` above any `[profile]`, the menu, then a profile's own lines. A row that was never
pressed is not in the menu's file. "Reset HUD settings" deletes that file. The log has every press (iDrive app) and, after
each change and at the start, `[AA cluster] HUD settings: ...` (nbt-aad).

**HUD simulation** (`hud_simulation.hpp`) shows a cold engine (a warm-up in 40 s, over and over), a filter regeneration, hot
oil or frost with made-up values, to see the pictures without waiting for them. It needs a route and asks nothing of the
car. The bottom line says TEST instead of the road. It ends after 5 minutes and when nbt-aad starts.

## Save this moment

**Debug > Save this moment (USB)** puts what made the HUD's picture into a new folder on the USB stick, for looking at it at home:
`aa-moments/NNNN-YYYYMMDD-HHMMSS/` with

- `moment.json`: the last packet for the HUD, the last messages of the phone (4 steps, 20 positions, as they came), the last 10 road
  alert datagrams, each with its age, the car's speed, and both settings files
- `map.png`: the phone's map, 800 x 480; missing when no map is on the way (HUD drawn completely)
- `hud.png`: the HUD's own picture

The row says whether it worked. nbt-aad keeps the messages in RAM all the time (about 30 kB), so what came shortly before the press is
there too; the two pictures are from the press itself, up to about a second later. At most 100 folders, about 1.3 MB each;
nothing is deleted. It works with `frames` off, and needs Android Auto to have been connected since nbt-aad started.

**The folder shows the route**: road names, distances, the map. It is written only to the stick; the log gets the folder's name.
[tools/hud-tester](../tools/hud-tester/README.md) opens it: choose all three files.

## The demo

**Demo on the HUD (in P)** plays a light show of twelve scenes, about two and a half minutes (`demo/show.hpp`; the Christmas scene only from
1 December to 6 January). A second press stops it. Its readings are made up.

- It plays only while the car stands: in P, or, while the gear is not known, at a wheel speed of 0. It ends as soon as the car
  moves or leaves P, and when the factory navigation or another program takes the picture (`demo/gate.hpp`). When it may not
  start, the press is forgotten after 10 s and the log says why.
- It needs an Android Auto connection with the picture on the HUD. The picture under it comes back when it ends.
- kombi-player draws it, at most `demo_fps` pictures a second (hud-vector.conf, 5 to 60, default 30), and pauses for as long as
  each picture took: about half of one core at most. A slow head unit skips pictures, the show keeps its length. The memory,
  about 3 MB, is taken only while it plays.
- At the end the log has `AA_CLUSTER_DEMO scene=... pictures=... fps=... draw_ms=... worst_ms=... post_ms=...` for each scene.
  The frame rate on a head unit has not been measured yet.

A browser plays the same code: [tools/hud-demo](../tools/hud-demo/README.md).

## Raw map pictures on the USB stick

`frames = on` with `vector = off` saves the phone's own map picture, 800 × 480 and unscaled, while a route is up and
the map or the HUD beta is the picture. Nothing has to be pressed while driving. A picture is taken:

- 1.5 s after every new step (a new maneuver, or its lanes appear)
- once within 200 m of the maneuver
- every minute otherwise

At least 3 s lie between two pictures. They go to `aa-frames/` on the first writable USB stick, the one **Save logs to
USB** uses, but that box need not be ticked: `0012-t34-near.png` is number 12, maneuver type 34. `frames.csv` there has
a line for each: file, time, reason, metres to the maneuver, and the raw Android Auto fields. The pictures show the
map and street names, so look through them before posting any.

A picture is about 1.2 MB. At 300 files in the folder nbt-aad stops saving, and deletes nothing: empty the folder to go
on. The log says `[AA cluster] raw picture saved: ...` or why there is none.

## Who gets the picture

Nothing changes in [the cluster picture's tiers](cluster-picture.md): the vector HUD is only how tier 4
(**Navigation**) is drawn.

- The factory navigation (tier 1) and other programs (tier 2) still make nbt-aad step back.
- The temperatures page (tier 3) still comes first, and **Media card before navigation** still swaps tiers 4 and 5.
- While the vector HUD is up, the phone's map frames are acknowledged but not drawn, as for the media card. When the
  route ends, the map returns with the phone's next keyframe.
- A reroute (the phone says REROUTING for a few seconds) keeps the last maneuver up for 8 s, so the map does not
  flash in between. When the phone says the guidance is over (INACTIVE), the maneuver goes at once.

Log lines: `[AA cluster] vector HUD on: ...` from nbt-aad, and `AA_CLUSTER_NAV renderer=basic size=277x160 ...` from
kombi-player when it first draws (and whenever a picture takes 100 ms or more).

## How it works

| Part | Where |
| --- | --- |
| Android Auto's view → packet fields | `src/cluster/video/nav_vector_view.hpp`, called from `KombiNav::navStatusCallback` (`src/cluster/nav_core.cpp`) |
| Packet (protocol kind 6, versioned, bounds-checked, TLV extensions) | `src/cluster/video/nav_vector.hpp` |
| When it is sent: tier 4, on a change, at most every 250 ms and at least once a second | `src/cluster/video/bridge.cpp` |
| Settings: nbt-aad.env, `hud-vector.conf` | `src/cluster/video/hud_settings.hpp`, `hud_options.hpp`, `hud_options_file.hpp` |
| HUD beta: finding and cutting the icon, reading the full picture | `src/cluster/video/banner_icon.hpp`, `hardware_session.hpp` |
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

To try looks and whole drives at a desk, in a browser: [the HUD tester](../tools/hud-tester/README.md).

```sh
make -C milestone-7/tests check-cluster-video   # packet, renderer, player lifecycle, C++98 header check, previews
make -C milestone-7/tests hud-vector-preview    # PNG + PPM previews in tests/build/cluster_video/hud-vector-preview
```

The previews show the renderer's own pixels, not the HUD's optics, brightness or colours, which are still a car
check. So is how the factory HUD treats the background alpha.

## Diagnostic probe

`make diagprobe` builds a separate program, not part of the package, that asks the car once which filter, exhaust and
gearbox values it gives. It can only send OBD service 01 and UDS service 22 (`src/car/diag_read.hpp`), about 15 requests
at one a second. It ends when the gateway refuses it, but it can't see a tester with a connection of its own. Without `--go GATEWAY_IP` it only prints its list. Run
it by hand with the car parked and nothing on the diagnostic socket. That a B57 answers is not known yet.
