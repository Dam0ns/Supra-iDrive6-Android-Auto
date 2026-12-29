#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Our HUD in CarPlay, on the head unit. Run it from the folder that holds the three programs and mm-ipod-wrapper.sh.
#
#   cphud.sh check      looks only, changes nothing
#   cphud.sh on         copies the programs to /var/opt/aa-cp and switches CarPlay over, until the head unit restarts
#   cphud.sh off        back to BMW's own mm-ipod at once
#   cphud.sh remove     off, and deletes /var/opt/aa-cp
#   cphud.sh autostart on | off   after "on" worked: switches over by itself after every restart (see boot below)
#   cphud.sh ours | original      the look on the HUD
#   cphud.sh logs on | logs off   copy the logs to a USB stick (they hold street names)
#
# No BMW file is written, renamed or deleted: "on" lays a link of QNX's path manager over mm-ipod. The link lives in memory only,
# so a restart of the head unit always brings the original back (with autostart: "autostart off" first). A new mm-ipod starts with every CarPlay connection, so after
# "on" or "off" disconnect the iPhone and connect it again.
R=${CPHUD_ROOT:-}                       # tests only
MM=$R/opt/conn/bin/carplay/mm-ipod
DRV=$R/opt/conn/lib/carplay/ipod-drvr-iap2.so
D=$R/var/opt/aa-cp
HERE=${0%/*}; [ "$HERE" = "$0" ] && HERE=.
FILES="libnbt_carplay_hud_real.so cphud-waze cphud-hg mm-ipod-wrapper.sh usb-log.sh cphud.sh"
A=$R/var/opt/nbtapp/agent               # NBTApps, which its iDrive plugin starts with the head unit
MARK="# cphud autostart"

die() { echo "STOP: $*. Nothing was switched on."; exit 1; }
same() {     # not every head unit has cmp
    for t in cmp diff; do
        if command -v $t >/dev/null 2>&1; then $t "$1" "$2" >/dev/null 2>&1; return; fi
    done
    a=`cksum < "$1" 2>/dev/null`; [ -n "$a" ] && [ "$a" = "`cksum < "$2" 2>/dev/null`" ]
}
stop_helpers() {
    slay -s TERM -Q cphud-hg 2>/dev/null
    slay -Q cphud-waze 2>/dev/null
    p=
    [ -r "$R/dev/shmem/cphud_usb.pid" ] && read p < "$R/dev/shmem/cphud_usb.pid"
    [ -n "$p" ] && kill "$p" 2>/dev/null
    rm -f "$R/dev/shmem/cphud_usb.pid"
}
linked() { [ -L "$MM" ]; }
ours() { linked && case "`ls -l "$MM"`" in *"$D/mm-ipod-wrapper.sh"*) true ;; *) false ;; esac; }

# The version of the NBTApps agent in use brings its own launcher script; one line in it starts "cphud.sh boot".
launcher() {
    v=; [ -r "$A/current" ] && read v < "$A/current"
    L=$A/$v/nbtlaunch.sh
    [ -n "$v" ] && [ -f "$L" ]
}
hooked() { [ -f "$D/autostart" ] && launcher && grep "$MARK" "$L" >/dev/null 2>&1; }
swap_launcher() {        # $L.cphud in place of $L, if the shell can read it
    chmod 755 "$L.cphud" && sh -n "$L.cphud" 2>/dev/null && mv -f "$L.cphud" "$L" && return 0
    rm -f "$L.cphud"; return 1
}

autostart() {
    case "$1" in
        on)
            ours || die "switch it on first and try it with the iPhone"
            launcher || die "NBTApps is not there"
            [ -f "$A/autostart" ] || die "NBTApps itself does not start with the car: tick Enable autostart in the phone app"
            if ! grep "$MARK" "$L" >/dev/null 2>&1; then
                { read -r first; echo "$first"
                  echo "[ -f $D/cphud.sh ] && /bin/ksh $D/cphud.sh boot < /dev/null > /dev/null 2>&1 &   $MARK"
                  cat; } < "$L" > "$L.cphud" || die "could not write next to $L"
                grep -v "$MARK" "$L.cphud" > "$D/launcher.tmp"
                same "$L" "$D/launcher.tmp" || { rm -f "$L.cphud" "$D/launcher.tmp"; die "the changed launcher does not look right"; }
                rm -f "$D/launcher.tmp"
                swap_launcher || die "could not change $L"
            fi
            rm -f "$D/boots"; : > "$D/autostart"
            : > "$BOOTED"                    # this start of the head unit is done
            echo "autostart: on. An update of the NBTApps agent takes it away: run this again then." ;;
        off)
            rm -f "$D/autostart" "$D/boots"  # without it "boot" does nothing, whatever the launcher holds
            if launcher && grep "$MARK" "$L" >/dev/null 2>&1; then
                grep -v "$MARK" "$L" > "$L.cphud" && swap_launcher || die "autostart is off, but its line is still in $L"
            fi
            echo "autostart: off" ;;
        *) echo "usage: cphud.sh autostart on | autostart off"; exit 2 ;;
    esac
}

# Once per start of the head unit. Three starts in a row that did not last five minutes: no more until "autostart on".
BOOTED=$R/dev/shmem/cphud_booted
boot() {
    [ -f "$D/autostart" ] && [ ! -f "$BOOTED" ] || return 0
    : > "$BOOTED"
    exec > "$R/dev/shmem/cphud_boot.log" 2>&1
    date
    n=; [ -r "$D/boots" ] && read n < "$D/boots"
    case "$n" in [0-9]) ;; *) n=0 ;; esac
    [ $n -lt 3 ] || die "three starts in a row did not last"
    echo $((n + 1)) > "$D/boots"
    n=0                                      # the head unit lays out /opt while it starts
    while [ ! -f "$MM" ] && [ $n -lt 60 ]; do sleep 1; n=$((n + 1)); done
    echo "waited $n s; mm-ipod before the switch:"
    pidin -p mm-ipod arg 2>/dev/null
    if ! ours; then
        linked && die "another project's link is on mm-ipod"
        same "$MM" "$D/bin/mm-ipod" || die "mm-ipod is not the one we copied"
        ln -sP "$D/mm-ipod-wrapper.sh" "$MM" && ours || { linked && rm -f "$MM"; die "could not make the link"; }
    fi
    echo "ON"
    sleep ${CPHUD_BOOT_OK:-300}              # tests only: shorter
    rm -f "$D/boots"
}

look() {
    bad=0
    case "`uname -n`" in hu-omap) echo "ok   head unit: hu-omap" ;; *) echo "BAD  not the head unit: `uname -n`"; bad=1 ;; esac
    for f in "$MM" "$DRV"; do
        if [ -f "$f" ]; then echo "ok   `ls -l "$f"`"; cksum "$f" 2>/dev/null; else echo "BAD  missing: $f"; bad=1; fi
    done
    if ours; then echo "ok   our link is on"
    elif linked; then echo "BAD  another project's link is on mm-ipod"; bad=1
    elif [ -f "$MM.real" ]; then echo "BAD  another project has renamed mm-ipod"; bad=1
    else echo "ok   mm-ipod is BMW's own"; fi
    for f in $FILES; do [ -f "$HERE/$f" ] || { echo "BAD  missing here: $f"; bad=1; }; done
    [ $bad = 0 ] || return 1
    same "$MM" "$MM" && echo "ok   copies can be compared" || { echo "BAD  no cmp, diff or cksum here"; bad=1; }
    # LD_BIND_NOW: every function the programs need is looked up now, not on its first call during a drive
    if LD_BIND_NOW=1 LD_PRELOAD="$HERE/libnbt_carplay_hud_real.so" NBT_CARPLAY_SELFTEST=1 uname >/dev/null 2>&1
    then echo "ok   the hook loads"; else echo "BAD  the hook does not load"; bad=1; fi
    for f in cphud-waze cphud-hg; do
        if LD_BIND_NOW=1 "$HERE/$f" --selftest >/dev/null 2>&1; then echo "ok   $f runs"; else echo "BAD  $f does not run"; bad=1; fi
    done
    if "$HERE/cphud-hg" --inspect; then echo "ok   the way to the HUD"; else echo "BAD  the way to the HUD"; bad=1; fi
    if hooked; then echo "ok   autostart is on"; else echo "ok   autostart is off"; fi
    echo "mm-ipod running now (connect the iPhone to see it):"
    pidin -p mm-ipod arg 2>/dev/null
    df -k "$R/var/opt" 2>/dev/null
    return $bad
}

off() {
    if ours; then rm -f "$MM"; fi           # the link only; never reached for a real file
    stop_helpers
    linked && die "another project's link is on mm-ipod"
    [ -f "$MM" ] || die "mm-ipod is not there, restart the head unit"
    echo "OFF: BMW's own mm-ipod is back. Connect the iPhone again."
    hooked && echo "Autostart is still on: it switches over again after a restart. To stop that: autostart off"
    return 0
}

on() {
    look || die "the check found a problem"
    if ! ours; then
        mkdir -p "$D/bin" && cp "$MM" "$D/bin/mm-ipod" && same "$MM" "$D/bin/mm-ipod" || die "could not copy mm-ipod"
    fi
    [ -f "$D/bin/mm-ipod" ] || die "the copy of mm-ipod is missing, run off first"
    stop_helpers
    for f in $FILES; do                      # a new file and a rename: a running mm-ipod keeps its old hook
        cp "$HERE/$f" "$D/$f.new" && same "$HERE/$f" "$D/$f.new" && mv -f "$D/$f.new" "$D/$f" || die "could not copy $f"
    done
    chmod 755 "$D/bin/mm-ipod" "$D/cphud-waze" "$D/cphud-hg" "$D/libnbt_carplay_hud_real.so" "$D/mm-ipod-wrapper.sh" "$D/usb-log.sh" "$D/cphud.sh" || die "chmod"
    ours || ln -sP "$D/mm-ipod-wrapper.sh" "$MM" || die "could not make the link"
    ours || { linked && rm -f "$MM"; die "the link does not look right"; }
    if hooked; then echo "ON, also after a restart."; else echo "ON until the head unit restarts."; fi
    echo "Disconnect the iPhone and connect it again."
}

style() { mkdir -p "$D" && echo "$1" > "$D/hud_style" && rm -f "$R/dev/shmem/cphud_style" && echo "look: $1"; }

logs() {
    case "$1" in
        on) mkdir -p "$D" && : > "$D/usb_log" && echo "logs to USB: on" ;;
        off) rm -f "$D/usb_log"; echo "logs to USB: off, wait 10 s before you pull the stick out" ;;
        *) echo "usage: cphud.sh logs on | logs off"; exit 2 ;;
    esac
}

case "$1" in
    check) if look; then echo "READY"; else echo "NOT READY"; exit 1; fi ;;
    on) on ;;
    off) off ;;
    autostart) autostart "$2" ;;
    boot) boot ;;
    remove) autostart off && off && rm -rf "$D" && echo "REMOVED: $D" ;;
    ours | original) style "$1" ;;
    logs) logs "$2" ;;
    *) echo "usage: cphud.sh check | on | off | remove | autostart on | autostart off | ours | original | logs on | logs off"; exit 2 ;;
esac
