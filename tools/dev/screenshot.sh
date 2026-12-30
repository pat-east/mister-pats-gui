#!/bin/sh
# Screenshots of the GUI on the MiSTer, brought back as PNG.
#
#   tools/dev/screenshot.sh set [name ...]   render the standard set into screenshots/ and rewrite
#                                        the gallery in README.md (tools/dev/update-readme-screenshots.py)
#   tools/dev/screenshot.sh set-crt [name ...]   (on a device at 640x480: crt-*.png; at 240 lines, 15 kHz: crt240-*.png)
#                                        the same for the compact (CRT) display, into screenshots/crt-*.png. The device must run
#                                        a low resolution (video_mode=6, 640x480 in MiSTer.ini); the script checks and refuses
#                                        otherwise (crt480 and crt240 below do not need that). "set" refuses on such a device in turn, so no picture ends up under the wrong name.
#   tools/dev/screenshot.sh crt480 [name ...]   the CRT pictures of a Full HD device: the copy of the GUI draws for a 640x480 (crt480) or a
#   tools/dev/screenshot.sh crt240 [name ...]   640x240 (crt240, 15 kHz) screen (mister-gui --size) and copies nothing to the television.
#                                        No MiSTer.ini change, no restart. crt-*.png and crt240-*.png (every line written twice).
#   tools/dev/screenshot.sh survey [name ...]    the wide survey: every tab, view, Settings page, sub-menu and dialog that key presses reach
#   tools/dev/screenshot.sh survey480 [name ...] and that shows no personal data, in one display: Full HD (survey, needs a Full HD device),
#   tools/dev/screenshot.sh survey240 [name ...] CRT 480p (survey480) or CRT 240p (survey240, every line twice). Into build/survey/{full,crt480,crt240}/
#   tools/dev/screenshot.sh survey-all [name ...]   (not screenshots/, no README change) plus an overview build/survey/index.html with one row per
#   tools/dev/screenshot.sh survey-list          screen and one column per display. survey-all runs the three one after the other (Full HD device).
#                                        survey-list prints the names. The pictures only read: the key that starts a scan, an install, a
#                                        sign-in, a backup or a reboot is never pressed.
#                                        survey ... --session (or SHOT_SESSION=1): ONE copy of the GUI takes all the pictures of a run,
#                                        going back to the start tab ("reset") between them, instead of one copy per picture. Much faster
#                                        (no start, no ssh round trips per picture); the default way stays the one picture per copy. Only
#                                        for the survey: set, crt480, crt240 and one are not affected. SHOT_SETTLE (frames, default 30)
#                                        is the most a picture waits after its last key; the per-picture frame counts are only an upper bound.
#                                        In a session every wait:N of a recipe runs at SHOT_WAIT_PCT percent (default 50) of N. Fewer frames are a
#                                        quicker picture and sometimes a half loaded one: raise it when something is missing.
#   tools/dev/screenshot.sh one NAME FRAMES [gui arguments ...]
#                                        render any one screen into build/shots/NAME.png
#   tools/dev/screenshot.sh live [NAME]      photograph what the running GUI shows right now
#   tools/dev/screenshot.sh NAME             the same as "live NAME" (how this script always worked)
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
#   DEVICE          ssh target                         (default root@192.168.64.191)
#   REMOTE          the GUI's directory on the device  (default /media/fat/mister-pat)
#   GUI             the binary inside REMOTE           (default mister-gui)
#   CONTROLLER_ROW  see above                          (default 0)
#   SHOT_START_VIEW see above                          (default: read from the device)
#   SHOT_BIOS_ROW   1 when Settings -> System shows the "BIOS files" row, else 0   (default 0; survey only)
#   SHOT_OUT        folder of the survey                (default build/survey)
#
# Only the GUI that is on the device is used, so deploy a build first (tools/dev/deploy.sh). It
# must be one that knows --press; older ones ignore it and show the screen they started on.
set -e

DEVICE=${DEVICE:-root@192.168.64.163}
REMOTE=${REMOTE:-/media/fat/mister-pat}
GUI=${GUI:-mister-gui}
CONTROLLER_ROW=${CONTROLLER_ROW:-0}
HERE=$(cd "$(dirname "$0")/../.." && pwd)
SHOTS="$HERE/build/shots"
SET_DIR="$HERE/screenshots"

# LogLevel=ERROR hides the harmless "post-quantum key exchange" warning that every connection would print.
SSH="ssh -o BatchMode=yes -o LogLevel=ERROR $DEVICE"

# ---- Progress output ------------------------------------------------------------------------------------------------------
# On a terminal: colours, symbols, a spinner and an overall progress bar. Without one (a pipe, a log file): plain lines.
# NO_COLOR=1 switches the colours off; a terminal that is not UTF-8 gets ASCII symbols.
T_START=$(date +%s)
PIC_N=0; PIC_TOTAL=1; SPIN_I=0
UI_TTY=0; [ -t 1 ] && UI_TTY=1
c_ok=""; c_bad=""; c_dim=""; c_acc=""; c_b=""; c_0=""
if [ $UI_TTY = 1 ] && [ -z "${NO_COLOR:-}" ]; then
    c_ok=$(printf '\033[32m'); c_bad=$(printf '\033[31m'); c_dim=$(printf '\033[2m')
    c_acc=$(printf '\033[36m'); c_b=$(printf '\033[1m'); c_0=$(printf '\033[0m')
fi
case ${LC_ALL:-${LC_CTYPE:-${LANG:-}}} in
*UTF-8*|*utf8*|*UTF8*)
    SYM_OK="✓"; SYM_BAD="✗"; B_FULL="█"; B_EMPTY="░"; SPIN="⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏"
    BX_TL="╭"; BX_TR="╮"; BX_BL="╰"; BX_BR="╯"; BX_H="─"; BX_V="│" ;;
*)
    SYM_OK="+"; SYM_BAD="x"; B_FULL="#"; B_EMPTY="-"; SPIN="| / - \\"
    BX_TL="+"; BX_TR="+"; BX_BL="+"; BX_BR="+"; BX_H="-"; BX_V="|" ;;
