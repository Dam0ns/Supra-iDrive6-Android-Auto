#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 ftojke - BMW-iDrive6-CarPlay-HUD (https://github.com/ftojke/BMW-iDrive6-CarPlay-HUD)
# In place of mm-ipod while cphud.sh is on (after ftojke's wrapper). Only the CarPlay one (iap2_Wifi.cfg) gets the hook, not the
# Bluetooth one, and only if the hook loads into a throwaway program first. Anything wrong: mm-ipod as BMW made it.
D=/var/opt/aa-cp
B=$D/bin/mm-ipod
[ -x $B ] || B=/fs/sda0/opt/conn/bin/carplay/mm-ipod
HOOK=$D/libnbt_carplay_hud_real.so
case "$*" in
    *iap2_[Ww]i[Ff]i*)
        if [ -r $HOOK ] && LD_BIND_NOW=1 LD_PRELOAD=$HOOK NBT_CARPLAY_SELFTEST=1 /bin/uname >/dev/null 2>&1; then
            for p in cphud-waze:cphud_waze cphud-hg:cphud_hg; do
                pid=
                [ -r /dev/shmem/${p#*:}.pid ] && read pid < /dev/shmem/${p#*:}.pid
                if [ -z "$pid" ] || ! kill -0 "$pid" 2>/dev/null; then
                    LD_BIND_NOW=1 $D/${p%:*} --selftest >/dev/null 2>&1 && $D/${p%:*} </dev/null >/dev/null 2>&1 &
                fi
            done
            pid=
            [ -r /dev/shmem/cphud_usb.pid ] && read pid < /dev/shmem/cphud_usb.pid
            if [ -z "$pid" ] || ! kill -0 "$pid" 2>/dev/null; then
                $D/usb-log.sh </dev/null >/dev/null 2>&1 &
            fi
            export LD_PRELOAD=$HOOK NBT_CARPLAY_HUD=1 NBT_CARPLAY_LOG=/dev/shmem/cphud.log
            [ -f /dev/shmem/cphud.debug ] && export NBT_CARPLAY_DEBUG=1
        fi
        ;;
esac
exec $B "$@"
