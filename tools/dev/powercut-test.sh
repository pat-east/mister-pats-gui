#!/bin/sh
# The power cut test (docs/DB-MEASUREMENTS.md, M1). Run it in a terminal at the MiSTer: it says when to pull the plug, waits for the MiSTer
# to come back, checks the file and goes on. Writes only /media/fat/mister-pat/bench/. A stopped run continues where it was.
#   tools/dev/powercut-test.sh [CUTS]    default 20
#   tools/dev/powercut-test.sh clean     removes the folder on the MiSTer and the log
set -eu
cd "$(dirname "$0")/../.."
DEVICE=${DEVICE:-root@192.168.64.163}
B=/media/fat/mister-pat/bench
out=build/powercut; log=$out/log.txt
mkdir -p $out
run() { ssh -o BatchMode=yes -o ConnectTimeout=5 -o ServerAliveInterval=2 -o ServerAliveCountMax=3 -o LogLevel=ERROR "$DEVICE" "$@"; }
if [ "${1:-}" = clean ]; then run "rm -rf $B"; rm -rf $out; echo removed; exit 0; fi
cuts=${1:-20}

if [ ! -x $out/powercut ] || [ tools/dev/bench/powercut.c -nt $out/powercut ]; then
    echo "building ..."
    arm-unknown-linux-gnueabihf-gcc -O2 -static -DSQLITE_THREADSAFE=0 -DSQLITE_OMIT_LOAD_EXTENSION -Ithird_party/sqlite \
        tools/dev/bench/powercut.c third_party/sqlite/sqlite3.c -lm -o $out/powercut
fi
run "mkdir -p $B"
scp -q -o LogLevel=ERROR $out/powercut "$DEVICE:$B/powercut"

done_=0
if [ -f $log ]; then done_=$(grep -c '^cut ' $log || true); fi
last=0
while [ "$done_" -lt "$cuts" ]; do
    boot=$(run 'cat /proc/sys/kernel/random/boot_id')
    run "timeout 320 $B/powercut write $B/cut.db" > $out/commits.txt 2>&1 &
    writer=$!
    while [ "$(grep -c '^commit' $out/commits.txt)" -lt 20 ]; do
        kill -0 $writer 2>/dev/null || { echo "the writer stopped:"; tail -3 $out/commits.txt; exit 1; }
        sleep 1
    done
    printf '\n\a>>> %d of %d: PULL THE PLUG now (any moment), then plug it in again.\n' $((done_ + 1)) "$cuts"
    wait $writer || true
    grep FAIL $out/commits.txt && exit 1
    last=$(sed -n 's/^commit //p' $out/commits.txt | tail -1)
    printf 'waiting for the MiSTer ...'
    until new=$(run 'cat /proc/sys/kernel/random/boot_id' 2>/dev/null); do printf .; sleep 3; done
    echo
    if [ "$new" = "$boot" ]; then echo "no reboot (the plug was not pulled): again"; continue; fi

    result=$(run "$B/powercut check $B/cut.db" 2>&1) || true
    # "not properly unmounted" follows every cut and is not counted: it only says that the plug was pulled.
    card=$(run "dmesg | grep -i exfat | grep -vi 'not properly unmounted' | grep -ci 'error\|corrupt\|invalid'" || true)
    own=$(run "grep -c 'database: damaged' /media/fat/mister-pat/logs/debug.log" || true)
    case "$result" in
        "ok last="*)
            done_=$((done_ + 1))
            lost=$((last - ${result#ok last=})); [ $lost -gt 0 ] || lost=0
            echo "cut $done_: ok, lost commits $lost, card errors ${card:-?}, GUI database damaged ${own:-?}" | tee -a $log ;;
        *)
            echo "FAILED after cut $((done_ + 1)): $result" | tee -a $log
            echo "The file stays on the MiSTer in $B for a closer look."
            exit 1 ;;
    esac
    sleep 5   # let the MiSTer finish starting
done
echo; echo "passed: $done_ power cuts"; cat $log