esac

say() { printf '  %s[%s]%s %s\n' "$c_dim" "$(mmss $(( $(date +%s) - T_START )))" "$c_0" "$*"; }
mmss() { printf '%d:%02d' $(($1 / 60)) $(($1 % 60)); }
spin_char() { set -- $SPIN; shift $((SPIN_I % $#)); printf '%s' "$1"; }
bar() {    # DONE TOTAL WIDTH
    f=$(( $1 * $3 / $2 )); k=0; out=""
    while [ $k -lt $3 ]; do
        if [ $k -lt $f ]; then out="$out$B_FULL"; else out="$out$B_EMPTY"; fi
        k=$((k + 1))
    done
    printf '%s' "$out"
}
box() {    # lines in a rounded frame
    w=0; for l in "$@"; do [ ${#l} -le $w ] || w=${#l}; done
    h=""; k=0; while [ $k -lt $((w + 4)) ]; do h="$h$BX_H"; k=$((k + 1)); done
    printf '  %s%s%s%s%s\n' "$c_acc" "$BX_TL" "$h" "$BX_TR" "$c_0"
    for l in "$@"; do printf '  %s%s%s  %-*s  %s%s%s\n' "$c_acc" "$BX_V" "$c_0" "$w" "$l" "$c_acc" "$BX_V" "$c_0"; done
    printf '  %s%s%s%s%s\n' "$c_acc" "$BX_BL" "$h" "$BX_BR" "$c_0"
}
# Two lines while a picture is made: the picture (spinner, what it is, what the script waits for) and the overall bar below it.
pic_live() {    # PHASE
    [ $UI_TTY = 1 ] || return 0
    SPIN_I=$((SPIN_I + 1))
    el=$(( $(date +%s) - T_START )); done_n=$((PIC_N - 1))
    eta=""; [ "$done_n" -gt 0 ] && eta="   about $(mmss $(( (PIC_TOTAL - done_n) * el / done_n ))) to go"
    printf '\r\033[K  %s%s%s  %2d/%d  %-26s %s%-26s%s %s%s%s\n' \
        "$c_acc" "$(spin_char)" "$c_0" "$PIC_N" "$PIC_TOTAL" "$what" "$c_dim" "$name" "$c_0" "$c_b" "$1" "$c_0"
    printf '\033[K  %s%s%s %3d%%%s%s\033[1A\r' \
        "$c_acc" "$(bar $done_n $PIC_TOTAL 30)" "$c_0" $((done_n * 100 / PIC_TOTAL)) "$c_dim" "$eta$c_0"
}
pic_end() {    # ok|bad TEXT
    [ $UI_TTY = 1 ] && printf '\r\033[K'
    if [ "$1" = ok ]; then mark="$c_ok$SYM_OK$c_0"; col=$c_dim; else mark="$c_bad$SYM_BAD$c_0"; col=$c_bad; fi
    printf '  %s  %2d/%d  %-26s %s%-26s%s %s%s%s\n' "$mark" "$PIC_N" "$PIC_TOTAL" "$what" "$c_dim" "$name" "$c_0" "$col" "$2" "$c_0"
    [ $UI_TTY = 1 ] && printf '\033[K'
    return 0
}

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
# What a picture shows, in a few words (for the progress line).
describe() {
    case ${1#crt-} in
    home) echo "Home tab" ;; favorites) echo "Favorites tab" ;; playlists) echo "Playlists tab" ;;
    playlist-add-to) echo "Add to list dialog" ;; systems) echo "Systems tab" ;; arcade) echo "Arcade tab" ;;
    games) echo "Games tab" ;; snes-grid) echo "SNES games, grid view" ;; snes-small) echo "SNES games, small grid" ;;
    snes-list) echo "SNES games, list view" ;; snes-sliding) echo "SNES games, sliding view" ;; snes-filter) echo "SNES games, filter" ;;
    select-version) echo "Select version dialog" ;; profile) echo "Profile tab" ;; game-achievements) echo "Achievements of a game" ;;
    settings) echo "Settings, categories" ;; settings-rows) echo "Settings, rows" ;; settings-game-data) echo "Settings, Game data" ;;
    settings-retroachievements) echo "RetroAchievements settings" ;; settings-interface) echo "Settings, Interface" ;;
    settings-playlists) echo "Settings, Playlists" ;; settings-accessibility) echo "Settings, Accessibility" ;;
    settings-system) echo "Settings, System + MiSTer" ;; settings-mister) echo "Settings, Set up display" ;; settings-mister-all) echo "Settings, All MiSTer.ini settings" ;; settings-mister-hdmi) echo "Settings, All settings, HDMI and refresh rate" ;;
    settings-updates) echo "Settings, Updates" ;; controller-test) echo "Controller input test" ;; disc) echo "Disc tab" ;;
    *) echo "" ;;
    esac
}

