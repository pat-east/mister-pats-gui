#!/bin/sh
# Deploy the current GUI build to MiSTer.
set -eu
[ "$#" -eq 0 ] || { echo 'deploy.sh does not accept options' >&2; exit 2; }
HERE=$(cd "$(dirname "$0")/../.." && pwd)
DEVICE=${DEVICE:-root@192.168.64.163}
REMOTE=${REMOTE:-/media/fat/mister-pat}
case "$REMOTE" in /media/fat/*) :;; *) echo 'REMOTE must be under /media/fat' >&2; exit 2;; esac
case "$REMOTE" in *[!A-Za-z0-9_./-]*) echo 'unsafe REMOTE' >&2; exit 2;; esac
SSH_OPTS=${SSH_OPTS:--o BatchMode=yes}
stage=
cleanup_upload() {
    [ -z "$stage" ] || ssh $SSH_OPTS "$DEVICE" "rm -rf '$stage'" 2>/dev/null || :
}
trap cleanup_upload EXIT HUP INT TERM
VERSION=$(sed -n 's/^VERSION[[:space:]]*:=[[:space:]]*//p' "$HERE/release.mk")
printf '%s\n' "$VERSION" | awk -F. 'NF!=3 {exit 1} {for(i=1;i<=3;i++) if($i !~ /^(0|[1-9][0-9]*)$/ || $i+0>65535) exit 1}' || { echo 'invalid release.mk version' >&2; exit 1; }
LIB="mister-pats-gui-$VERSION.so"
LOADER="$HERE/build/mister-gui"
GUI="$HERE/build/$LIB"
# The Main is the pinned RetroAchievements-capable one (third_party/main/, see tools/dev/pin-main.sh): the same file a release ships. A plain upstream
# Main would switch RA off on the device. MAIN=... deploys another build for a test (it must still be the RA Main).
MAIN=${MAIN:-"$HERE/third_party/main/MiSTer_gui"}
[ "$MAIN" != "$HERE/third_party/main/MiSTer_gui" ] || "$HERE/tools/dev/pin-main.sh" --check || exit 1
elf() { [ "$(od -An -tx1 -N4 "$1" | tr -d ' \n')" = 7f454c46 ]; }
for file in "$LOADER" "$GUI" "$MAIN"; do
    [ -s "$file" ] && elf "$file" || { echo "invalid ELF: $file" >&2; exit 1; }
