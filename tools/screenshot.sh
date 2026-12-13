#!/bin/sh
# Screenshots of the GUI on the MiSTer, brought back as PNG.
#
#   tools/screenshot.sh set [name ...]   render the standard set into screenshots/ and rewrite
#                                        the gallery in README.md (tools/update-readme-screenshots.py)
#   tools/screenshot.sh set-crt [name ...]   (on a device at 640x480: crt-*.png; at 240 lines, 15 kHz: crt240-*.png)
#                                        the same for the compact (CRT) display, into screenshots/crt-*.png. The device must run
#                                        a low resolution (video_mode=6, 640x480 in MiSTer.ini); the script checks and refuses
#                                        otherwise (crt480 and crt240 below do not need that). "set" refuses on such a device in turn, so no picture ends up under the wrong name.
#   tools/screenshot.sh crt480 [name ...]   the CRT pictures of a Full HD device: the copy of the GUI draws for a 640x480 (crt480) or a
#   tools/screenshot.sh crt240 [name ...]   640x240 (crt240, 15 kHz) screen (mister-gui --size) and copies nothing to the television.
#                                        No MiSTer.ini change, no restart. crt-*.png and crt240-*.png (every line written twice).
#   tools/screenshot.sh one NAME FRAMES [gui arguments ...]
#                                        render any one screen into build/shots/NAME.png
#   tools/screenshot.sh live [NAME]      photograph what the running GUI shows right now
#   tools/screenshot.sh NAME             the same as "live NAME" (how this script always worked)
#
# "set" and "one" start a second copy of the GUI on the device for a moment, which draws its
# screen, writes its own canvas to a file and exits; the GUI that is already running is not
# touched. Nothing needs a controller: --tab, --system and --view choose the screen, and
# --press feeds it button presses, so a screen several presses deep can be reached.
#
#   --tab disc|home|favorites|systems|arcade|games|settings
#   --system NAME          with --tab games: that system's list
#   --view grid|small|list|large|compact
#   --press LIST           comma separated: up down left right confirm back select start x fav
#                          view prev next
#                          jumpprev jumpnext, and wait:N for N frames. One press per frame.
#                          (x is the short X press: on the Games tab's search field it opens the filter.)
#   --frames N             how many frames to run before the picture is taken
#
# FRAMES is how long to let things load. Screens that fill in over time need more of them
# than the picture alone would: the Systems tab works out which systems have games (about 500
# frames), and Settings -> Manage Arcade -> Arcade Games reads every .mra and checks its ROMs
# (about 4000, several minutes on the device).
#
# Settings has a category list on the left (Library, Game data, RetroAchievements, Controllers, Interface, Accessibility,
# Updates, System; Developer is hidden);
# "down" moves between categories until "right" or "confirm" moves into the rows.
#
# The views are cycled with "view" from the view the list opens with, which comes from Settings -> Interface -> Game view of the
# device. The script reads it from the device's preferences.txt; set this to override (Grid when it cannot be read), so the recipes press
# "view" the right number of times:
#   SHOT_START_VIEW=grid|small|list|sliding
# The Sliding view and the filter pictures (snes-sliding, snes-filter) need game information on the card
# (Settings -> Library -> Game info); without it they show the notice and an empty filter.
#
# The controller input test needs the pad's row in the Controllers list. Count down from the
# first row (0) and set CONTROLLER_ROW, e.g. CONTROLLER_ROW=1. Every row is listed, including
# sub-devices such as "Motion Sensors", so look at Settings -> Controllers first.
#
# Environment:
#   DEVICE          ssh target                         (default root@192.168.64.163)
#   REMOTE          the GUI's directory on the device  (default /media/fat/mister-pat)
#   GUI             the binary inside REMOTE           (default mister-gui)
#   CONTROLLER_ROW  see above                          (default 0)
#   SHOT_START_VIEW see above                          (default: read from the device)
#
# Only the GUI that is on the device is used, so deploy a build first (tools/deploy.sh). It
# must be one that knows --press; older ones ignore it and show the screen they started on.
set -e

DEVICE=${DEVICE:-root@192.168.64.163}
REMOTE=${REMOTE:-/media/fat/mister-pat}
GUI=${GUI:-mister-gui}
CONTROLLER_ROW=${CONTROLLER_ROW:-0}
HERE=$(cd "$(dirname "$0")/.." && pwd)
SHOTS="$HERE/build/shots"
SET_DIR="$HERE/screenshots"