render() {
    name=$1; frames=$2; out=$3; shift 3
    mkdir -p "$out"

    # Safety: the copy of the GUI that draws the picture is a real GUI, so it runs with --dry-run: a "confirm" on a game builds the launch file
    # but never sends the command that loads the core, whatever the key list does on this device's library. (A picture once started a
    # game on the television because the library did not match its key list.)

    # The CRT pictures of a device that runs Full HD: the copy draws for the screen size in CRT_SIZE (see crt480, crt240).
    size_arg=""
    case $name in crt-*) [ -z "${CRT_SIZE:-}" ] || size_arg="--size $CRT_SIZE" ;; esac

    # The copy writes its canvas and should then exit; on the device it can stay behind (and keep drawing to the television), so it is
    # watched and ended as soon as the picture exists (at most SHOT_WAIT seconds, default 300; more for the long Arcade list, see FRAMES).
    maxwait=${SHOT_WAIT:-300}
    t0=$(date +%s)
    what=$(describe "$name")
    if [ -n "${SHOT_VERBOSE:-}" ]; then
        keys=$(printf '%s' "$*" | sed -n 's/.*--press "\{0,1\}\([^"]*\).*/\1/p')
        echo "         keys: ${keys:-(none)}   frames: $frames"
    fi

    pic_live "starting"
    $SSH "rm -f /tmp/shot.raw /tmp/shot.log /tmp/shot.pid
          $REMOTE/$GUI --frames $frames --dry-run --dump /tmp/shot.raw $* $size_arg > /tmp/shot.log 2>&1 < /dev/null &
          echo \$! > /tmp/shot.pid" > "$out/$name.log" 2>&1 \
        || { pic_end bad "could not start the GUI on the device"; tail -5 "$out/$name.log"; return 1; }

    i=0; state=run; nextplain=0
    while [ "$i" -lt "$maxwait" ]; do
        poll=$($SSH 'if grep -q "canvas written" /tmp/shot.log 2>/dev/null; then echo done; elif kill -0 $(cat /tmp/shot.pid) 2>/dev/null; then echo run; else echo dead; fi' 2>/dev/null) || poll=run
        state=$poll
        [ "$state" = run ] || break
        i=$(( $(date +%s) - t0 ))
        pic_live "drawing ${i}s of max ${maxwait}s"
        sleep 1
    done
    $SSH 'sleep 1; kill -9 $(cat /tmp/shot.pid) 2>/dev/null; true' > /dev/null 2>&1
    if [ "$state" != done ]; then
        case $state in
        dead) pic_end bad "the GUI ended without writing a picture" ;;
        *)    pic_end bad "no picture after ${maxwait}s (SHOT_WAIT raises the limit)" ;;
        esac
        $SSH 'tail -5 /tmp/shot.log' 2>/dev/null
        return 1
    fi

    pic_live "fetching"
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
        [ "$height" -le 600 ] || { pic_end bad "refused, the device runs ${width}x${height}; the CRT pictures need a low resolution (see docs/CRT.md)"; rm -f "$out/$name.raw" "$out/$name.log"; return 1; }
        if [ "$height" -le 300 ]; then outname=crt240-${name#crt-}; repeat=2; fi ;;
    *)  [ "$height" -gt 600 ] || { pic_end bad "refused, the device runs ${width}x${height}, which is the compact display; this picture is the Full HD one"; rm -f "$out/$name.raw" "$out/$name.log"; return 1; } ;;
    esac
    pic_live "converting"
    python3 "$HERE/tools/dev/fbshot.py" "$out/$name.raw" "$out/$outname.png" "$width" "$height" "$repeat" > /dev/null
    rm -f "$out/$name.raw" "$out/$name.log"
    took=$(( $(date +%s) - t0 ))
    pic_end ok "${took}s"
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

