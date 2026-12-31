#!/bin/bash
# Pins the RA Main that tools/dev/sync-ra-main.sh built: copies the binary into third_party/main/ (committed to the repo) and records where
# it came from. Releases and tools/dev/deploy.sh use ONLY the pinned binary, never a fresh build or a fresh download, so a new upstream
# Main_MiSTer cannot reach a release unseen. Pin a new one only after it was tested on a device.
#
#   tools/dev/pin-main.sh            pin third_party/Main_MiSTer_RA/bin/MiSTer (the checkout must be clean and built)
#   tools/dev/pin-main.sh --check    verify that the pinned binary matches main.pin (also run by package-release.sh and deploy.sh)
set -euo pipefail
cd "$(dirname "$0")/../.."
PIN=third_party/main/main.pin
BIN=third_party/main/MiSTer_gui
DIR=third_party/Main_MiSTer_RA

if [ "${1:-}" = "--check" ]; then
    want=$(sed -n 's/^sha256=//p' "$PIN")
    have=$(sha256sum "$BIN" | awk '{print $1}')
    [ -n "$want" ] && [ "$want" = "$have" ] || { echo "pinned Main does not match $PIN" >&2; exit 1; }
    exit 0
fi

g() { git -C "$DIR" "$@"; }
[ -z "$(g status --porcelain)" ] || { echo "working tree not clean in $DIR" >&2; exit 1; }
SRC="$DIR/bin/MiSTer"
[ -s "$SRC" ] || { echo "not built: run tools/dev/sync-ra-main.sh --build" >&2; exit 1; }
head=$(g rev-parse HEAD)
merge=$(g log --merges --format=%H -1 HEAD)
[ -n "$merge" ] || { echo "no merge commit in $DIR history" >&2; exit 1; }

mkdir -p third_party/main
cp "$SRC" "$BIN"
g show --cc "$merge" --format= > third_party/main/merge-resolution.diff
g diff "$merge" HEAD > third_party/main/patch-and-adaptation.diff
cat > "$PIN" <<EOF
# The Main_MiSTer (MiSTer_gui) this project builds, tests and ships. Written by tools/dev/pin-main.sh; read by the release and deploy scripts.
# A newer upstream Main_MiSTer is never picked up by itself: it is adopted on purpose, tested on a device, and pinned again.
sha256=$(sha256sum "$BIN" | awk '{print $1}')
fork=https://github.com/odelot/Main_MiSTer
fork_commit=$(g rev-parse "$merge^1")
upstream=https://github.com/MiSTer-devel/Main_MiSTer
upstream_commit=$(g rev-parse "$merge^2")
merge_commit=$merge
built_commit=$head
patch_sha256=$(cat patches/*.patch | sha256sum | awk '{print $1}')
pinned=$(date +%Y-%m-%d)
EOF
echo "pinned $BIN ($(sed -n 's/^sha256=//p' "$PIN" | cut -c1-12)…), built from $head"
