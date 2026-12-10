#!/bin/sh
# Runs the rendering benchmark on the device with the GUI paused, and watches the device while it runs
# (docs/GPU.md, "Running it on the device").
#
#   /media/fat/mister-pat/bench/saverbench-run.sh [saverbench arguments...]
#
# Why pause the GUI: it would go on counting idle time and could start its screensaver or Attract mode in the
# middle of the measurement (which loads a game's core), and its draws would end up in the measured frames.
# The GUI is stopped (SIGSTOP), not killed: killing it makes the main program restart it, and a stopped process
# keeps its input grabs and its picture. It is continued when this script ends, however it ends.
#
# What is watched, once a second, from 3 s before the run to 5 s after it (the heat's trend shows in the tail):
#   CPU load per core and in total (from /proc/stat), the load average, the CPU clock (cpufreq, when the kernel
#   has it), available memory, and every temperature the kernel offers (/sys/class/thermal/*/temp,
#   /sys/class/hwmon/*/temp*_input). Not every MiSTer kernel has a sensor: the script says so at the start. A run
#   with no temperature column is still valid; the load and the clock are recorded anyway.
# Safety: when a temperature reaches MAX_TEMP_C (default 80) the benchmark is stopped at once.
#
# Files (in /tmp, i.e. RAM, not on the SD card; fetch them with scp):
#   $SAVERBENCH_CSV      the benchmark's result, one row per step     (default /tmp/saverbench.csv)
#   $SAVERBENCH_MONITOR  the samples, one row per second               (default /tmp/saverbench-monitor.csv)
# At the end a summary per step (load, clock, temperature) is printed.
#
# The /proc and /sys paths can be pointed elsewhere for a test on another machine (PROC_STAT, PROC_LOADAVG,
# PROC_MEMINFO, CPUFREQ_FILE, TEMP_FILES).

DIR=$(cd "$(dirname "$0")" && pwd)
BENCH=${SAVERBENCH_BIN:-$DIR/saverbench}
OUT=${SAVERBENCH_CSV:-/tmp/saverbench.csv}
MON=${SAVERBENCH_MONITOR:-/tmp/saverbench-monitor.csv}
MAX_TEMP_C=${MAX_TEMP_C:-80}
PRE=${SAVERBENCH_PRE:-3}
POST=${SAVERBENCH_POST:-5}
PROC_STAT=${PROC_STAT:-/proc/stat}
PROC_LOADAVG=${PROC_LOADAVG:-/proc/loadavg}
PROC_MEMINFO=${PROC_MEMINFO:-/proc/meminfo}
CPUFREQ_FILE=${CPUFREQ_FILE:-/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq}

# the temperature files that exist
if [ -n "${TEMP_FILES+x}" ]; then
    SENSORS=$TEMP_FILES
else
    SENSORS=
    for f in /sys/class/thermal/thermal_zone*/temp /sys/class/hwmon/hwmon*/temp*_input; do
        [ -r "$f" ] && SENSORS="$SENSORS $f"
    done
fi

# the GUI's own process: the loader started from /media/fat/mister-pat (not this script, not saverbench)
gui_pids() {
    ps -o pid,args 2>/dev/null | grep '[m]ister-pat/mister-gui' | grep -v saverbench | awk '{print $1}'
}

PIDS=$(gui_pids)
BPID=
resume() {
    for p in $PIDS; do kill -CONT "$p" 2>/dev/null; done
}
finish() {
    [ -n "$BPID" ] && kill -TERM "$BPID" 2>/dev/null
    resume
}
trap finish EXIT INT TERM HUP

# --- the sampler ---------------------------------------------------------------------------------------------
# Counters of the last sample, per CPU name (cpu = all, cpu0, cpu1), for the load between two samples.
prev_total_cpu=0; prev_idle_cpu=0; prev_total_cpu0=0; prev_idle_cpu0=0; prev_total_cpu1=0; prev_idle_cpu1=0
PCT_cpu=0; PCT_cpu0=0; PCT_cpu1=0
HOT=0

pct_of() {   # $1 = cpu name, $2 = total, $3 = idle: sets PCT_<name> from the change since the last call
    eval "pt=\$prev_total_$1; pi=\$prev_idle_$1"
    dt=$(($2 - pt)); di=$(($3 - pi))
    if [ "$dt" -gt 0 ]; then eval "PCT_$1=$(( (100 * (dt - di)) / dt ))"; fi
    eval "prev_total_$1=$2; prev_idle_$1=$3"
}