# The keys that move the Systems tab's cursor from the first tile to a system, found by its name on the device (the tile order is the Systems
# tab's: group, then name; Arcade has its own tab). The positions used to be counted by hand, and the Amiga, which sorts first, moved them all.
# 6 tiles per row in Full HD, 4 in the compact grid. Prints nothing and returns 1 when the device does not list the system.
system_tiles() {   # system_tiles NAME -> "right,right,down,..."
    cols=6; [ -z "${COMPACT:-}" ] || cols=4
    idx=$($SSH 'T=$(sed -n "s/^token=//p" '"$REMOTE"'/api.txt); P=$(sed -n "s/^port=//p" '"$REMOTE"'/api.txt); curl -s -H "Authorization: Bearer $T" "http://127.0.0.1:${P:-8080}/api/v1/systems?includeHidden=false"' 2>/dev/null |
        python3 -c '
import json, sys
name = sys.argv[1].lower()
items = [i for i in json.load(sys.stdin)["items"] if not i.get("arcade")]
items.sort(key=lambda i: i["name"].lower())
for n, i in enumerate(items):
    if i["name"].lower() == name:
        print(n)
        break
' "$1" 2>/dev/null)
    [ -n "$idx" ] || return 1
    r=$(steps right $((idx % cols))); d=$(steps down $((idx / cols)))
    echo "${r}${r:+${d:+,}}${d}"
}

pre() {   # pre LIST -> ",LIST" (nothing for an empty list), to append to a press list
    [ -n "$1" ] && echo ",$1"
    return 0
}

# navigate SALT MAXDOWN MAXRIGHT [MINRIGHT] -> a --press list, and says what it picked
navigate() {
    d=$(pick 2 "$2" "$1"); r=$(pick "${4:-0}" "$3" $(($1 + 7)))
    [ -z "${SHOT_VERBOSE:-}" ] || echo "         navigation: $d down, $r right (seed $SEED)" >&2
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
settings-interface settings-playlists settings-accessibility settings-system settings-mister settings-mister-all settings-mister-hdmi settings-updates controller-test"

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
    PIC_TOTAL=$(set -- $wanted; echo $#)
    echo ""
    box "MiSTer screenshots" "$PIC_TOTAL pictures from $DEVICE" "Game lists start in the $SHOT_START_VIEW view, saved in screenshots/"
    echo ""

    # The copies of the GUI that draw the pictures are real GUIs: a key press that lands on a toggle, a view change or a Hold X
    # changes the device's own files (preferences.txt, favorites, history, playlists). A recipe that missed a row once switched
    # "Organize game-versions" off, and every picture after it showed each ROM as its own game. So the files are saved first and put
    # back afterwards, whatever the pictures did.
    state_save
    trap state_restore EXIT INT TERM

    for name in $wanted; do
        PIC_N=$((PIC_N + 1))   # counted here: some recipes run render in a subshell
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
        snes-grid)   (render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(system_tiles SNES),confirm,wait:150$(pre "$(views grid)"),$(navigate 1 3 3 1)") ;;
        snes-small)  (render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(system_tiles SNES),confirm,wait:150$(pre "$(views small)"),$(navigate 2 3 3 1)") ;;
        snes-list)   (render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(system_tiles SNES),confirm,wait:150$(pre "$(views list)"),$(navigate 3 3 0)") ;;
        snes-sliding) (render $name 250 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(system_tiles SNES),confirm,wait:150$(pre "$(views sliding)"),$(steps down 5),wait:40") ;;
        snes-filter) (render $name 400 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(system_tiles SNES),confirm,wait:150$(pre "$(views grid)"),start,x,right,down,confirm,wait:20") ;;
        game-achievements)
            # From Home: the first game of "Recently played" (history.txt, newest first) whose title matches SHOT_ACHIEVEMENT_GAME (a regex,
            # default: SNES games the device's RetroAchievements list gives achievements). Select opens its options, which start on
            # "Start game"; one "up" focuses Achievements, A opens the list. (The position used to be fixed; after playing something else
            # the picture showed another game without any achievements.)
            ach_title=${SHOT_ACHIEVEMENT_GAME:-Street Fighter|Killer Instinct|ActRaiser|Batman Returns}
            ach_n=$($SSH "awk -F'\t' -v re='$ach_title' '\$3 ~ re { print NR - 1; exit }' $REMOTE/history.txt" 2>/dev/null)
            [ -n "$ach_n" ] || { pic_end bad "no game of the history matches '$ach_title' (SHOT_ACHIEVEMENT_GAME)"; return 1; }
            ach_keys=$(steps right $ach_n)
            (render $name 600 "$SET_DIR" --no-grab \
                --press "${ach_keys:+$ach_keys,}select,wait:300,up,confirm,wait:300") ;;
        select-version)
            # Systems -> Game Gear (found by name, system_tiles) -> Adventures of Batman & Robin (third game) -> Select. The
            # "confirm" opens a system and only that; no confirm follows on a game. The long wait lets the video check settle. The Grid view first: there Right
            # moves one game, in the List and Sliding views ten.
            (render $name 900 "$SET_DIR" --no-grab \
                --press "next,next,next,$(system_tiles "Game Gear"),confirm,wait:150$(pre "$(views grid)"),right,right,select,wait:700") ;;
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
            # The cursor on "Set up display", the first row under the heading MiSTer: Device (Info, MiSTer Main, Disc drive status, Disc cores) above it.
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,down,wait:5" ;;
        settings-mister)
            # Set up display opens the wizard, first the warning (one confirm), then its first page (what the MiSTer is connected to). It only reads MiSTer.ini; nothing is written.
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,down,confirm,wait:5,confirm,wait:10" ;;
        settings-mister-all)
            # All settings is the row under Set up display; after the warning and "Global MiSTer settings" it opens the list of every MiSTer.ini setting, in groups. Only reads MiSTer.ini; nothing is written.
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,down,down,confirm,wait:5,confirm,wait:5,confirm,wait:10" ;;
        settings-mister-hdmi)
            # The second group of All settings (Video output and scaling, HDMI and refresh rate, ...). The group list skips a group the Main offers nothing in,
            # so look at the picture. Only reads MiSTer.ini; nothing is written.
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,down,down,confirm,wait:5,confirm,wait:5,confirm,wait:10,down,confirm,wait:10" ;;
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
        crt-snes-grid) (render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(COMPACT=1 system_tiles SNES),confirm,wait:150$(pre "$(crt_views grid)"),$(navigate 1 3 3 1)") ;;
        crt-snes-list) (render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(COMPACT=1 system_tiles SNES),confirm,wait:150$(pre "$(crt_views list)"),$(navigate 3 3 0)") ;;
        crt-snes-sliding) (render $name 300 "$SET_DIR" --no-grab \
                         --press "next,next,next,$(COMPACT=1 system_tiles SNES),confirm,wait:150$(pre "$(crt_views sliding)"),$(steps down 5),wait:40") ;;
        crt-profile) render $name 600 "$SET_DIR" --no-grab --press "prev,prev,wait:400" ;;
        crt-settings) render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,wait:10" ;;            # the rail unfolded
        crt-settings-rows) render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,right,down,wait:10" ;;
        crt-settings-interface)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,right,wait:5" ;;
        crt-settings-system)
            render $name 100 "$SET_DIR" --no-grab --press "next,next,next,next,next,next,down,down,down,down,down,down,down,right,down,down,down,down,wait:5" ;;
        *)
            echo "  unknown picture: $name (known: $STANDARD $CRT_STANDARD)" ; return 1 ;;
        esac
    done

    echo ""
    printf '  %s%s%s  %s%d pictures%s in %s, saved in screenshots/\n' "$c_ok" "$SYM_OK" "$c_0" "$c_b" "$PIC_TOTAL" "$c_0" "$(mmss $(( $(date +%s) - T_START )))"
    if [ "${MISTER_SCREENSHOTS_GALLERY_ONLY:-0}" != 1 ]; then
        say "updating the gallery in README.md"
        MISTER_SCREENSHOTS_GALLERY_ONLY=1 python3 "$HERE/tools/dev/update-readme-screenshots.py"
    fi
}

# ---------------------------------------------------------------------------------------
# survey: the wide set for looking at every display (not the README set)
# ---------------------------------------------------------------------------------------
# One recipe per screen: NAME -> "frames|press list|extra gui arguments". The same recipe is drawn for Full HD, CRT 480p and CRT 240p;
# where the compact display moves differently (the Systems grid has four columns, Y cycles only Grid, List and Sliding) the recipe asks
# $COMPACT. Settings is "next" x6 from Home (Home, Favorites, Playlists, Systems, Arcade, Games, Settings: make a playlist first, as above).
# Settings categories, top to bottom: Library 0, Game data 1, RetroAchievements 2, Controllers 3, Interface 4, Accessibility 5, Updates 6,
# System 7. Row numbers count the rows that can take the cursor (headings do not), from 0, with the device in its usual state; a missing
# disc drive, a BIOS row (SHOT_BIOS_ROW) or an adapter that is not there changes the rows below it, so look at the first run.
#
# Safe by construction: a recipe stops on the first page of a flow (an introduction, an offer, a question), never on the key that
# starts a scan, an install, a sign-in, a backup or a reboot, and the device's own files are put back afterwards (state_save).
SURVEY_TABS="survey-home survey-favorites survey-playlists survey-systems survey-arcade survey-games survey-disc survey-profile"
SURVEY_GAMES="survey-snes-grid survey-snes-small survey-snes-list survey-snes-sliding survey-snes-filter survey-snes-letters survey-snes-options survey-snes-search"
SURVEY_HOME="survey-home-options survey-home-add-to survey-home-section"
SURVEY_SETTINGS="survey-settings survey-settings-library survey-settings-library-end survey-lib-build survey-lib-boxart survey-lib-missing survey-lib-core-updates survey-lib-extra-cores survey-lib-playlists
survey-settings-game-data survey-gd-info survey-gd-tgdb-key survey-gd-ss-user survey-gd-videos survey-settings-game-data-end
survey-settings-ra survey-ra-account survey-ra-api-key survey-ra-cores survey-ra-main
survey-settings-controllers survey-controllers-list survey-controllers-test survey-controllers-deadzone survey-controllers-wizard survey-controllers-bluetooth
survey-settings-interface survey-interface-consoles survey-settings-interface-end
survey-settings-accessibility survey-settings-accessibility-end
survey-settings-updates survey-updates-changelog
survey-settings-system survey-sys-info survey-sys-main survey-sys-disc survey-sys-disc-cores survey-sys-bios survey-sys-display survey-sys-all survey-sys-all-group survey-sys-review survey-sys-reboot survey-sys-timezone survey-sys-wifi survey-settings-system-end"
SURVEY_ALL="$SURVEY_TABS $SURVEY_GAMES $SURVEY_HOME $SURVEY_SETTINGS"