SSH="ssh -o BatchMode=yes $DEVICE"

# The view a console's game list opens with comes from the device's Settings -> Interface -> Game view. Unless SHOT_START_VIEW says otherwise,
# read it from the device (read only): the one view for every area, or in Individual mode the consoles' own.
start_view_from_device() {
    prefs=$($SSH "cat $REMOTE/preferences.txt" 2>/dev/null) || return 0
    view=$(printf '%s\n' "$prefs" | sed -n 's/^defaultView=//p' | head -n 1)
    [ "$view" = individual ] && view=$(printf '%s\n' "$prefs" | sed -n 's/^consolesView=//p' | head -n 1)
    case $view in grid|small|list|sliding) echo "$view" ;; esac
}
if [ -z "${SHOT_START_VIEW:-}" ]; then
    SHOT_START_VIEW=$(start_view_from_device)
    SHOT_START_VIEW=${SHOT_START_VIEW:-grid}
    echo "Start view of the game lists: $SHOT_START_VIEW (from the device; SHOT_START_VIEW overrides)"
fi

# ---------------------------------------------------------------------------------------
# one: render a screen on the device and fetch it
# ---------------------------------------------------------------------------------------
render() {
    name=$1; frames=$2; out=$3; shift 3
    mkdir -p "$out"

    # Safety: the copy of the GUI that draws the picture is a real GUI. A "confirm" on a game
    # starts it, through the real MiSTer launch file, and takes the television away from whatever
    # is running. That happened once (the select-version picture, whose key list no longer
    # matched the library). So confirm is only allowed in Settings, where it opens rows; any
    # other screen needs SHOT_ALLOW_LAUNCH=1, said on purpose.
    case " $* " in
    *" --tab settings "*) ;;
    *" --press next,next,next,next,next,next,"*) ;;   # the new GUI's Settings tab (six LB/RB from Home): confirm opens rows there
    *confirm*)
        if [ "${SHOT_ALLOW_LAUNCH:-0}" != 1 ]; then
            echo "  $name: refused, its key list contains confirm outside Settings and could start a game"
            echo "  (set SHOT_ALLOW_LAUNCH=1 only if you mean it)"
            return 1
        fi ;;
    esac

    # The CRT pictures of a device that runs Full HD: the copy draws for the screen size in CRT_SIZE (see crt480, crt240).
    size_arg=""
    case $name in crt-*) [ -z "${CRT_SIZE:-}" ] || size_arg="--size $CRT_SIZE" ;; esac

    # The copy writes its canvas and should then exit; on the device it can stay behind (and keep drawing to the television), so it is
    # watched and ended as soon as the picture exists (at most 5 minutes; more for the long Arcade list, see FRAMES).
    $SSH "rm -f /tmp/shot.raw /tmp/shot.log; $REMOTE/$GUI --frames $frames --dump /tmp/shot.raw $* $size_arg > /tmp/shot.log 2>&1 &
          pid=\$!; i=0
          while [ \$i -lt \${SHOT_WAIT:-300} ]; do grep -q 'canvas written' /tmp/shot.log 2>/dev/null && break; sleep 1; i=\$((i + 1)); done
          sleep 1; kill -9 \$pid 2>/dev/null; grep -q 'canvas written' /tmp/shot.log" > "$out/$name.log" 2>&1 \
        || { echo "  $name: the GUI failed or did not finish"; tail -5 "$out/$name.log"; return 1; }

    $SSH 'cat /tmp/shot.raw' > "$out/$name.raw" 2>/dev/null
    # The canvas has the size of the device's framebuffer; the GUI says it in its log line "canvas written to ... (WxH)".
    size=$($SSH 'cat /tmp/shot.log' 2>/dev/null | sed -n 's/.*canvas written to .*(\([0-9]*\)x\([0-9]*\)).*/\1 \2/p' | tail -n 1)
    set -- $size
    width=${1:-1920}; height=${2:-1080}
    # A crt-* picture comes from a low resolution: at 301 to 600 lines (640x480) it is crt-NAME, at 300 lines or fewer (15 kHz, 640x240)
    # it is crt240-NAME with every line written twice, the proportions the television shows.
    outname=$name; repeat=1
    case $name in
    crt-*)
        [ "$height" -le 600 ] || { echo "  $name: refused, the device runs ${width}x${height}; the CRT pictures need a low resolution (see docs/CRT.md)"; rm -f "$out/$name.raw" "$out/$name.log"; return 1; }
        if [ "$height" -le 300 ]; then outname=crt240-${name#crt-}; repeat=2; fi ;;
    *)  [ "$height" -gt 600 ] || { echo "  $name: refused, the device runs ${width}x${height}, which is the compact display; this picture is the Full HD one"; rm -f "$out/$name.raw" "$out/$name.log"; return 1; } ;;
    esac
    python3 "$HERE/tools/fbshot.py" "$out/$name.raw" "$out/$outname.png" "$width" "$height" "$repeat" > /dev/null
    rm -f "$out/$name.raw" "$out/$name.log"
    echo "  $out/$outname.png"
}

