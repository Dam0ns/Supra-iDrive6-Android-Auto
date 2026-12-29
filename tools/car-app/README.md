<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Wgrywarka G31

A small Windows program for one car, a BMW G31 with our Android Auto from NBTApps. It installs a package (`binaries-*`), checks
what is in the car, puts an earlier version back, fetches logs and pictures, and changes the settings. One `.exe`, nothing to
install. The window is a page in Edge that the program serves on 127.0.0.1, only to itself.

The way to the car: laptop, USB cable (`adb forward`), NBTApps on the phone ("Let other apps connect", ports 2222 to 2231),
Bluetooth, the head unit's SSH.

Without a cable ("Przez tunel"): `nbt-relay-client.exe`, which must lie beside this program, goes to Damian's relay server and
from there to the tunnel app on the phone, then NBTApps as above. SSH is end to end, so the host key and our key are checked
the same way. One code from the phone makes one tunnel. When it drops during a job, the job waits up to 30 minutes for a new
code and goes on, but only with the car it began with. The tunnel closes after 30 minutes without a job, and with the program.
Only `wss://` is accepted. The token goes to the client in its environment, is never logged, and is kept only when asked,
encrypted for this Windows user (DPAPI) in `wgrywarka-dane\stan.json`.

## Folder

Put `Wgrywarka-G31.exe` into the folder that has `binaries-*` and `car-link`, or one below it. It uses
`car-link\platform-tools\adb.exe`, the key `car-link\id_ed25519_car`, and the host keys in `car-link` (the G31) and
`car-link-x4` (the X4). It writes only to `wgrywarka-dane` (copies of the car's programs and settings, the log `dziennik.txt`,
its own keys) and `logi`. The copies of settings can hold a Wi-Fi password: do not share them.

## What an install does

1. The package: all files there, ARM programs, checksums as its text files say, never a withdrawn one (`revoked` in `packages.go`, or a
   file `NIE-WGRYWAC.txt` in its folder whose first line says why).
2. The car: the G31 by host key and folders, not the X4; Android Auto stopped; gear P (`/dev/shmem/nbt-aad-gear`).
3. Copies of the settings and of the installed programs on the laptop.
4. Libraries and functions the new programs need and the old ones did not: looked for in the car, else it asks.
5. Only the files that differ go to the car, beside the old ones, and are read back.
6. One script on the head unit renames them into place. It ignores a broken link, and puts everything back when a step fails.
   BMW's partition is writable only for that time. Only our own files are touched.
7. All files are read again and compared. A difference brings the old version back, and that is read again too.

While a job runs the laptop does not fall asleep, and a second copy of this program can start none.

It never starts, stops or restarts anything in the car.

## Roundabout base

`roundabouts.bin` (from `tools/osm-roundabouts`) comes from the package or from `osm-ronda` beside the packages, whichever has
the newer map. It goes into the data folder with an install, or alone. It is checked, sent under another name, read back and
renamed. A newer one in the car stays, and a rollback does not touch it. The car needs no restart for it.

`roundabout-ways.bin` beside it holds the roads that lead to the roundabouts of exactly that base (same map date, roundabouts
and arms, else it is refused). Both are sent and read back first and get their names together. It also goes in alone when the
car has the same base without it. Without it the car recognises a roundabout from about 200 m.

## Logs for somebody else

"Kopia logów do wysłania" makes a zip of fetched logs without streets, music, phone and network names, addresses and
positions (`privacy.go`): what is not known to be harmless is hidden. Pictures stay out, the originals stay as they are.

## Error numbers

Each error in the window has a number from `errors.go`. Numbers are never used again for something else.

## Build and test

```
go test ./...
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -trimpath -ldflags "-H windowsgui -s -w" -o Wgrywarka-G31.exe .
```

The tests run every script with `sh` in a folder that stands for the car, over a real SSH connection, also with failing
commands and links that break. `CAR_APP_SERVE=/tmp/url go test -run TestServe .` shows the window against that car.