done
${CROSS:-arm-unknown-linux-gnueabihf}-nm -D "$GUI" | grep -Eq '[[:space:]]mister_gui_main_v1$' || { echo 'missing GUI entry point' >&2; exit 1; }
${CROSS:-arm-unknown-linux-gnueabihf}-nm -D "$GUI" | grep -Eq '[[:space:]]mister_gui_disc_probe_v1$' || { echo 'missing bounded disc-probe entry point' >&2; exit 1; }
strings "$GUI" | grep -Fq "$VERSION" || { echo 'GUI build has a different version' >&2; exit 1; }
strings "$MAIN" | grep -Fq '/media/fat/mister-pat/logs/loader.log' || { echo 'main binary lacks loader error handling' >&2; exit 1; }
[ "${ALLOW_PLAIN_MAIN:-0}" = 1 ] || grep -aFq '/media/fat/retroachievements.cfg' "$MAIN" || { echo 'main binary is not the RetroAchievements Main (set ALLOW_PLAIN_MAIN=1 to deploy it anyway)' >&2; exit 1; }
h_loader=$(sha256sum "$LOADER" | awk '{print $1}')
h_gui=$(sha256sum "$GUI" | awk '{print $1}')
h_main=$(sha256sum "$MAIN" | awk '{print $1}')
h_index=$(sha256sum "$HERE/assets/disc-index.tsv" | awk '{print $1}')
h_index_source=$(sha256sum "$HERE/assets/DISC-INDEX-SOURCE.txt" | awk '{print $1}')
h_disc_icon=$(sha256sum "$HERE/assets/tab-icons/disc.bmp" | awk '{print $1}')
h_backup=$(sha256sum "$HERE/tools/backup-mister-pat.sh" | awk '{print $1}')
h_restore=$(sha256sum "$HERE/tools/restore-mister-pat.sh" | awk '{print $1}')
stage=$(ssh $SSH_OPTS "$DEVICE" "umask 077; mkdir -p '$REMOTE/.deploy-staging'; mktemp -d '$REMOTE/.deploy-staging/run-XXXXXX'")
case "$stage" in "$REMOTE"/.deploy-staging/run-*) :;; *) echo 'unsafe remote stage' >&2; exit 1;; esac
case "$stage" in *[!A-Za-z0-9_./-]*) echo 'unsafe remote stage characters' >&2; exit 1;; esac
scp $SSH_OPTS -q "$LOADER" "$DEVICE:$stage/mister-gui"
scp $SSH_OPTS -q "$GUI" "$DEVICE:$stage/library.so"
scp $SSH_OPTS -q "$MAIN" "$DEVICE:$stage/MiSTer_gui"
scp $SSH_OPTS -q "$HERE/assets/disc-index.tsv" "$DEVICE:$stage/disc-index.tsv"
scp $SSH_OPTS -q "$HERE/assets/DISC-INDEX-SOURCE.txt" "$DEVICE:$stage/DISC-INDEX-SOURCE.txt"
scp $SSH_OPTS -q "$HERE/assets/tab-icons/disc.bmp" "$DEVICE:$stage/disc.bmp"
scp $SSH_OPTS -q "$HERE/tools/backup-mister-pat.sh" "$DEVICE:$stage/backup-mister-pat.sh"
scp $SSH_OPTS -q "$HERE/tools/restore-mister-pat.sh" "$DEVICE:$stage/restore-mister-pat.sh"
old_boot=$(ssh $SSH_OPTS "$DEVICE" 'cat /proc/sys/kernel/random/boot_id')
if ! ssh $SSH_OPTS "$DEVICE" /bin/sh -s -- "$REMOTE" "$stage" "$VERSION" "$h_loader" "$h_gui" "$h_main" "$h_index" "$h_index_source" "$h_disc_icon" "$h_backup" "$h_restore" <<'REMOTE_SCRIPT'
set -eu
ROOT=$1; STAGE=$2; VERSION=$3; H_LOADER=$4; H_GUI=$5; H_MAIN=$6; H_INDEX=$7; H_INDEX_SOURCE=$8; H_DISC_ICON=$9; H_BACKUP=${10}; H_RESTORE=${11}
LOCK=$ROOT/.update-lock
fail() { echo "deploy: $*" >&2; exit 1; }
sha() { sha256sum "$1" | awk '{print $1}'; }
elf() { [ "$(od -An -tx1 -N4 "$1" | tr -d ' \n')" = 7f454c46 ]; }
cleanup() {
    status=$?
    rm -rf "$STAGE"
    if [ "${OWN_LOCK:-0}" -eq 1 ]; then rm -f "$LOCK/owner"; rmdir "$LOCK" || :; fi
    exit "$status"
}
trap cleanup EXIT
[ -d "$ROOT" ] && [ ! -L "$ROOT" ] || fail 'invalid installation directory'
[ -d "$STAGE" ] && [ ! -L "$STAGE" ] || fail 'invalid staging directory'
mkdir "$LOCK" 2>/dev/null || fail 'an update is already running'
OWN_LOCK=1
printf 'pid=%s\n' "$$" > "$LOCK/owner"
for pair in "mister-gui:$H_LOADER" "library.so:$H_GUI" "MiSTer_gui:$H_MAIN"; do
    name=${pair%%:*}; hash=${pair#*:}
    case "$hash" in *[!0-9a-f]*|'') fail 'invalid transfer hash';; esac
    [ "${#hash}" -eq 64 ] && [ -f "$STAGE/$name" ] && [ ! -L "$STAGE/$name" ] && elf "$STAGE/$name" && [ "$(sha "$STAGE/$name")" = "$hash" ] || fail "invalid staged $name"
done
[ -f "$STAGE/disc-index.tsv" ] && [ ! -L "$STAGE/disc-index.tsv" ] &&
    [ "$(sha "$STAGE/disc-index.tsv")" = "$H_INDEX" ] || fail 'invalid staged disc-index.tsv'
[ -f "$STAGE/DISC-INDEX-SOURCE.txt" ] && [ ! -L "$STAGE/DISC-INDEX-SOURCE.txt" ] &&
    [ "$(sha "$STAGE/DISC-INDEX-SOURCE.txt")" = "$H_INDEX_SOURCE" ] || fail 'invalid staged disc index attribution'
[ -f "$STAGE/disc.bmp" ] && [ ! -L "$STAGE/disc.bmp" ] &&
    [ "$(sha "$STAGE/disc.bmp")" = "$H_DISC_ICON" ] || fail 'invalid staged disc icon'