# views TARGET -> the "view" presses that lead from the list's starting view (SHOT_START_VIEW) to TARGET (grid small list sliding).
views() {
    idx() { case $1 in grid) echo 0 ;; small) echo 1 ;; list) echo 2 ;; sliding) echo 3 ;; *) echo 0 ;; esac; }
    n=$(( ( $(idx "$1") - $(idx "${SHOT_START_VIEW:-grid}") + 4 ) % 4 ))
    s=""
    while [ "$n" -gt 0 ]; do s="${s:+$s,}view"; n=$((n - 1)); done
    echo "$s"
}

# crt_views TARGET -> the "view" presses on the compact display: only Grid and List exist; Small reads as Grid and Sliding as List.
crt_views() {
    idx() { case $1 in list) echo 1 ;; sliding) echo 2 ;; *) echo 0 ;; esac; }
    start=$SHOT_START_VIEW
    [ "$start" = small ] && start=grid
    n=$(( ( $(idx "$1") - $(idx "$start") + 3 ) % 3 ))
    s=""
    while [ "$n" -gt 0 ]; do s="${s:+$s,}view"; n=$((n - 1)); done
    echo "$s"
}

# The controller row is a run of "down" presses.
downs() {
    n=$1; s=""
    while [ "$n" -gt 0 ]; do s="$s,down"; n=$((n - 1)); done
    echo "$s"
}

# Random navigation: the list, grid and Arcade pictures move the selection a few steps so the
# picture does not always show the first game. SHOT_SEED repeats a run exactly.
SEED=${SHOT_SEED:-$(date +%s)}

pick() {   # pick LOW HIGH SALT -> a number from LOW to HIGH
    awk -v s="$SEED" -v lo="$1" -v hi="$2" -v k="$3" 'BEGIN { srand(s + k); print lo + int(rand() * (hi - lo + 1)) }'
}

steps() {   # steps KEY COUNT -> "key,key,..." (empty for 0)
    key=$1; n=$2; s=""
    while [ "$n" -gt 0 ]; do s="${s:+$s,}$key"; n=$((n - 1)); done
    echo "$s"
}

pre() {   # pre LIST -> ",LIST" (nothing for an empty list), to append to a press list
    [ -n "$1" ] && echo ",$1"
    return 0
}

# navigate SALT MAXDOWN MAXRIGHT [MINRIGHT] -> a --press list, and says what it picked
navigate() {
    d=$(pick 2 "$2" "$1"); r=$(pick "${4:-0}" "$3" $(($1 + 7)))
    echo "  navigation: $d down, $r right (seed $SEED)" >&2
    list=$(steps down "$d"); right=$(steps right "$r")
    echo "${list}${list:+${right:+,}}${right}"
}

# ---------------------------------------------------------------------------------------
# set: the pictures the README uses
# ---------------------------------------------------------------------------------------
# arcade-games is not in the standard set: it takes several minutes on the device and the
# README does not show it. Ask for it by name.
# disc is left out on purpose (owner rule 2026-12-10): no Disc and no Disc-backup screenshots. The recipe below stays for a manual "set disc".
STANDARD="home favorites playlists playlist-add-to systems arcade games snes-grid snes-small snes-list snes-sliding snes-filter select-version profile game-achievements settings settings-game-data settings-retroachievements
settings-interface settings-playlists settings-accessibility settings-system settings-updates controller-test"