sample() {
    # (the read variables have names of their own: at the end of a file read empties them, which would
    # also empty a loop counter of the same name in the caller)
    while read -r c_name c_u c_n c_s c_i c_w c_q c_sq c_st c_rest; do
        case "$c_name" in
            cpu|cpu0|cpu1)
                pct_of "$c_name" $((c_u + c_n + c_s + c_i + c_w + c_q + c_sq + c_st)) $((c_i + c_w))
                ;;
        esac
    done < "$PROC_STAT"
    load1=; read -r load1 l_rest < "$PROC_LOADAVG" 2>/dev/null
    mhz=
    if [ -r "$CPUFREQ_FILE" ]; then read -r f_khz < "$CPUFREQ_FILE"; mhz=$((f_khz / 1000)); fi
    memmb=
    while read -r m_key m_val m_unit; do
        if [ "$m_key" = "MemAvailable:" ]; then memmb=$((m_val / 1024)); break; fi
    done < "$PROC_MEMINFO"
    # the highest temperature of all sensors, in tenths of a degree (the kernel's unit is a thousandth)
    tmax=
    for f in $SENSORS; do
        read -r t_raw < "$f" 2>/dev/null || continue
        case "$t_raw" in ''|*[!0-9-]*) continue;; esac
        t_tenth=$((t_raw / 100))
        if [ -z "$tmax" ] || [ "$t_tenth" -gt "$tmax" ]; then tmax=$t_tenth; fi
    done
    tshow=
    if [ -n "$tmax" ]; then
        tshow="$((tmax / 10)).$((tmax % 10))"
        if [ "$tmax" -ge $((MAX_TEMP_C * 10)) ]; then HOT=1; fi
    fi
    echo "$(date +%s),$PCT_cpu,$PCT_cpu0,$PCT_cpu1,$load1,$mhz,$tshow,$memmb" >> "$MON"
}

# --- start ----------------------------------------------------------------------------------------------------
if [ ! -x "$BENCH" ]; then echo "cannot find $BENCH" >&2; exit 1; fi

if [ -z "$PIDS" ]; then
    echo "note: no running GUI found; measuring anyway" >&2
else
    for p in $PIDS; do kill -STOP "$p"; done
    echo "GUI paused (pid $PIDS), it continues when this ends"
fi
if [ -n "$SENSORS" ]; then echo "temperature sensors:$SENSORS (stop at ${MAX_TEMP_C} C)"
else echo "temperature: no sensor found in /sys/class/thermal or /sys/class/hwmon; load and clock are recorded"; fi

echo "epoch,cpu_pct,cpu0_pct,cpu1_pct,load1,mhz,temp_c,mem_avail_mb" > "$MON"
sample   # the first call only sets the counters
k=0
while [ "$k" -lt "$PRE" ]; do sleep 1; sample; k=$((k + 1)); done

"$BENCH" --csv "$OUT" "$@" &
BPID=$!
while kill -0 "$BPID" 2>/dev/null; do
    sleep 1
    sample
    if [ "$HOT" -eq 1 ]; then
        echo "temperature reached ${MAX_TEMP_C} C: stopping the benchmark" >&2
        kill -TERM "$BPID" 2>/dev/null
        HOT=2
    fi
done
wait "$BPID"
status=$?
BPID=

k=0
while [ "$k" -lt "$POST" ]; do sleep 1; sample; k=$((k + 1)); done

# --- summary per step: the monitor's rows whose second lies inside the step -----------------------------------
if [ -s "$OUT" ]; then
    echo
    echo "device during each step (monitor samples, 1 per second)"
    printf '%-6s %8s %8s %8s %8s %8s %8s %8s\n' step samples cpu% cpu0% cpu1% mhz temp-max temp-end
    awk -F, '
        NR == FNR { if (FNR > 1) { n = FNR - 1; ws[n] = $(NF - 1); we[n] = $NF } next }
        FNR == 1 { next }
        {
            for (i = 1; i <= n; i++)
                if ($1 >= int(ws[i]) && $1 <= int(we[i]) + 1) {
                    c[i]++; a[i] += $2; b[i] += $3; d[i] += $4
                    if ($6 != "") { m[i] += $6; mc[i]++ }
                    if ($7 != "") { if ($7 + 0 > t[i] + 0) t[i] = $7; last[i] = $7; tc[i]++ }
                }
        }
        END {
            for (i = 1; i <= n; i++) {
                if (c[i] == 0) { printf "%-6d %8d %8s\n", i, 0, "(step shorter than a second)"; continue }
                printf "%-6d %8d %8.0f %8.0f %8.0f %8s %8s %8s\n", i, c[i], a[i] / c[i], b[i] / c[i], d[i] / c[i],
                       mc[i] ? sprintf("%.0f", m[i] / mc[i]) : "-", tc[i] ? t[i] : "-", tc[i] ? last[i] : "-"
            }
        }' "$OUT" "$MON"
    echo "before the run: $(sed -n 3p "$MON" | cut -d, -f2,7 | sed 's/,/% cpu, temp /')   after: $(tail -n 1 "$MON" | cut -d, -f2,7 | sed 's/,/% cpu, temp /')"
fi
echo "csv: $OUT"
echo "monitor: $MON"
exit $status
