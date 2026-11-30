#!/bin/sh
# Puts the RetroAchievements Web API key on the MiSTer without the on-screen keyboard: type or paste it here (it is not shown), and it goes over SSH
# into the GUI's own file. Nothing else is touched; the key is not printed, logged or kept on this computer.
#
#   tools/ra-set-key.sh                 (DEVICE=root@<mister-ip> to name another device)
set -eu
DEVICE=${DEVICE:-root@192.168.64.191}
printf 'RetroAchievements Web API key (hidden): ' >&2
stty -echo 2>/dev/null || true
IFS= read -r KEY
stty echo 2>/dev/null || true
printf '\n' >&2
case "$KEY" in ''|*[!A-Za-z0-9]*) echo 'The key may only have letters and digits.' >&2; exit 1;; esac
[ "${#KEY}" -ge 8 ] && [ "${#KEY}" -le 64 ] || { echo 'The key has an unusual length.' >&2; exit 1; }
printf '%s\n' "$KEY" | ssh -o BatchMode=yes "$DEVICE" 'umask 077; d=/media/fat/mister-pat/retroachievements; mkdir -p "$d"; cat > "$d/api-key.tmp" && sync && mv -f "$d/api-key.tmp" "$d/api-key.txt" && rm -f "$d/profile.json" && sync'
KEY=
echo 'Saved on the device. Open the Profile tab in the GUI: it reads the key again and asks RetroAchievements.'
