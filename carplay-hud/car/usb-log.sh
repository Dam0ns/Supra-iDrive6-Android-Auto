#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Copies our logs from memory to a USB stick (/mnt/umass*, else /fs/usb*) while /var/opt/aa-cp/usb_log exists: "cphud.sh logs on" / "logs off".
# One folder per start, <stick>/cphud-logs/<time>; a log is copied only when it has changed. Started by mm-ipod-wrapper.sh.
# The logs hold street names. usage: usb-log.sh [rounds]     (rounds and CPHUD_ROOT: tests only)
R=${CPHUD_ROOT:-}
D=$R/var/opt/aa-cp
S=$R/dev/shmem
left=${1:-0}
echo $$ > $S/cphud_usb.pid
name=`date +%Y%m%d-%H%M%S 2>/dev/null`
name=${name:-start}-$$
dir=
seen=
while :; do
    if [ -f $D/usb_log ]; then
        if [ -z "$dir" ] || [ ! -d "$dir" ]; then       # no stick yet, or it was pulled out
            dir= seen=
            for m in $R/mnt/umass* $R/fs/usb*; do
                [ -d "$m" ] && mkdir -p "$m/cphud-logs/$name" 2>/dev/null && dir=$m/cphud-logs/$name && break
            done
        fi
        now=`ls -l $S/cphud*.log 2>/dev/null`
        if [ -n "$dir" ] && [ "$now" != "$seen" ]; then
            ok=1
            for f in $S/cphud*.log; do
                [ -f "$f" ] || continue
                cp "$f" "$dir/new.tmp" 2>/dev/null && mv -f "$dir/new.tmp" "$dir/${f##*/}" 2>/dev/null || ok=0
            done
            [ $ok = 1 ] && seen=$now
        fi
    fi
    left=$((left - 1))
    [ $left = 0 ] && break
    sleep 10
done
rm -f $S/cphud_usb.pid