# Settings: the press list that opens category N with the cursor on its first row; settings_row adds R rows down and then EXTRA.
SETTINGS_KEYS="next,next,next,next,next,next"
settings_cat() { echo "$SETTINGS_KEYS$(downs "$1"),right,wait:5"; }
settings_row() { echo "$(settings_cat "$1")$(downs "$2")$3"; }
# SNES in Systems: five right and one down in the Full HD grid, three right and two down in the compact grid of four columns.
snes_keys() {
    echo "next,next,next,$(system_tiles SNES),confirm,wait:150"
}
view_keys() { if [ -n "${COMPACT:-}" ]; then crt_views "$1"; else views "$1"; fi; }
sys_row() { echo $(( $1 + ${SHOT_BIOS_ROW:-0} )); }   # a System row below the BIOS row

# survey_recipe NAME -> "FRAMES|PRESS|ARGS", or nothing where the picture does not exist
survey_recipe() {
    n=${1#survey-}
    snes=$(snes_keys)
    case $n in
    # ---- the tabs
    home)        echo "120|wait:10|--no-grab" ;;
    favorites)   echo "120|next,wait:10|--no-grab" ;;
    playlists)   echo "150|next,next,right,right,wait:20|--no-grab" ;;
    systems)     echo "500|next,next,next,wait:400|--no-grab" ;;
    # No --boxart-only here: it checks every Arcade game's cover files on the card in one go (about 2 minutes); games without a cover show as empty tiles.
    arcade)      echo "400|next,next,next,next,wait:100,$(navigate 4 3 4)|--no-grab" ;;
    games)       echo "150|next,next,next,next,next,wait:30|--no-grab" ;;
    disc)        echo "150|prev,wait:20|--no-grab" ;;
    profile)     echo "600|prev,prev,wait:400|--no-grab" ;;
    # ---- the game lists of one system and what opens over them
    snes-grid)   echo "300|$snes$(pre "$(view_keys grid)"),$(navigate 1 3 3 1)|--no-grab" ;;
    snes-small)  [ -n "${COMPACT:-}" ] || echo "300|$snes$(pre "$(view_keys small)"),$(navigate 2 3 3 1)|--no-grab" ;;
    snes-list)   echo "300|$snes$(pre "$(view_keys list)"),$(navigate 3 3 0)|--no-grab" ;;
    snes-sliding) echo "250|$snes$(pre "$(view_keys sliding)"),$(steps down 5),wait:40|--no-grab" ;;
    snes-filter) echo "400|$snes$(pre "$(view_keys grid)"),start,x,right,down,confirm,wait:20|--no-grab" ;;
    snes-letters) echo "300|$snes$(pre "$(view_keys list)"),jumpnext,jumpnext,wait:10|--no-grab" ;;     # the letter jump of a long list
    # snes-options IS the detail view of a game (Select opens it); never "confirm" on it, that starts the game
    snes-options) echo "400|$snes$(pre "$(view_keys grid)"),right,right,select,wait:300|--no-grab" ;;    # Select: the game's options
    snes-search) echo "300|$snes$(pre "$(view_keys grid)"),up,up,confirm,wait:20|--no-grab" ;;           # the search field opens the keyboard
    # ---- Home: the focused game's options, Add to list, the sections
    home-options) echo "300|wait:20,select,wait:200|--no-grab" ;;
    home-add-to)  echo "150|wait:10,fav,wait:20|--no-grab" ;;
    home-section) echo "150|wait:10,down,down,wait:10|--no-grab" ;;
    # ---- Settings, Library (0)
    settings)    echo "100|$SETTINGS_KEYS,wait:10|--no-grab" ;;
    settings-library) echo "100|$(settings_cat 0)|--no-grab" ;;
    settings-library-end) echo "100|$(settings_cat 0)$(downs 12)|--no-grab" ;;
    lib-build)   echo "100|$(settings_row 0 0 ",confirm,wait:30")|--no-grab" ;;
    lib-boxart)  echo "100|$(settings_row 0 1 ",confirm,wait:30")|--no-grab" ;;
    lib-missing) echo "100|$(settings_row 0 2 ",confirm,wait:30")|--no-grab" ;;
    lib-core-updates) echo "100|$(settings_row 0 4 ",confirm,wait:20")|--no-grab" ;;
    lib-extra-cores) echo "120|$(settings_row 0 5 ",confirm,wait:40")|--no-grab" ;;
    lib-playlists) echo "150|$(settings_row 0 7 ",confirm,wait:20")|--no-grab" ;;
    # ---- Game data (1)
    settings-game-data) echo "100|$(settings_cat 1)|--no-grab" ;;
    gd-info)     echo "100|$(settings_row 1 0 ",confirm,wait:20")|--no-grab" ;;
    gd-tgdb-key) echo "100|$(settings_row 1 3 ",confirm,wait:20")|--no-grab" ;;                # the on-screen keyboard
    gd-ss-user)  echo "100|$(settings_row 1 6 ",confirm,wait:20")|--no-grab" ;;
    gd-videos)   echo "100|$(settings_row 1 10 ",confirm,wait:30")|--no-grab" ;;
    settings-game-data-end) echo "100|$(settings_cat 1)$(downs 14)|--no-grab" ;;
    # ---- RetroAchievements (2)
    settings-ra) echo "100|$(settings_cat 2)|--no-grab" ;;
    ra-account)  echo "100|$(settings_row 2 2 ",confirm,wait:20")|--no-grab" ;;                # the sign-in form; nothing is sent
    ra-api-key)  echo "100|$(settings_row 2 4 ",confirm,wait:20")|--no-grab" ;;
    ra-cores)    echo "100|$(settings_row 2 5 ",confirm,wait:40")|--no-grab" ;;
    ra-main)     echo "100|$(settings_row 2 6 ",confirm,wait:30")|--no-grab" ;;
    # ---- Controllers (3); the controller input test needs the pad (no --no-grab)
    settings-controllers) echo "100|$(settings_cat 3)|--no-grab" ;;
    controllers-list)  echo "100|$(settings_row 3 0 ",confirm,wait:20")|--no-grab" ;;
    controllers-test)  echo "100|$(settings_row 3 0 ",confirm,wait:5$(downs "$CONTROLLER_ROW"),confirm,wait:20")|" ;;
    controllers-deadzone) echo "100|$(settings_row 3 0 ",confirm,wait:5$(downs "$CONTROLLER_ROW"),x,wait:20")|--no-grab" ;;
    controllers-wizard) echo "100|$(settings_row 3 0 ",confirm,wait:5$(downs "$CONTROLLER_ROW"),view,wait:20")|--no-grab" ;;
    controllers-bluetooth) echo "100|$(settings_row 3 0 ",confirm,wait:5$(downs 40),wait:10")|--no-grab" ;;   # the last row of the list
    # ---- Interface (4)
    settings-interface) echo "100|$(settings_cat 4)|--no-grab" ;;
    interface-consoles) echo "100|$(settings_row 4 0 ",confirm,wait:30")|--no-grab" ;;
    settings-interface-end) echo "100|$(settings_cat 4)$(downs 13)|--no-grab" ;;
    # ---- Accessibility (5)
    settings-accessibility) echo "100|$(settings_cat 5)|--no-grab" ;;
    settings-accessibility-end) echo "100|$(settings_cat 5)$(downs 5)|--no-grab" ;;
    # ---- Updates (6)
    settings-updates) echo "120|$(settings_cat 6),wait:30|--no-grab" ;;
    updates-changelog) echo "150|$(settings_cat 6)$(downs 40),confirm,wait:60|--no-grab" ;;   # the last row: Read full changelog
    # ---- System (7); the rows below the BIOS row move by SHOT_BIOS_ROW
    settings-system) echo "100|$(settings_cat 7)|--no-grab" ;;
    sys-info)    echo "100|$(settings_row 7 0 ",confirm,wait:30")|--no-grab" ;;
    sys-main)    echo "100|$(settings_row 7 1 ",confirm,wait:30")|--no-grab" ;;
    sys-disc)    echo "100|$(settings_row 7 2 ",confirm,wait:30")|--no-grab" ;;
    sys-disc-cores) echo "100|$(settings_row 7 3 ",confirm,wait:30")|--no-grab" ;;
    sys-bios)    [ "${SHOT_BIOS_ROW:-0}" = 1 ] && echo "100|$(settings_row 7 4 ",confirm,wait:30")|--no-grab" ;;
    sys-display) echo "100|$(settings_row 7 "$(sys_row 4)" ",confirm,wait:5,confirm,wait:10")|--no-grab" ;;    # the warning is the first confirm
    sys-all)     echo "100|$(settings_row 7 "$(sys_row 5)" ",confirm,wait:5,confirm,wait:5,confirm,wait:10")|--no-grab" ;;
    sys-all-group) echo "100|$(settings_row 7 "$(sys_row 5)" ",confirm,wait:5,confirm,wait:5,confirm,wait:10,down,confirm,wait:10")|--no-grab" ;;
    sys-review)  echo "100|$(settings_row 7 "$(sys_row 6)" ",confirm,wait:30")|--no-grab" ;;               # reads MiSTer.ini and compares; nothing is saved
    sys-reboot)  echo "100|$(settings_row 7 "$(sys_row 8)" ",confirm,wait:10")|--no-grab" ;;               # the question only, never answered
    sys-timezone) echo "100|$(settings_row 7 "$(sys_row 10)" ",confirm,wait:30")|--no-grab" ;;
    sys-wifi)    echo "100|$(settings_row 7 "$(sys_row 11)" ",confirm,wait:40")|--no-grab" ;;               # needs an adapter, else the row is off
    settings-system-end) echo "100|$(settings_cat 7)$(downs 60)|--no-grab" ;;
    esac
    return 0
}

