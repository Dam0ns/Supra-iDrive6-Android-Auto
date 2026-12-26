#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# car/cphud.sh on the PC. The path manager's link is played by ln and rm below: ln hides the real file, rm brings it back.
set -u
cd "$(dirname "$0")/.."
T=$(mktemp -d); trap 'rm -rf "$T"' 0
mkdir -p $T/bin $T/pkg $T/r/opt/conn/bin/carplay $T/r/opt/conn/lib/carplay $T/r/var/opt $T/r/dev/shmem
cat > $T/bin/ln <<'X'
#!/bin/sh
/bin/mv "$3" "$3.hidden" && /bin/ln -s "$2" "$3"
X
cat > $T/bin/rm <<'X'
#!/bin/sh
/bin/rm "$@"
for f; do [ -f "$f.hidden" ] && /bin/mv "$f.hidden" "$f"; done
exit 0
X
printf '#!/bin/sh\necho hu-omap\n' > $T/bin/uname
printf '#!/bin/sh\nexit 0\n' | tee $T/bin/slay $T/bin/pidin > $T/pkg/cphud-hg
cp $T/pkg/cphud-hg $T/pkg/cphud-waze
echo hook > $T/pkg/libnbt_carplay_hud_real.so
cp car/*.sh $T/pkg/
chmod +x $T/bin/* $T/pkg/cphud-*
MM=$T/r/opt/conn/bin/carplay/mm-ipod
echo stock > $MM; echo drv > $T/r/opt/conn/lib/carplay/ipod-drvr-iap2.so
fails=0
run() { PATH=$T/bin:$PATH CPHUD_ROOT=$T/r sh $T/pkg/cphud.sh "$@" > $T/out 2>&1; }
want() { if ! eval "$1"; then fails=$((fails + 1)); echo "FAIL: $1"; cat $T/out; fi; }
run check;    want '[ $? = 0 ] && grep -q ^READY $T/out && [ ! -d $T/r/var/opt/aa-cp ]'
run on;       want '[ $? = 0 ] && [ -L $MM ] && [ "$(cat $T/r/var/opt/aa-cp/bin/mm-ipod)" = stock ]'
run on;       want '[ $? = 0 ] && [ "$(cat $T/r/var/opt/aa-cp/bin/mm-ipod)" = stock ]'     # twice: the copy stays BMW's
run ours;     want '[ "$(cat $T/r/var/opt/aa-cp/hud_style)" = ours ]'
echo one > $T/r/dev/shmem/cphud.log
usb() { CPHUD_ROOT=$T/r sh car/usb-log.sh 1; }
mkdir -p $T/r/mnt/umass0100
usb;          want '[ ! -d $T/r/mnt/umass0100/cphud-logs ]'                                   # off: nothing on the stick
run logs on;  usb; want '[ "$(cat $T/r/mnt/umass0100/cphud-logs/*/cphud.log)" = one ]'
/bin/rm -r $T/r/mnt/umass0100; mkdir -p $T/r/fs/usb0
usb;          want '[ "$(cat $T/r/fs/usb0/cphud-logs/*/cphud.log)" = one ]'                      # some units mount it there
run logs off; want '[ ! -f $T/r/var/opt/aa-cp/usb_log ]'
run off;      want '[ $? = 0 ] && [ ! -L $MM ] && [ "$(cat $MM)" = stock ]'
run off;      want '[ $? = 0 ] && [ "$(cat $MM)" = stock ]'                                   # twice: the real file is never deleted
run on; run remove; want '[ "$(cat $MM)" = stock ] && [ ! -d $T/r/var/opt/aa-cp ]'
/bin/mv $MM $MM.x; /bin/ln -s /other $MM
run on;       want '[ $? != 0 ] && [ "$(readlink $MM)" = /other ]'
run off;      want '[ $? != 0 ] && [ "$(readlink $MM)" = /other ]'
/bin/rm $MM; /bin/mv $MM.x $MM; /bin/rm $T/pkg/cphud-hg
run on;       want '[ $? != 0 ] && [ ! -L $MM ]'
[ $fails = 0 ] && echo "car: all passed"
exit $fails