for pair in "backup-mister-pat.sh:$H_BACKUP" "restore-mister-pat.sh:$H_RESTORE"; do
    name=${pair%%:*}; hash=${pair#*:}
    [ -f "$STAGE/$name" ] && [ ! -L "$STAGE/$name" ] && [ "$(sha "$STAGE/$name")" = "$hash" ] || fail "invalid staged $name"
done
: > /tmp/mister-pat-suspend-gui
launcher_pids=$(ps -o pid,comm,args | awk '$2=="script" && $0 ~ /\/tmp\/script/ {print $1}')
for pid in $launcher_pids; do kill -KILL "$pid" 2>/dev/null || :; done
killall -TERM mister-gui 2>/dev/null || :
killall -TERM MiSTer_gui 2>/dev/null || :
running() { ps -o comm | awk '$1=="mister-gui" || $1=="MiSTer_gui" {found=1} END {exit !found}'; }
i=0
while running && [ "$i" -lt 20 ]; do sleep 1; i=$((i+1)); done
if running; then killall -KILL mister-gui MiSTer_gui 2>/dev/null || :; sleep 1; fi
running && fail 'GUI or main process is still running'
install_file() {
    src=$1; dest=$2; hash=$3; mode=${4:-755}
    cp "$src" "$dest.new-$$" || fail "copy failed: $dest"
    chmod "$mode" "$dest.new-$$"
    [ "$(sha "$dest.new-$$")" = "$hash" ] || fail "copy verification failed: $dest"
    mv -f "$dest.new-$$" "$dest" || fail "install failed: $dest"
}
install_file "$STAGE/library.so" "$ROOT/mister-pats-gui-$VERSION.so" "$H_GUI"
install_file "$STAGE/MiSTer_gui" "$ROOT/MiSTer_gui" "$H_MAIN"
install_file "$STAGE/mister-gui" "$ROOT/mister-gui" "$H_LOADER"
install_file "$STAGE/disc-index.tsv" "$ROOT/disc-index.tsv" "$H_INDEX" 644
install_file "$STAGE/DISC-INDEX-SOURCE.txt" "$ROOT/DISC-INDEX-SOURCE.txt" "$H_INDEX_SOURCE" 644
mkdir -p "$ROOT/tab-icons" || fail 'cannot create tab icon directory'
install_file "$STAGE/disc.bmp" "$ROOT/tab-icons/disc.bmp" "$H_DISC_ICON" 644
mkdir -p "$ROOT/tools" || fail 'cannot create tools directory'
[ -d "$ROOT/tools" ] && [ ! -L "$ROOT/tools" ] || fail 'unsafe tools directory'
install_file "$STAGE/backup-mister-pat.sh" "$ROOT/tools/backup-mister-pat.sh" "$H_BACKUP"
install_file "$STAGE/restore-mister-pat.sh" "$ROOT/tools/restore-mister-pat.sh" "$H_RESTORE"
rm -f "$ROOT/mister-pats-gui.so.new-$$"
ln -s "mister-pats-gui-$VERSION.so" "$ROOT/mister-pats-gui.so.new-$$"
mv -f "$ROOT/mister-pats-gui.so.new-$$" "$ROOT/mister-pats-gui.so"
# Remove leftovers from the retired development deployment mechanism.
rm -f "$ROOT/.development-build"
rm -rf "$ROOT/.dev-backup"
rm -f "$ROOT"/mister-pats-gui-*-dev-*.so "$ROOT"/mister-pats-gui-65535.65535.*.so
sync
rm -rf "$STAGE"
echo 'Remote files committed.'
REMOTE_SCRIPT
then
    echo 'remote deploy failed' >&2
    exit 1
fi
stage=
# The normal deploy reboots the MiSTer and waits until it is back. REBOOT=0 skips that (the files are in place, the GUI and the
# main program stay stopped; restart them yourself).
if [ "${REBOOT:-1}" != 0 ]; then
    echo 'Remote files committed; rebooting MiSTer.'
    ssh $SSH_OPTS "$DEVICE" reboot 2>/dev/null || :
    n=0
    until new_boot=$(ssh $SSH_OPTS -o ConnectTimeout=5 "$DEVICE" 'cat /proc/sys/kernel/random/boot_id' 2>/dev/null) &&
          [ -n "$new_boot" ] && [ "$new_boot" != "$old_boot" ]; do
        n=$((n+1))
        [ "$n" -lt 40 ] || { echo 'files committed, but MiSTer did not reconnect' >&2; exit 1; }
        sleep 5
    done
    echo 'MiSTer is back.'
else
    echo 'Remote files committed. REBOOT=0: no reboot; restart the GUI or the MiSTer yourself.'
fi
