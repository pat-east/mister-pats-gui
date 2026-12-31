#!/bin/sh
set -eu
umask 077

ROOT=/media/fat/mister-pat
fail() { printf 'BACKUP_ERROR=%s\n' "$1"; exit 1; }
[ -d "$ROOT" ] && [ ! -L "$ROOT" ] || fail 'GUI settings folder is unavailable.'
command -v tar >/dev/null 2>&1 || fail 'tar is unavailable.'
command -v date >/dev/null 2>&1 || fail 'date is unavailable.'

# An optional folder whose files are archived instead of the ones in ROOT (the lists as the database has them).
lists=${1:-}

set --
for name in favorites.txt folder-tabs.txt history.txt hidden-systems.txt preferences.txt systems.conf thegamesdb-settings.ini screenscraper-fr-settings.ini; do
    from=$ROOT
    if [ -n "$lists" ] && [ -f "$lists/$name" ]; then from=$lists; fi
    if [ -e "$from/$name" ] || [ -L "$from/$name" ]; then
        [ -f "$from/$name" ] && [ ! -L "$from/$name" ] || fail "Unsafe settings file: $name"
        set -- "$@" -C "$from" "$name"
    fi
done
# Version choices and playlists: with the database in use only its own count, not the files left from before.
from=${lists:-$ROOT}
if [ -f "$from/version-choice.txt" ] && [ ! -L "$from/version-choice.txt" ]; then set -- "$@" -C "$from" version-choice.txt; fi
if [ -d "$from/playlists" ] && [ ! -L "$from/playlists" ]; then
    for path in "$from"/playlists/????????.title.txt "$from"/playlists/????????.games.txt; do
        [ -f "$path" ] && [ ! -L "$path" ] || continue
        set -- "$@" -C "$from" "playlists/${path##*/}"
    done
fi
[ "$#" -gt 0 ] || fail 'No GUI settings files were found.'

found=
for usb in /media/usb[0-9]*; do
    [ -d "$usb" ] && [ ! -L "$usb" ] || continue
    mountpoint=$(awk -v wanted="$usb" '$2==wanted {found=1} END {print found+0}' /proc/mounts 2>/dev/null || printf 0)
    [ "$mountpoint" = 1 ] || continue
    [ -w "$usb" ] || continue
    [ -z "$found" ] || fail 'Connect only one writable USB drive for backup.'
    found=$usb
done
[ -n "$found" ] || fail 'Connect a writable USB drive and try again.'
destination=$found/mister-pat-backups
mkdir -p "$destination" || fail 'Could not create the backup folder.'
[ -d "$destination" ] && [ ! -L "$destination" ] || fail 'The backup folder is unsafe.'
chmod 700 "$destination" || fail 'Could not protect the backup folder.'
stamp=$(date '+%Y%m%d-%H%M%S') || fail 'Could not read the current time.'
archive=$destination/mister-pat-settings-$stamp.tar.gz
temporary=$archive.tmp-$$
trap 'rm -f "$temporary"' EXIT
trap 'exit 1' HUP INT TERM
tar -czf "$temporary" "$@" || fail 'Could not create the settings archive.'
tar -tzf "$temporary" >/dev/null 2>&1 || fail 'The settings archive could not be verified.'
mv "$temporary" "$archive" || fail 'Could not save the settings archive.'
trap - EXIT HUP INT TERM
printf 'BACKUP_PATH=%s\n' "$archive"
