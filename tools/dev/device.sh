#!/bin/sh
# Looking at the MiSTer. Reads only; starts nothing there.
#   tools/dev/device.sh status        core, running GUI, version, free space, database
#   tools/dev/device.sh log [TEXT]    the last lines of the GUI's log (filtered by TEXT)
#   tools/dev/device.sh crash              the last crash, its addresses resolved to function and line
#   tools/dev/device.sh shot [FILE]   what is on the screen, as PNG (build/device-shot.png)
#   tools/dev/device.sh font          copies the GUI's font to build/fonts for tests/layout.sh
set -eu
cd "$(dirname "$0")/../.."
DEVICE=${DEVICE:-root@192.168.64.163}
R=/media/fat/mister-pat
run() { ssh -o BatchMode=yes -o ConnectTimeout=8 "$DEVICE" "$@" 2>/dev/null; }
case "${1:-status}" in
    status) run "cd $R; echo core: \$(cat /tmp/CORENAME); echo library: \$(readlink mister-pats-gui.so); ps w | grep '[m]ister-gui\|[M]iSTer_gui'; df -h /media/fat | tail -1; ls -l db 2>/dev/null" ;;
    log)    if [ -n "${2:-}" ]; then run "grep -F -- '$(printf %s "$2" | tr -d "'")' $R/logs/debug.log | tail -30"; else run "grep -v 'image cache' $R/logs/debug.log | tail -30"; fi ;;
    crash)
        lib=$(run "cd $R; readlink mister-pats-gui.so"); sum=$(run "cd $R; md5sum $lib" | cut -d' ' -f1)
        base=0x$(run "grep -m1 'r-xp.*mister-pats-gui' $R/logs/module-map.log" | cut -d- -f1)
        last=$(run "grep -v '^stack-callers' $R/logs/crash.log | tail -1")
        echo "$last" | sed 's/ pid=.*//'
        debug=
        for f in "build/deployed/$lib" "build/$lib"; do
            [ -f "$f.debug" ] && [ "$(md5 -q "$f")" = "$sum" ] && { debug=$f.debug; break; }
        done
        [ -n "$debug" ] || { echo "no symbols here for the library on the device ($lib)"; exit 1; }
        for a in $(printf '%s\n' "$last" | sed 's/ pid=.*//' | grep -oE '(pc=|lr=| )0x[0-9a-f]{6,}' | grep -oE '0x[0-9a-f]+'); do
            o=$(( a - base ))
            [ "$o" -gt 0 ] && [ "$o" -lt 67108864 ] && arm-unknown-linux-gnueabihf-addr2line -Cfipe "$debug" "$(printf '0x%x' $(( o - 1 )))"
        done ;;
    shot)
        out=${2:-build/device-shot.png}; mkdir -p "$(dirname "$out")"
        geometry=$(run 'cat /sys/module/MiSTer_fb/parameters/mode')   # format rb width height stride
        raw=$(mktemp); trap 'rm -f "$raw"' EXIT
        run 'cat /dev/fb0' > "$raw"
        python3 -I - "$raw" "$out" $geometry <<'PY'
import struct, sys, zlib
raw, out, w, h, stride = open(sys.argv[1], "rb").read(), sys.argv[2], int(sys.argv[5]), int(sys.argv[6]), int(sys.argv[7])
double = 2 if h * 2 <= w * 3 // 4 else 1   # 640x240 pixels are twice as tall as wide
rows = bytearray()
for y in range(h):
    line = raw[y * stride:y * stride + w * 4]
    rgb = bytearray(w * 3)
    rgb[0::3], rgb[1::3], rgb[2::3] = line[2::4], line[1::4], line[0::4]
    rows += (b"\0" + bytes(rgb)) * double
chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
open(out, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h * double, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b""))
PY
        echo "$out" ;;
    font)
        mkdir -p build/fonts
        scp -q "$DEVICE:$R/fonts/SpaceGrotesk-Medium.ttf" build/fonts/SpaceGrotesk-Regular.ttf 2>/dev/null
        scp -q "$DEVICE:$R/fonts/SpaceGrotesk-Bold.ttf" build/fonts/SpaceGrotesk-Bold.ttf 2>/dev/null
        echo build/fonts ;;
    *) sed -n '2,8p' "$0"; exit 2 ;;
esac
