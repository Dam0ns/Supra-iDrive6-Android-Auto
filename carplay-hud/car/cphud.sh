#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Our HUD in CarPlay, on the head unit. Run it from the folder that holds the three programs and mm-ipod-wrapper.sh.
#
#   cphud.sh check      looks only, changes nothing
#   cphud.sh on         copies the programs to /var/opt/aa-cp and switches CarPlay over, until the head unit restarts
#   cphud.sh off        back to BMW's own mm-ipod at once
#   cphud.sh remove     off, and deletes /var/opt/aa-cp
#   cphud.sh ours | original      the look on the HUD
#   cphud.sh logs on | logs off   copy the logs to a USB stick (they hold street names)
#
# No BMW file is written, renamed or deleted: "on" lays a link of QNX's path manager over mm-ipod. The link lives in memory only,
# so a restart of the head unit always brings the original back. A new mm-ipod starts with every CarPlay connection, so after
# "on" or "off" disconnect the iPhone and connect it again.
R=${CPHUD_ROOT:-}                       # tests only
MM=$R/opt/conn/bin/carplay/mm-ipod
DRV=$R/opt/conn/lib/carplay/ipod-drvr-iap2.so
D=$R/var/opt/aa-cp
HERE=${0%/*}; [ "$HERE" = "$0" ] && HERE=.
FILES="libnbt_carplay_hud_real.so cphud-waze cphud-hg mm-ipod-wrapper.sh usb-log.sh"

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
    chmod 755 "$D/bin/mm-ipod" "$D/cphud-waze" "$D/cphud-hg" "$D/libnbt_carplay_hud_real.so" "$D/mm-ipod-wrapper.sh" "$D/usb-log.sh" || die "chmod"
    ours || ln -sP "$D/mm-ipod-wrapper.sh" "$MM" || die "could not make the link"
    ours || { linked && rm -f "$MM"; die "the link does not look right"; }
    echo "ON until the head unit restarts. Disconnect the iPhone and connect it again."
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
    remove) off && rm -rf "$D" && echo "REMOVED: $D" ;;
    ours | original) style "$1" ;;
    logs) logs "$2" ;;
    *) echo "usage: cphud.sh check | on | off | remove | ours | original | logs on | logs off"; exit 2 ;;
esac
