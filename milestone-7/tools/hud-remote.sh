#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
# The HUD on command (docs/hud-remote.md). Runs on the head unit, also straight from the laptop:
#   ssh <car> 'sh -s show "turn = right; dist = 200 m"' < tools/hud-remote.sh
#   show "KEY = VALUE; ..."   puts it on the HUD and prints what became of it
#   off                       back to the normal picture
#   status                    what nbt-aad said last
#   picture                   saves what the HUD shows now in /tmp/aa-hud-picture.png
# HUD_REMOTE_DIR replaces /tmp (tests). Only the shell, mv, rm, cat and sleep.
dir=${HUD_REMOTE_DIR:-/tmp}
command_file=$dir/aa-hud-remote
status_file=$dir/aa-hud-remote.status

# Waits up to about 4 s until the file is gone.
taken() {
    n=0
    while [ -e "$1" ]; do
        n=$((n + 1))
        if [ "$n" -gt 4 ]; then return 1; fi
        sleep 1
    done
}

send() {
    rm -f "$status_file"
    echo "$1" > "$command_file.new" && mv "$command_file.new" "$command_file" || exit 1
    if ! taken "$command_file"; then
        rm -f "$command_file"
        echo "no answer: nbt-aad does not run, Android Auto is not connected, or this build has no HUD control" >&2
        exit 1
    fi
    sleep 1   # the car's answer about BMW's part comes a moment later
    if [ -e "$status_file" ]; then cat "$status_file"; else echo "taken, but nothing was said" >&2; exit 1; fi
    read -r word rest < "$status_file"
    case $word in refused:|error:) exit 1 ;; esac
}

case $1 in
    show) shift; [ -n "$*" ] || { echo "show what?" >&2; exit 2; }; send "$*" ;;
    off) send off ;;
    status) if [ -e "$status_file" ]; then cat "$status_file"; else echo "nothing yet"; fi ;;
    picture)
        rm -f "$dir/aa-hud-picture.png"
        : > "$dir/aa-hud-picture.request" || exit 1
        if taken "$dir/aa-hud-picture.request" && [ -e "$dir/aa-hud-picture.png" ]; then echo "$dir/aa-hud-picture.png"
        else rm -f "$dir/aa-hud-picture.request"; echo "no picture: nothing of ours is on the HUD" >&2; exit 1; fi ;;
    *) echo "usage: show \"KEY = VALUE; ...\" | off | status | picture" >&2; exit 2 ;;
esac
