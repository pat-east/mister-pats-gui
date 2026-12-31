#!/bin/bash
# Layout rules of the GUI's pages (overlap, cut, elided text): every page in Full HD (also pseudo-language and text 130 %), CRT 480p and
# CRT 240p. No pictures are stored or compared.
#   tests/layout.sh            exit 1 on a finding that is not in tests/layout-known.txt
#   tests/layout.sh --update   accept the current findings as known
#   tests/layout.sh --only T   only cases whose name contains T
# With build/fonts/SpaceGrotesk-*.ttf (tools/dev/device.sh font) the pages are measured in the device's font.
set -u
here="$(cd "$(dirname "$0")" && pwd)"
bin="$here/../build/app-render"
known="$here/layout-known.txt"
mode=check; only=""
while [ $# -gt 0 ]; do
    case "$1" in
        --update) mode=update ;;
        --only) shift; only="${1:-}" ;;
        *) echo "unknown argument: $1" >&2; exit 2 ;;
    esac
    shift
done
[ -x "$bin" ] || { echo "no $bin: run make -C src/app first" >&2; exit 2; }
fonts="$here/../../../build/fonts"
if [ -f "$fonts/SpaceGrotesk-Regular.ttf" ]; then
    export UI_FONT_REGULAR="$fonts/SpaceGrotesk-Regular.ttf" UI_FONT_BOLD="$fonts/SpaceGrotesk-Bold.ttf"
else
    echo "note: device font missing (tools/dev/device.sh font), measuring with a desktop font"
fi
work="$(mktemp -d "${TMPDIR:-/tmp}/layout.XXXXXX")"; trap 'rm -rf "$work"' EXIT
mkdir -p "$work/r"

pages="$("$bin" --tab settings --list-pages | tr '\n' ' ')"
matrix_pages="system/info standard/choice standard/result.error standard/facts standard/progress library/scan.working library/cores.list system/wifi.networks controllers/wizard updates/confirm system/discinstall.failed standard/viewer"
looks="pseudo text130 light contrast"
lookargs() {
    case "$1" in
        pseudo) echo "--pseudo" ;;
        text130) echo "--look text=130,hint=130" ;;   # Largest text and hint step
        light) echo "--look dark=0" ;;
        contrast) echo "--look contrast=2" ;;
    esac
}

cases="$work/cases.txt"; : > "$cases"
fname() { echo "$1" | tr '/' '_'; }
for t in disc home favorites playlists systems arcade games settings; do echo "tab-$t|--tab $t" >> "$cases"; done
# Game playlists: a playlist opened from the tiles, the Add-to list, the editor and the Settings page
echo "playlists-view|--tab playlists --keys a" >> "$cases"
echo "playlists-add-to|--tab home --keys xhold" >> "$cases"
echo "playlists-editor|--tab home --keys xhold,down,down,down,a" >> "$cases"
echo "playlists-settings|--tab settings --category library --keys down,down,down,down,down,down,down,down,a" >> "$cases"
echo "playlists-settings-edit|--tab settings --category library --keys down,down,down,down,down,down,down,down,a,down,down,down" >> "$cases"
for c in library cores controllers interface updates system accessibility developer; do echo "menu-$c|--tab settings --category $c" >> "$cases"; done
# System with the attract mode chosen: the attract source and game time rows appear
echo "menu-system-attract|--tab settings --category system --set system.saverstyle=attract" >> "$cases"
# Kiosk mode: the row says On, and the Settings tab asks for the PIN (the gate)
echo "menu-system-kiosk|--tab settings --category system --set system.kiosk=on:4821 --set system.auto=0" >> "$cases"
echo "gate-kiosk|--tab settings --set system.kiosk=on:4821" >> "$cases"
# the first start (src/app/FirstRun.h): every page of --list-first-run, each with the sample state that makes its page true
first_sets() {
    case "$1" in
        failed) echo "--set library.scan=failed" ;;
        stopped) echo "--set library.scan=cancelled" ;;
        overview|overview.nogames|overview.noassets) echo "--set library.scan=done" ;;
        assets) echo "--set accessibility.font=downloading --set accessibility.auto=0" ;;
        assets.icons) echo "--set system.icons=running --set system.auto=0" ;;
        overview.nocovers) echo "--set library.scan=done --set library.artwork=failed" ;;
    esac
}
first_pages="$("$bin" --list-first-run | tr '\n' ' ')"
for p in $first_pages; do echo "first-$(fname "$p")|--first-run $p $(first_sets "$p")" >> "$cases"; done
for p in $pages; do echo "page-$(fname "$p")|--tab settings --page $p" >> "$cases"; done
# long lists (60 items)
echo "long-library_cores.list-60|--tab settings --page library/cores.list --set library.cores.count=60" >> "$cases"
echo "long-interface_consoles-60|--tab settings --page interface/consoles --set interface.systems=60" >> "$cases"
echo "long-interface_consoles-60-hidden|--tab settings --page interface/consoles --set interface.systems=60 --set interface.hidden=20 --keys down,down,down,down,down,down,down,down,down,down,down,down,down,down" >> "$cases"
for p in $matrix_pages; do
    for l in $looks; do echo "look-$l-$(fname "$p")|--tab settings --page $p $(lookargs "$l")" >> "$cases"; done
done
all="$work/all.txt"; : > "$all"
add() { echo "$1|$2" >> "$all"; }
while IFS='|' read -r name args; do
    add "$name" "$args"
    add "c480-$name" "$args --display compact --width 640 --height 480"
    add "c240-$name" "$args --display compact --width 640 --height 240 --font 220"
    case "$name" in
        first-*|page-*|menu-*) add "pseudo-$name" "$args --pseudo"; add "text130-$name" "$args --look text=130,hint=130" ;;
    esac
done < "$cases"
if [ -n "$only" ]; then grep -F -- "$only" "$all" > "$all.f"; mv "$all.f" "$all"; fi

one() {   # "name|args"
    local name="${1%%|*}" args="${1#*|}"
    # shellcheck disable=SC2086
    "$bin" $args --check-layout --suffix "" --out "$work/r/$name" > "$work/r/$name.log" 2>&1   # exit code 4 only says that there are findings
    ls "$work/r/$name"/*.png > /dev/null 2>&1 || echo "layout: $name: render failed" >> "$work/r/$name.log"
    grep '^layout: ' "$work/r/$name.log" | grep -v '^layout: [0-9]* finding' | sed "/: render failed$/!s|^layout: [^:]*: |layout: $name: |" > "$work/r/$name.layout"
    rm -rf "$work/r/$name" "$work/r/$name.log"
}
while IFS= read -r line; do
    one "$line" &
    while [ "$(jobs -r | wc -l)" -ge 8 ]; do sleep 0.05; done
done < "$all"
wait

cat "$work"/r/*.layout 2>/dev/null | sort -u > "$work/found.txt"
if [ "$mode" = update ]; then
    [ -z "$only" ] || { echo "--update needs all cases" >&2; exit 2; }
    cp "$work/found.txt" "$known"; echo "layout: $(wc -l < "$known" | tr -d ' ') finding(s) recorded as known"; exit 0
fi
sort -u "$known" 2>/dev/null > "$work/known.txt"
comm -23 "$work/found.txt" "$work/known.txt" > "$work/new.txt"
new=$(wc -l < "$work/new.txt" | tr -d ' ')
[ "$new" -eq 0 ] && { echo "layout: ok ($(wc -l < "$all" | tr -d ' ') cases)"; exit 0; }
echo "layout: $new new finding(s)"; head -20 "$work/new.txt"; exit 1