survey_index() {   # SURVEY_DIR -> index.html: one row per screen, one column per display
    d=$1
    {
        echo '<!DOCTYPE html><meta charset="utf-8"><title>Screenshot survey</title>'
        echo '<style>body{font:14px system-ui;background:#111;color:#ddd;margin:16px}table{border-collapse:collapse}td,th{padding:6px;vertical-align:top;border-bottom:1px solid #333}'
        echo 'img{display:block;max-width:560px}a{color:#7ab}th{text-align:left;position:sticky;top:0;background:#111}</style>'
        echo '<h1>Screenshot survey</h1><p>Full HD, CRT 480p and CRT 240p side by side. Made by tools/dev/screenshot.sh survey.</p><table>'
        echo '<tr><th>Screen</th><th>Full HD</th><th>CRT 480p</th><th>CRT 240p</th></tr>'
        for name in $SURVEY_ALL; do
            [ -e "$d/full/$name.png" ] || [ -e "$d/crt480/crt-$name.png" ] || [ -e "$d/crt240/crt240-$name.png" ] || continue
            printf '<tr><td>%s</td>' "${name#survey-}"
            for cell in "full/$name.png" "crt480/crt-$name.png" "crt240/crt240-$name.png"; do
                if [ -e "$d/$cell" ]; then printf '<td><a href="%s"><img src="%s" loading="lazy"></a></td>' "$cell" "$cell"; else printf '<td></td>'; fi
            done
            echo '</tr>'
        done
        echo '</table>'
    } > "$d/index.html"
}