# The compact (CRT) pictures: the same screens on a device that runs 640x480. Y cycles Grid, List and Sliding there (a remembered Small grid reads as
# Grid). The Systems grid has four columns there, so SNES (the last of the twelve) is three to the right and two down.
CRT_STANDARD="crt-home crt-favorites crt-playlists crt-systems crt-arcade crt-games crt-snes-grid crt-snes-list crt-snes-sliding crt-profile crt-settings crt-settings-rows crt-settings-interface crt-settings-system"

# The Playlists tab (after Favorites) is only in the row while the device has a playlist of the user's (Settings -> Library -> Game playlists); the
# recipes below count it, so make a playlist first. The rows of tabs below read: Profile, Disc, Home, Favorites, Playlists, Systems, Arcade, Games, Settings.
# The only GUI there is starts on the Start tab (Home unless changed). The tabs are reached with LB/RB ("prev", "next"): Profile, Disc,
# Home, Favorites, Systems, Arcade, Games, Settings.
# The device's own state files that a picture's key presses could change (all inside REMOTE).
STATE_FILES="preferences.txt favorites.txt history.txt playlists"

state_save() {
    $SSH "rm -rf /tmp/shot-state; mkdir -p /tmp/shot-state; cd $REMOTE && for f in $STATE_FILES; do [ -e \$f ] && cp -a \$f /tmp/shot-state/; done; true"
}

state_restore() {
    trap - EXIT INT TERM
    $SSH "cd $REMOTE; for f in $STATE_FILES; do
              [ -e /tmp/shot-state/\$f ] || continue
              if ! diff -rq /tmp/shot-state/\$f \$f > /dev/null 2>&1; then
                  echo \"  restored \$f (a picture had changed it)\"
                  rm -rf \$f.shot-tmp; cp -a /tmp/shot-state/\$f \$f.shot-tmp && rm -rf \$f && mv \$f.shot-tmp \$f
              fi
          done; rm -rf /tmp/shot-state"
}

