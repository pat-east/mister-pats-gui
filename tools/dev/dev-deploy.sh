#!/bin/sh
# Build, copy the GUI library and the backup scripts to the MiSTer and restart the GUI and the API service. No reboot.
# For a new version number, a new loader or a new MiSTer program use tools/dev/deploy.sh (it reboots).
set -eu
cd "$(dirname "$0")/../.."
DEVICE=${DEVICE:-root@192.168.64.163}
VERSION=$(sed -n 's/^VERSION[[:space:]]*:=[[:space:]]*//p' release.mk)
LIB=mister-pats-gui-$VERSION.so
mkdir -p build/check
make -j8 > build/check/arm.log 2>&1 || { grep -E 'error:|Error [0-9]' build/check/arm.log | head -15; exit 1; }
echo "built $LIB"
# The symbols of what goes to the device, kept past later builds (tools/dev/device.sh crash).
mkdir -p build/deployed
cp "build/$LIB" "build/$LIB.debug" build/deployed/
hash() { shasum -a 256 "$1" | cut -d' ' -f1; }
quiet() { grep -viE 'post-quantum|store now|openssh' >&2 || :; }
stage=/tmp/dev-deploy
ssh -o BatchMode=yes "$DEVICE" "mkdir -p $stage" 2>/dev/null || { echo "cannot reach $DEVICE" >&2; exit 1; }
scp -q "build/$LIB" tools/backup-mister-pat.sh tools/restore-mister-pat.sh "$DEVICE:$stage/" 2>/dev/null
ssh -o BatchMode=yes "$DEVICE" /bin/sh -s -- "$LIB" "$stage" "$(hash "build/$LIB")" 2>&1 <<'REMOTE' | grep -viE 'post-quantum|store now|openssh'
set -eu
lib=$1 stage=$2 want=$3
cd /media/fat/mister-pat
[ "$(cat /tmp/CORENAME)" = MENU ] || { echo "a core is running, nothing changed"; exit 1; }
[ "$(readlink mister-pats-gui.so)" = "$lib" ] || { echo "device runs $(readlink mister-pats-gui.so), not $lib: use tools/dev/deploy.sh"; exit 1; }
[ "$(sha256sum "$stage/$lib" | cut -d' ' -f1)" = "$want" ] || { echo "copy is damaged, nothing changed"; exit 1; }
install() { cp "$stage/$1" "$2.new"; chmod 755 "$2.new"; mv -f "$2.new" "$2"; }   # rename: the running GUI keeps its old file
install "$lib" "$lib"
install backup-mister-pat.sh tools/backup-mister-pat.sh
install restore-mister-pat.sh tools/restore-mister-pat.sh
rm -rf "$stage"
pids() { ps w | awk '/mister-pat\/mister-gui$|mister-gui --api-service$/ {print $1}'; }
old=$(pids)
for p in $old; do kill -TERM "$p" 2>/dev/null || :; done
sleep 8
# A frozen GUI ignores the signal; its process is still there and must not count as the restarted one.
for p in $old; do
    case " $(pids | tr '\n' ' ') " in *" $p "*) echo "installed, but the old GUI (process $p) does not end: restart the MiSTer"; exit 1 ;; esac
done
[ -n "$(pids)" ] && echo "installed, GUI restarted" || { echo "installed, but the GUI has not come back"; exit 1; }
REMOTE