# survey_session MODE OUTDIR "NAMES": all the pictures in one run of the GUI (--shots), grouped by the GUI arguments they need
# (a picture that needs the pad is not drawn with --no-grab, so it gets a run of its own). Returns the number of failed pictures in $failed.
survey_session() {
    mode=$1; sout=$2; snames=$3
    # ssh -n: no ssh in here may read stdin (one that did ate the archive stream of the fetch below)
    SSHQ="ssh -n -o BatchMode=yes -o LogLevel=ERROR $DEVICE"
    settle=${SHOT_SETTLE:-30}
    pct=${SHOT_WAIT_PCT:-50}   # the "wait:N" steps of a recipe run at this percentage of N in a session (and the settle at the end is 30 frames, was 60)
    nl='
'
    groups=""
    for name in $snames; do
        r=$(survey_recipe "$name"); a=${r#*|}; a=${a#*|}; a=${a:--}
        case "$nl$groups$nl" in *"$nl$a$nl"*) ;; *) groups="${groups:+$groups$nl}$a" ;; esac
    done
    size_arg=""; [ -z "${CRT_SIZE:-}" ] || size_arg="--size $CRT_SIZE"
    OLDIFS=$IFS; IFS=$nl
    for g in $groups; do
        IFS=$OLDIFS
        [ "$g" != - ] || g=""
        script=""; list=""; cap=300
        for name in $snames; do
            r=$(survey_recipe "$name"); frames=${r%%|*}; r=${r#*|}; press=${r%%|*}; a=${r#*|}
            [ "${a:--}" = "${g:--}" ] || continue
            nm=$prefix$name
            used=$(printf '%s' "$press" | awk -F, '{ n = 0; for (i = 1; i <= NF; i++) n += ($i ~ /^wait:/) ? substr($i, 6) + 0 : 1; print n }')
            trail=$(( frames - used )); [ "$trail" -le "$settle" ] || trail=$settle; [ "$trail" -ge 10 ] || trail=10
            press=$(printf '%s' "$press" | awk -F, -v OFS=, -v pct="$pct" '{ for (i = 1; i <= NF; i++) if ($i ~ /^wait:/) { n = int(substr($i, 6) * pct / 100); $i = "wait:" (n < 1 ? 1 : n) } print }')
            seg="$press,wait:$trail,shot:$nm"
            script="${script:+$script,reset,}$seg"
            list="$list $nm"; cap=$(( cap + used + trail + 5 ))
        done
        [ -n "$list" ] || { IFS=$nl; continue; }
        set -- $list; total=$#
        maxwait=$(( ${SHOT_WAIT:-40} * total ))
        what="session ($total)"; name="${g:-no GUI arguments}"
        t0=$(date +%s)
        $SSHQ "rm -rf /tmp/shots /tmp/shots.log /tmp/shots.pid; mkdir -p /tmp/shots
              $REMOTE/$GUI --frames $cap --dry-run --shots /tmp/shots $g --press '$script' $size_arg > /tmp/shots.log 2>&1 < /dev/null &
              echo \$! > /tmp/shots.pid" > "$sout/session.log" 2>&1 \
            || { echo "  could not start the GUI on the device"; failed=$((failed + total)); continue; }
        state=run; got=0
        while :; do
            poll=$($SSHQ 'n=$(ls /tmp/shots 2>/dev/null | wc -l); if kill -0 $(cat /tmp/shots.pid) 2>/dev/null; then echo "run $n"; else echo "dead $n"; fi' 2>/dev/null) || poll="run $got"
            state=${poll%% *}; got=${poll#* }
            i=$(( $(date +%s) - t0 ))
            [ "$state" = run ] || break
            [ $UI_TTY = 1 ] && printf '\r\033[K  %s  %d/%d pictures  %ss' "$(spin_char)" "$got" "$total" "$i"
            SPIN_I=$((SPIN_I + 1))
            [ "$i" -lt "$maxwait" ] || { echo "  stopped after ${maxwait}s (SHOT_WAIT raises the limit per picture)"; break; }
            sleep 2
        done
        [ $UI_TTY = 1 ] && printf '\r\033[K'
        $SSHQ 'kill -9 $(cat /tmp/shots.pid) 2>/dev/null; true' > /dev/null 2>&1
        took=$(( $(date +%s) - t0 ))
        # fetch: one tar archive, then convert here
        rawdir="$sout/.raw"; rm -rf "$rawdir"; mkdir -p "$rawdir"
        $SSHQ 'cd /tmp/shots && tar cf - .' 2>/dev/null | tar xf - -C "$rawdir" || echo "  the fetch failed"
        fetched=$(ls "$rawdir" | wc -l | tr -d ' ')
        [ "$fetched" -ge "$total" ] || echo "  fetched $fetched of $total pictures (the device wrote $got)"
        log=$($SSHQ 'cat /tmp/shots.log' 2>/dev/null)
        for nm in $list; do
            what="session"; name=$nm; PIC_N=$((PIC_N + 1))
            if [ ! -s "$rawdir/$nm.raw" ]; then
                printf '  %s%s%s  %-34s no picture\n' "$c_bad" "$SYM_BAD" "$c_0" "$nm"; failed=$((failed + 1)); continue
            fi
            size=$(printf '%s\n' "$log" | sed -n "s|.*canvas written to /tmp/shots/$nm.raw (\([0-9]*\)x\([0-9]*\)).*|\1 \2|p" | head -n 1)
            set -- $size; width=${1:-1920}; height=${2:-1080}
            outname=$nm; repeat=1
            case $nm in
            crt-*) [ "$height" -le 600 ] || { printf '  %s%s%s  %-34s refused, the device runs %sx%s\n' "$c_bad" "$SYM_BAD" "$c_0" "$nm" "$width" "$height"; failed=$((failed + 1)); continue; }
                   if [ "$height" -le 300 ]; then outname=crt240-${nm#crt-}; repeat=2; fi ;;
            *)     [ "$height" -gt 600 ] || { printf '  %s%s%s  %-34s refused, the device runs the compact display\n' "$c_bad" "$SYM_BAD" "$c_0" "$nm"; failed=$((failed + 1)); continue; } ;;
            esac
            python3 "$HERE/tools/dev/fbshot.py" "$rawdir/$nm.raw" "$sout/$outname.png" "$width" "$height" "$repeat" > /dev/null
            printf '  %s%s%s  %s\n' "$c_ok" "$SYM_OK" "$c_0" "$outname"
        done
        rm -rf "$rawdir"
        say "$total pictures in one run: ${took}s on the device, about $(( took / total ))s each"
        IFS=$nl
    done
    IFS=$OLDIFS
}