shot_set() {
    wanted=${*:-$STANDARD}

    # The copies of the GUI that draw the pictures are real GUIs: a key press that lands on a toggle, a view change or a Hold X
    # changes the device's own files (preferences.txt, favorites, history, playlists). A recipe that missed a row once switched
    # "Organize game-versions" off, and every picture after it showed each ROM as its own game. So the files are saved first and put
    # back afterwards, whatever the pictures did.
    state_save
    trap state_restore EXIT INT TERM

    for name in $wanted; do
        case $name in
        home)        render $name 120 "$SET_DIR" --no-grab ;;
        favorites)   render $name 120 "$SET_DIR" --no-grab --press "next" ;;
        playlists)   render $name 150 "$SET_DIR" --no-grab --press "next,next,right,right,wait:20" ;;
        playlist-add-to) render $name 150 "$SET_DIR" --no-grab --press "wait:10,fav,wait:20" ;;   # Hold X on the focused game of Home: the Add to list
        systems)     render $name 500 "$SET_DIR" --no-grab --press "next,next,next,wait:400" ;;
        disc)        render $name 150 "$SET_DIR" --no-grab --press "prev" ;;
        arcade)      render $name 400 "$SET_DIR" --no-grab --boxart-only --press "next,next,next,next,wait:100,$(navigate 4 3 4)" ;;
        games)       render $name 150 "$SET_DIR" --no-grab --press "next,next,next,next,next" ;;
        # Systems -> SNES (the confirm opens that system's games and only that), then the view the picture is about.
        snes-grid)   (SHOT_ALLOW_LAUNCH=1; render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,right,right,down,confirm,wait:150$(pre "$(views grid)"),$(navigate 1 3 3 1)") ;;
        snes-small)  (SHOT_ALLOW_LAUNCH=1; render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,right,right,down,confirm,wait:150$(pre "$(views small)"),$(navigate 2 3 3 1)") ;;
        snes-list)   (SHOT_ALLOW_LAUNCH=1; render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,right,right,down,confirm,wait:150$(pre "$(views list)"),$(navigate 3 3 0)") ;;
        snes-sliding) (SHOT_ALLOW_LAUNCH=1; render $name 250 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,right,right,down,confirm,wait:150$(pre "$(views sliding)"),$(steps down 5),wait:40") ;;
        snes-filter) (SHOT_ALLOW_LAUNCH=1; render $name 400 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,right,right,down,confirm,wait:150$(pre "$(views grid)"),start,x,right,down,confirm,wait:20") ;;
        game-achievements)
            # From Home: the third game of "Recently played" is Street Fighter II Turbo (SNES) while it was the last one played; Select opens its
            # options, which start on "Start game"; one "up" focuses Achievements (checked on the picture before "confirm" was added: a "confirm"
            # that missed would START the game), A opens the list.
            (SHOT_ALLOW_LAUNCH=1; render $name 600 "$SET_DIR" --no-grab \
                --press "right,right,select,wait:300,up,confirm,wait:300") ;;
        select-version)
            # Systems -> Game Gear (third "right" from the first system... fourth tile) -> Adventures of Batman & Robin (third game) -> Select. The
            # "confirm" opens a system and only that; no confirm follows on a game. The long wait lets the video check settle. The Grid view first: there Right
            # moves one game, in the List and Sliding views ten.
            (SHOT_ALLOW_LAUNCH=1; render $name 900 "$SET_DIR" --no-grab \
                --press "next,next,next,right,right,right,confirm,wait:150$(pre "$(views grid)"),right,right,select,wait:700") ;;
        profile)     render $name 600 "$SET_DIR" --no-grab --press "prev,prev,wait:400" ;;
        settings)    render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,right,wait:5" ;;
        settings-game-data)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,right,wait:20" ;;   # the second category
        settings-retroachievements)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,right,wait:20" ;;
        settings-playlists)
            # Library is the first category; "Game playlists" is its eighth row (Build game list, Prepare box art, Missing box art, Reload, Core and MRA updates,
            # Extra Cores, Arcade game status, Game playlists). A miscount toggles a setting (the files are put back after the run, but look at the picture).
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,right,down,down,down,down,down,down,down,confirm,wait:20,down,down,down,down,down,wait:20" ;;
        settings-interface)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,right,wait:5" ;;
        settings-accessibility)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,right,down,down,wait:5" ;;
        settings-system)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,wait:5" ;;
        settings-updates)
            # Offline or not, the page shows the running and selected versions and the check state; "wait" gives the update service time.
            render $name 120 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,right,wait:30" ;;
        controller-test)
            # Needs the input devices, so no --no-grab. Controllers is the fourth category (after RetroAchievements) and holds one row of
            # the same name; its list has one row per pad (CONTROLLER_ROW counts down from the first). The test hands the screen back
            # after ten idle seconds, hence the short run.
            render $name 100 "$SET_DIR" \
                --press "next,next,next,next,next,next,down,down,down,right,confirm,wait:5$(downs "$CONTROLLER_ROW"),confirm,wait:20" ;;
        crt-home)    render $name 120 "$SET_DIR" --no-grab --press "wait:10" ;;
        crt-favorites) render $name 120 "$SET_DIR" --no-grab --press "next,wait:10" ;;
        crt-playlists) render $name 150 "$SET_DIR" --no-grab --press "next,next,wait:20" ;;
        crt-systems) render $name 500 "$SET_DIR" --no-grab --press "next,next,next,wait:400" ;;
        crt-arcade)  render $name 400 "$SET_DIR" --no-grab --boxart-only --press "next,next,next,next,wait:100" ;;
        crt-games)   render $name 150 "$SET_DIR" --no-grab --press "next,next,next,next,next,wait:30" ;;
        crt-snes-grid) (SHOT_ALLOW_LAUNCH=1; render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,down,down,confirm,wait:150$(pre "$(crt_views grid)"),$(navigate 1 3 3 1)") ;;
        crt-snes-list) (SHOT_ALLOW_LAUNCH=1; render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,down,down,confirm,wait:150$(pre "$(crt_views list)"),$(navigate 3 3 0)") ;;
        crt-snes-sliding) (SHOT_ALLOW_LAUNCH=1; render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,right,right,right,down,down,confirm,wait:150$(pre "$(crt_views sliding)"),$(steps down 5),wait:40") ;;
        crt-profile) render $name 600 "$SET_DIR" --no-grab --press "prev,prev,wait:400" ;;
        crt-settings) render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,wait:10" ;;            # the rail unfolded
        crt-settings-rows) render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,right,down,wait:10" ;;
        crt-settings-interface)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,right,wait:5" ;;
        crt-settings-system)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,wait:5" ;;
        *)
            echo "  unknown picture: $name (known: $STANDARD $CRT_STANDARD)" ; return 1 ;;
        esac
    done

    if [ "${MISTER_SCREENSHOTS_GALLERY_ONLY:-0}" != 1 ]; then
        MISTER_SCREENSHOTS_GALLERY_ONLY=1 python3 "$HERE/tools/update-readme-screenshots.py"
    fi
}

