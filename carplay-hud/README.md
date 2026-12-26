# Our HUD in CarPlay

Puts this repo's HUD renderer into [ftojke/BMW-iDrive6-CarPlay-HUD](https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD)
(0.9.1-beta, commit `e138c59`), for a BMW with iDrive 6 and factory CarPlay. Only the drawing: no DPF, no road alerts.

**Builds for QNX; not in a car yet.**

## How it works

Their hook inside `mm-ipod` reads CarPlay's route messages and writes the current maneuver to
`/dev/shmem/cphud_hg.state`. Their process `cphud-hg` reads that and shows the 277x160 picture. Our patch adds to the
state file what our renderer needs (CarPlay's own maneuver type, the roundabout's other arms, the next maneuver, the
destination's distance and time) and gives `cphud-hg` a second look:

| look | far away | near |
| --- | --- | --- |
| `original` (default) | the car's own arrow | from 220 m their picture |
| `ours` | our picture | our picture |

`src/our_hud.hpp` is the whole second look. It uses the renderer straight from `milestone-7/src`, so a fix there reaches
both cars. Only one look is ever on the HUD: ours sends the cluster a route without an arrow or texts.

If our picture can't be shown, the car's own arrow takes over for the rest of the route. BMW's own navigation still wins,
as in the original.

## Where the route data comes from

ftojke's hook works at fixed addresses in one `ipod-drvr-iap2.so` (firmware Y21432J) and does nothing on any other. The
X4 has `NBTevo_R19144I`, so the hook here takes the data from the iAP2 link instead: `rghook.c` of
[st1ng/nbtevo-carplay-advanced](https://github.com/st1ng/nbtevo-carplay-advanced) (1.5.x, commit `9234ed9`) wraps
`read()` and `write()` of `mm-ipod`, which don't depend on the firmware. ftojke's decoder and the rest stay as they are
(`CP_LINK_HOOK` in `hook/cp_hook.c`).

If the iPhone refuses what we add to the head unit's identification, nothing is added again until the head unit
restarts, so CarPlay itself keeps working. Logs: `/dev/shmem/cphud.log` and `/dev/shmem/cphud_link.log`.

## The switch

One word in a file, read once a second, no restart:

```sh
echo ours > /var/opt/aa-cp/hud_style        # stays after a restart
echo original > /dev/shmem/cphud_style      # until the next restart, wins over the other one
```

No file means `original`.

## Build and test

```sh
./prepare.sh                 # fetches both projects at the pinned commits and patches them, into build/
make check                   # host tests; example pictures go to build/preview
QNX_LICENSE_DIR=... ./build-qnx.sh
```

The three programs in `build/qnx` belong together. Don't mix them with the ones of an ftojke release.

## In the car

ftojke's installer refuses this firmware and renames BMW's `mm-ipod`. `car/cphud.sh` changes no BMW file: it lays a link in
memory over `mm-ipod`, so a restart of the head unit always brings the original back. Copy it to the head unit in one folder
with `car/mm-ipod-wrapper.sh`, `car/usb-log.sh` and the three programs, then:

```sh
sh cphud.sh check      # looks only
sh cphud.sh on         # until the next restart; connect the iPhone again
sh cphud.sh ours       # or: original
sh cphud.sh logs on    # copies the logs to a USB stick, cphud-logs/<time>; they hold street names. Or: logs off
sh cphud.sh off        # or: remove
```

After a good test it can start by itself:

```sh
sh cphud.sh autostart on     # or: autostart off, before you want the original for good
```

The way in is NBTApps, not a BMW file: its iDrive plugin starts the agent's launcher with the head unit, and one line in that
script (`/var/opt/nbtapp/agent/<version>/nbtlaunch.sh`) starts `/var/opt/aa-cp/cphud.sh boot`, which lays the link again. So
NBTApps must be set to start with the car, and an update of its agent takes the line away. After three starts in a row that
did not last five minutes it leaves the head unit alone. An iPhone that connects before the link is there has to connect once
more. `/dev/shmem/cphud_boot.log` says what the last start did. Not tried in a car yet.

## Before the car

- Don't update the firmware for this: CarPlay in the X4 was unlocked with a code that may not survive an update.
- Back up the FSC codes and the coding first.
- The link hook hasn't been tried on R19144I.
- Unknown until a drive: which of the fields Google Maps fills in. Apple's messages have them all. What is missing is
  left out of the picture.
- Waze sends no route data; ftojke reads its banner from the screen, so Waze has to be visible.

## Licence

PolyForm Noncommercial 1.0.0, like all three projects. `rghook.c` is st1ng's, with ghackt's changes.

Required Notice: Copyright (c) 2026 ftojke - BMW-iDrive6-CarPlay-HUD (https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD)
Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