# shot_survey MODE [names]: MODE full, crt480 or crt240
shot_survey() {
    mode=$1; shift
    wanted=${*:-$SURVEY_ALL}
    out=${SHOT_OUT:-$HERE/build/survey}
    case $mode in
    full)   CRT_SIZE=""; COMPACT=""; prefix="" ;;
    crt480) CRT_SIZE=640x480; COMPACT=1; prefix="crt-" ;;
    crt240) CRT_SIZE=640x240; COMPACT=1; prefix="crt-" ;;
    esac
    # Only the pictures that exist in this display (a recipe is empty where it does not apply, e.g. the small grid in the compact display).
    list=""
    for name in $wanted; do
        case $name in survey-*) ;; *) name=survey-$name ;; esac
        [ -n "$(survey_recipe "$name")" ] && list="$list $name"
    done
    PIC_TOTAL=$(set -- $list; echo $#); PIC_N=0
    [ "$PIC_TOTAL" -gt 0 ] || { echo "  nothing to draw (survey-list shows the names)"; return 1; }
    mkdir -p "$out/$mode"
    echo ""
    box "MiSTer screenshot survey, $mode" "$PIC_TOTAL pictures from $DEVICE" "saved in ${out#$HERE/}/$mode/, overview in ${out#$HERE/}/index.html"
    echo ""
    state_save
    trap state_restore EXIT INT TERM
    failed=0
    if [ -n "${SESSION:-}" ]; then survey_session "$mode" "$out/$mode" "$list"; list=""; fi
    for name in $list; do
        PIC_N=$((PIC_N + 1))
        r=$(survey_recipe "$name")
        frames=${r%%|*}; r=${r#*|}; press=${r%%|*}; args=${r#*|}
        # The picture is called crt-NAME for the compact displays: render() then picks the size and the file name (crt-, crt240-).
        # A failing picture is reported and the survey goes on with the next one.
        # shellcheck disable=SC2086
        (render "$prefix$name" "$frames" "$out/$mode" $args --press "$press") || failed=$((failed + 1))
    done
    echo ""
    printf '  %s%s%s  %s%d pictures%s in %s' "$c_ok" "$SYM_OK" "$c_0" "$c_b" "$((PIC_TOTAL - failed))" "$c_0" "$(mmss $(( $(date +%s) - T_START )))"
    [ "$failed" -eq 0 ] || printf ', %d failed' "$failed"
    echo ""
    survey_index "$out"
    say "overview: ${out#$HERE/}/index.html"
    state_restore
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
    # A live picture shows what the running GUI shows, with developer mode on as well (owner decision 2026-12-21). "set" and "one"
    # start a copy of the GUI that ignores it.
    if $SSH "[ -e $REMOTE/developer-mode ]"; then
        echo "note: developer mode is on, the picture shows what the running GUI shows"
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

    python3 "$HERE/tools/dev/fbshot.py" "$SHOTS/$NAME.raw" "$SHOTS/$NAME.png" "$WIDTH" "$HEIGHT"
    rm -f "$SHOTS/$NAME.raw"
    echo "$SHOTS/$NAME.png  (source: $SOURCE)"
}

# --session belongs to the survey only: take it out of the arguments there (the other commands see their arguments unchanged).
SESSION=${SHOT_SESSION:-}
case "${1:-}" in
survey*)
    n=$#
    while [ "$n" -gt 0 ]; do
        a=$1; shift
        if [ "$a" = --session ]; then SESSION=1; else set -- "$@" "$a"; fi
        n=$((n - 1))
    done
 ;;
esac
case "${1:-}" in
crt480) shift; CRT_SIZE=640x480; shot_set ${*:-$CRT_STANDARD} ;;   # the copy of the GUI draws for that screen size: no MiSTer.ini change, no restart
crt240) shift; CRT_SIZE=640x240; shot_set ${*:-$CRT_STANDARD} ;;
survey)    shift; shot_survey full "$@" ;;
survey480) shift; shot_survey crt480 "$@" ;;
survey240) shift; shot_survey crt240 "$@" ;;
survey-all) shift; shot_survey full "$@"; shot_survey crt480 "$@"; shot_survey crt240 "$@" ;;
survey-list) for n in $SURVEY_ALL; do echo "${n#survey-}"; done ;;
set)   shift; shot_set "$@" ;;
set-crt) shift
    SIZE=$($SSH 'cat /sys/class/graphics/fb0/virtual_size 2>/dev/null' | tr -d '\r')
    [ "${SIZE##*,}" -le 600 ] 2>/dev/null || { echo "the device runs ${SIZE:-an unknown resolution}: set a low video mode in MiSTer.ini and restart first (docs/CRT.md)"; exit 1; }
    shot_set ${*:-$CRT_STANDARD} ;;
one)
    shift
    [ $# -ge 2 ] || { echo "usage: tools/dev/screenshot.sh one NAME FRAMES [gui arguments ...]"; exit 1; }
    name=$1; frames=$2; shift 2
    render "$name" "$frames" "$SHOTS" "$@"
    ;;
live)  shift; shot_live "$@" ;;
"")    shot_live ;;
*)     shot_live "$1" ;;
esac
