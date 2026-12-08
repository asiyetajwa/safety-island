#!/bin/sh
# Runs the fault suite on the target (QNX 8.0 or Linux), identically, and writes one JSON line per scenario.
#   harness/run.sh BIN_DIR OUT_FILE [SECONDS] [RICH_MODE]
# RICH_MODE picks how the rich side is budgeted on Linux (fifo | deadline | other); QNX always uses SCHED_SPORADIC.
# Every scenario restarts the safety loop, so each line counts only its own ticks.
B=$1; OUT=$2; SECS=${3:-30}; MODE=${4:-fifo}
NCPU=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
SYS=$(uname -s)
# The rich side's budget: priority 70 (above the loop's 60 on QNX) with 200 us of CPU per 1 ms on QNX; the same
# numbers go to SCHED_DEADLINE on Linux, and priority 70 under SCHED_FIFO (above the loop's 60) for the fifo mode.
BUDGET="$B/island-budget -m $MODE -h 70 -l 5 -b 200 -P 1000 --"
SAFETY_PRIO=60
: > "$OUT"

start_safety() {
  "$B/island-safety" -p $SAFETY_PRIO 2>>"$OUT.log" &
  SAFETY=$!
  sleep 1
}
stop_all() {
  for p in $FAULT $WD $SAFETY; do kill -9 "$p" 2>/dev/null; done
  wait 2>/dev/null
  FAULT=; WD=; SAFETY=
}
measure() { # name description
  sleep "$SECS"
  line=$("$B/island-stat")
  restarts=$(grep -c '"event":"start"' "$OUT.wd" 2>/dev/null || echo 0)
  echo "{\"system\":\"$SYS\",\"rich_mode\":\"$MODE\",\"scenario\":\"$1\",\"seconds\":$SECS,\"rich_restarts\":$restarts,\"stat\":$line}" >> "$OUT"
  echo "$1: $line" | cut -c1-200
}

for SC in idle hog hog_normal flood hang crash_loop; do
  : > "$OUT.wd"
  start_safety
  case $SC in
    idle)       $B/island-watchdog -t 500 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$! ;;
    hog)        $B/island-watchdog -t 500 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$!
                $BUDGET $B/island-fault hog -t $NCPU -s $((SECS + 5)) & FAULT=$! ;;
    hog_normal) $B/island-watchdog -t 500 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$!
                $B/island-fault hog -t $((NCPU * 2)) -s $((SECS + 5)) & FAULT=$! ;;
    flood)      $B/island-watchdog -t 500 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$!
                $BUDGET $B/island-fault flood -m 256 -s $((SECS + 5)) & FAULT=$! ;;
    hang)       $B/island-watchdog -t 500 -- $BUDGET $B/island-fault hang -s 3600 > "$OUT.wd" & WD=$! ;;
    crash_loop) $B/island-watchdog -t 500 -- $BUDGET $B/island-fault crash > "$OUT.wd" & WD=$! ;;
  esac
  measure $SC
  stop_all
done
