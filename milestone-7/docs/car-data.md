# Car data: the particulate filter and the gearbox oil

Oil, coolant and outside temperature, gear and speed are on the head unit's MOST bus anyway. The particulate filter's
regeneration and the gearbox oil are not: somebody has to ask the engine and the gearbox. `car-data-reader` does that,
rarely, only while driving, and without the network connection a diagnostic cable uses.

**Off by default. Built and tested on the desk against a made-up car only: not tried in a car, not built for QNX yet.**
Whether the head unit's tunnel answers on a G31 is the first thing to find out ([first steps](#in-the-car-first)).

## The pieces

| Piece | Does |
|---|---|
| `car-data-reader` (`tools/car_data_reader.cpp`) | a process of its own; asks, writes the answers to a small file. If it hangs or dies, the values disappear from the HUD and nothing else happens |
| nbt-aad (`src/car/car_data_host.hpp`) | starts the reader while the setting is on and says every 2 s whether it may ask now, from gear and speed. Asks the car nothing itself |
| the HUD (`docs/hud-vector.md`, "Car status") | draws `DPF 610°C` and the warm-up dot from the file |

Install `car-data-reader` next to `nbt-aad` and `chmod +x` it. Without it the setting only leaves a line in the log.

## Settings

Files in the data dir (`/var/opt/aa`, or the package's), looked at once a second, no restart:

| File | Means |
|---|---|
| `car-data` | exists = on |
| `car-no-gearbox` | exists = the gearbox is never asked |
| `car-rate` | `slow` 60 s, `normal` 30 s (also without the file), `fast` 10 s; `fast` goes back to `normal` when the reader starts |
| `car-log` | exists = every message to and from the tunnel in nbt-aad.log |
| `car-probe.request` | asks for the one-shot probe; the reader removes it. Not carried out when it is older than 10 s or the car is not in P. Works with `car-data` off too |

`warm_gearbox` in `hud-vector.conf` (40, 20..70 °C) is the gearbox temperature the warm-up dot waits for.

`/tmp/aa-car-data-status` tells the state: `v=1 seq=N state=S requests=N`, S = `waiting` (not driving), `asking`,
`busy`, `silent`, `unsupported`, `cable`, `probe`. No file, or a `seq` that stands still for 10 s = not running.

## When it asks

- From **one minute after the car first moved** until the gear has been in **P for one minute**. Never at engine start.
- The car reports P (raw 3) only for P; N is 1, R 2, D 4 to 14. A traffic light with Start-Stop stays in D, so nothing
  pauses there. P for less than a minute does not end the drive either.
- The engine: all six values in one request every 30 s, every 10 s while the filter burns. The gearbox: every 30 s until
  its oil is 2 °C above `warm_gearbox`, then not again on this drive. That is 2 requests a minute, 4 while warming up, 6 to 8
  in a regeneration. One at a time, at least 2 s apart.

## When something goes wrong

Per ECU, and per value of the engine. A new drive starts afresh.

| Answer | Then |
|---|---|
| `7F 22 31` (also 11, 12) from the gearbox | the gearbox is not asked again on this drive; the engine goes on |
| the same from the engine for the whole list | each value is tried once alone; from then on the list holds the ones that exist |
| nothing, or another refusal, three times in a row | that ECU is left alone on this drive; the other one goes on |
| `78`, response pending | keeps waiting, up to 5 s for one request; never counts as a miss |
| `21`, busy, from the tunnel or an ECU | nobody is asked for 5 minutes; never counts as a miss |
| the MOST server is gone | a minute's pause; after the third time quiet for this drive |
| an engine type that is not on the list | shows nothing of the engine and never asks it again |

## How old a value may get

`/tmp` is a RAM disk on the head unit. The reader refuses to run where it is not. Files are written as `.tmp` and
renamed. (`/dev/shmem` can't do that: QNX has no `rename()` there.)

The HUD drops the regeneration and its temperature **35 s** after the engine last said them, everything else after **90 s**
(`engine_age`, `gearbox_age` in the file). If the file itself stands still, everything goes after 10 s. So a `DPF 610°C`
never stays frozen, whether the engine, the reader or nbt-aad stopped.

A regeneration flag that has never been seen at 0 is believed only with 450 °C or more before the filter.

## When a regeneration is over

`src/car/regeneration.hpp`. The engine's flags start it, but they can go out early: on a G31 (30.12.2026) after 4.5 minutes,
while the soot fell from 24.9 to 16.7 g in the next 5. So once they have been on in this drive, `regen=1` stays for as long as

- the soot falls, at least 0.5 g in 90 s, and
- the exhaust before the filter has been at 450 °C or more in the last 45 s.

It is **finished** only when the engine's own counter (km since the last regeneration) starts again near 0, in two answers in
a row and with the flags off. The file then has `regen_done=` (seconds since) for a minute and the HUD shows a green
`DPF OK` for 15 s. When the burning just stops, `DPF` goes and no `OK` follows. On that drive the counter went from
632 to 2 km, with 7.9 g left. `regen_flag=` in the file is the flags alone.

The log has a `filter:` line with load, soot, km, exhaust and the raw flags whenever the load moves by a point or a flag
changes, and every 30 s of a regeneration.

In P the car is asked for one more minute only, so `DPF` goes from the HUD of a parked car soon after, and that does not mean
that the filter is done.

## The tunnel, routine 0F0B

Function 050 of MOST function block 06/F0 takes `31 01 0F0B <ecu> <length> <request>` and gives back
`71 01 0F0B <ecu> <length> <answer>`. What iDriveDeck's sources say about it
(`source/native/src/common/most/most_link.c`, `most_proto.c`):

- **Every request is complete in itself.** Each is a fresh `31 01` with one request inside. There is no `31 02`
  (stop routine) or `31 03` (results) anywhere in the sources.
- **The clean-up is only the head unit's own:** unregister the key, unregister the client, end the DSI loop. iDriveDeck
  also lets a timer kill its process without any of it.
- **Not provable from sources:** what the car keeps to itself after a request nobody waits for. One project
  ([NBTFoundry/manager PR 11](https://github.com/NBTFoundry/manager/pull/11)) reports that the tunnel can answer busy
  (`31 21`) for a while after an ignored one. We treat that as busy: 5 minutes of quiet. To be checked in the car by
  killing the reader in the middle of a request.

Only what `allowedRead()` in `src/car/car_data.hpp` lists can be put into the wrapper: `22 F150`, the six engine values,
`22 DA12`, and ten OBD `01` values. No session change, no write, no other routine, no fault clearing, no forced
regeneration, and not the VIN.

## A diagnostic cable

- The reader never opens the gateway connection (HSFZ, port 6801), so a laptop connects as if it were not there.
- Parked, it is quiet.
- **Noticing a plugged-in cable is only an idea so far.** Owners of F-series cars (M140i, F22) say their head unit sees
  the gateway only with the cable in. A G31 has a BDC instead of a FEM and may differ. The schedule has the state
  (`cable`, tested), but nothing sets it until the car has shown a sign that can be trusted. Until then: when logging
  with a cable or a wireless OBD adapter while driving, switch `car-data` off.

## In the car first

Each step needs a go-ahead at the car. Parked in P, engine running, no cable or app at work:

```sh
/opt/aa/car-data-reader            # says what it would ask, sends nothing
/opt/aa/car-data-reader --probe    # asks everything once: about 20 requests, one a second
```

It prints every message in full, sent and received, of both sets: the standard OBD values DPFDeck uses (`01 7A 7B 7C 8B`,
only those the engine lists) and BMW's own numbers the Diesel app uses, one by one and then all six at once, plus the
types of the engine and the gearbox. Compare them with BimmerLink or ISTA. It stops by itself at "busy".

Then the same with the cable plugged in, and `vinprobe -q -z` without and with it, to see whether the gateway shows up.

## Where it comes from

- The tunnel's bytes and the order of the steps: [iDriveDeck](https://github.com/inotbarnacle/iDriveDeck), MIT License,
  Copyright (c) 2026 ID6 Apps contributors. Written anew here on this project's own MOST client.
- The engine's numbers and scales: facts from BMW's public diagnostic descriptions, found through the Diesel app in
  [Hubert-Rybak/bmw-apps](https://github.com/Hubert-Rybak/bmw-apps), whose author checked them on a G05 40d (DDE 8.3). That
  repository's MIT license names its app kit, not the Diesel app, so none of the app's code is used.
