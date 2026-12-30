#!/bin/bash
# Builds the RA Main (odelot's Main_MiSTer fork) on top of current upstream Main_MiSTer with our
# patch applied. Process and findings: _vnext/RETROACHIEVEMENTS.md (section "Sync process").
#
#   tools/dev/sync-ra-main.sh            fetch, merge upstream, apply patch, build, check
#   tools/dev/sync-ra-main.sh --build    only build and check the current checkout
#
# It builds in the checkout only; nothing here changes what is released. A build is adopted (committed to the repo as the Main that
# releases and tools/dev/deploy.sh use) with tools/dev/pin-main.sh, after it was tested on a device.
#
# It stops at the first step that needs a human (merge conflict, patch conflict, build error);
# fix it in third_party/Main_MiSTer_RA, commit, and run it again with --build.
set -euo pipefail
cd "$(dirname "$0")/../.."

DIR=third_party/Main_MiSTer_RA
FORK=https://github.com/odelot/Main_MiSTer.git
UPSTREAM=https://github.com/MiSTer-devel/Main_MiSTer.git
PATCHES="$PWD/patches"   # every patches/*.patch, in name order, one commit each
BASE=arm-unknown-linux-gnueabihf

build_and_check() {
    cd "$DIR"
    rm -rf bin    # stale objects can fail to link after upstream signature changes
    make -j4 BASE=$BASE
    f=bin/MiSTer
    $BASE-readelf -h "$f" | grep -q 'Machine:.*ARM'
    $BASE-readelf -h "$f" | grep -q 'Flags:.*hard-float ABI'
    # Same limits as tools/dev/package-release.sh: GLIBC <= 2.31, GLIBCXX <= 3.4.28.
    $BASE-readelf -V "$f" | awk '/Name: GLIBC_/{for(i=1;i<=NF;i++) if($i=="Name:"){split($(i+1),v,"_"); split(v[2],n,"."); if(n[1]>2 || (n[1]==2 && n[2]>31)) exit 1}} /Name: GLIBCXX_/{for(i=1;i<=NF;i++) if($i=="Name:"){split($(i+1),v,"_"); split(v[2],n,"."); if(n[1]>3 || (n[1]==3 && (n[2]>4 || (n[2]==4 && n[3]>28)))) exit 1}}'
    grep -aFq '/media/fat/mister-pat/logs/loader.log' "$f"   # not strings|grep -q: SIGPIPE under pipefail
    echo "OK: $DIR/$f ($(git rev-parse --short HEAD), upstream $(git rev-parse --short upstream/master))"
    exit 0
}

if [ "${1:-}" = "--build" ]; then build_and_check; fi

if [ ! -d "$DIR/.git" ]; then git clone "$FORK" "$DIR"; fi
cd "$DIR"
git remote get-url upstream >/dev/null 2>&1 || git remote add upstream "$UPSTREAM"
git fetch origin
git fetch upstream
echo "fork master is $(git rev-list --count origin/master..upstream/master) commits behind upstream"

[ -z "$(git status --porcelain)" ] || { echo "working tree not clean in $DIR" >&2; exit 1; }
BRANCH="pat-sync-$(date +%Y%m%d)"
git checkout -B "$BRANCH" origin/master
if ! git merge upstream/master --no-edit; then
    echo "MERGE CONFLICTS: resolve in $DIR, commit, then run: tools/dev/sync-ra-main.sh --build" >&2
    echo "(patches not applied yet: apply each patches/*.patch with 'git apply --3way' first)" >&2
    exit 2
fi
for patch in "$PATCHES"/*.patch; do
    if ! git apply --3way "$patch"; then
        echo "PATCH CONFLICTS ($(basename "$patch")): resolve in $DIR, commit, then run: tools/dev/sync-ra-main.sh --build" >&2
        exit 3
    fi
    git add -A
    git commit -q -m "Apply patches/$(basename "$patch")"
done
cd - >/dev/null
"$0" --build