# ---------------------------------------------------------------------------------------
# live: what the running GUI shows right now
# ---------------------------------------------------------------------------------------
shot_live() {
    NAME=${1:-screen}
    mkdir -p "$SHOTS"

    # Prefers asking the running GUI for its own canvas (SIGUSR1), which is exact and cannot
    # be disturbed by anything else drawing. Falls back to reading the framebuffer directly,
    # which also captures foreign output — useful for seeing what is really on the television.
    # Developer mode adds CPU and RAM to the footer and a Developer category: pictures must be taken without it. "set" and "one"
    # start a copy of the GUI that ignores it; the running GUI does not, so refuse until the marker file is gone.
    if $SSH "[ -e $REMOTE/developer-mode ]"; then
        echo "developer mode is on (the running GUI would show it): remove $REMOTE/developer-mode and restart the GUI first"
        exit 1
    fi
    SIZE=$($SSH 'cat /sys/class/graphics/fb0/virtual_size 2>/dev/null' | tr -d '\r')
    WIDTH=${SIZE%%,*}
    HEIGHT=${SIZE##*,}
    [ -n "$WIDTH" ] && [ -n "$HEIGHT" ] || { echo "cannot read the framebuffer size"; exit 1; }

    SOURCE=$($SSH '
        pid=$(ps -o pid,args 2>/dev/null | grep "[d]ev/mister-gui" | awk "{print \$1}" | head -1)
        [ -n "$pid" ] || pid=$(ps -o pid,args 2>/dev/null | grep "[m]ister-pat/mister-gui" | awk "{print \$1}" | head -1)
        if [ -n "$pid" ]; then
            rm -f /tmp/mister-gui-shot.raw
            kill -s USR1 "$pid" 2>/dev/null || kill -10 "$pid"
            # Give the frame loop a moment to write the file out.
            i=0
            while [ $i -lt 5 ]; do
                [ -s /tmp/mister-gui-shot.raw ] && { echo canvas; exit 0; }
                sleep 1
                i=$((i + 1))
            done
        fi
        echo framebuffer
    ')

    if [ "$SOURCE" = canvas ]; then
        $SSH 'cat /tmp/mister-gui-shot.raw' > "$SHOTS/$NAME.raw"
    else
        $SSH 'cat /dev/fb0' > "$SHOTS/$NAME.raw"
    fi

    python3 "$HERE/tools/fbshot.py" "$SHOTS/$NAME.raw" "$SHOTS/$NAME.png" "$WIDTH" "$HEIGHT"
    rm -f "$SHOTS/$NAME.raw"
    echo "$SHOTS/$NAME.png  (source: $SOURCE)"
}

case "${1:-}" in
crt480) shift; CRT_SIZE=640x480; shot_set ${*:-$CRT_STANDARD} ;;   # the copy of the GUI draws for that screen size: no MiSTer.ini change, no restart
crt240) shift; CRT_SIZE=640x240; shot_set ${*:-$CRT_STANDARD} ;;
set)   shift; shot_set "$@" ;;
set-crt) shift
    SIZE=$($SSH 'cat /sys/class/graphics/fb0/virtual_size 2>/dev/null' | tr -d '\r')
    [ "${SIZE##*,}" -le 600 ] 2>/dev/null || { echo "the device runs ${SIZE:-an unknown resolution}: set a low video mode in MiSTer.ini and restart first (docs/CRT.md)"; exit 1; }
    shot_set ${*:-$CRT_STANDARD} ;;
one)
    shift
    [ $# -ge 2 ] || { echo "usage: tools/screenshot.sh one NAME FRAMES [gui arguments ...]"; exit 1; }
    name=$1; frames=$2; shift 2
    render "$name" "$frames" "$SHOTS" "$@"
    ;;
live)  shift; shot_live "$@" ;;
"")    shot_live ;;
*)     shot_live "$1" ;;
esac
