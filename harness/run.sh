#!/bin/sh
# Runs the fault suite on the target (QNX 8.0 or Linux), identically, and writes one JSON line per scenario.
#   harness/run.sh BIN_DIR OUT_FILE [SECONDS] [RICH_MODE]
# RICH_MODE picks how the rich side is budgeted on Linux (fifo | deadline | other); QNX always uses SCHED_SPORADIC.
# Every scenario restarts the safety loop, so each line counts only its own ticks.
B=$1; OUT=$2; SECS=${3:-30}; MODE=${4:-fifo}
NCPU=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
SYS=$(uname -s)
# The rich side runs below the safety loop (priority 50 against the loop's 60) inside a CPU budget of 2 ms per
# 10 ms: SCHED_SPORADIC on QNX (falls to priority 5 when the budget is spent); on Linux the same priority under
# SCHED_FIFO, the same budget under SCHED_DEADLINE, or an ordinary SCHED_OTHER process.
BUDGET="$B/island-budget -m $MODE -h 50 -l 5 -b 2000 -P 10000 --"
SAFETY_PRIO=60
: > "$OUT"

start_safety() {
  "$B/island-safety" -p $SAFETY_PRIO 2>>"$OUT.log" &
  SAFETY=$!
  sleep 1
}
stop_all() {
  for p in $FAULT $WD $SAFETY; do kill -9 "$p" 2>/dev/null; done
  # the watchdog's children outlive it: clear every island process before the next scenario
  for n in island-watchdog island-budget island-rich island-fault island-safety; do
    if command -v slay >/dev/null 2>&1; then slay -f -Q -s KILL $n 2>/dev/null; else killall -9 $n 2>/dev/null; fi
  done
  sleep 1
  FAULT=; WD=; SAFETY=
}
measure() { # name description
  # a 10 Hz trace of the loop's timing for the dashboard and the film: every line is a real sample
  "$B/island-stat" -i 100 > "$OUT.$1.trace" 2>/dev/null & TRACE=$!
  sleep "$SECS"
  kill $TRACE 2>/dev/null
  line=$("$B/island-stat")
  restarts=$(grep -c '"event":"start"' "$OUT.wd" 2>/dev/null || echo 0)
  echo "{\"system\":\"$SYS\",\"rich_mode\":\"$MODE\",\"scenario\":\"$1\",\"seconds\":$SECS,\"rich_restarts\":$restarts,\"stat\":$line}" >> "$OUT"
  echo "$1: $line" | cut -c1-200
}

echo "harness: $SYS, $NCPU cpus, $SECS s per scenario, rich mode $MODE"
for SC in idle hog hog_normal flood hang crash_loop; do
  : > "$OUT.wd"
  echo "scenario $SC start"
  start_safety
  case $SC in
    idle)       $B/island-watchdog -t 500 -p 55 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$! ;;
    hog)        $B/island-watchdog -t 500 -p 55 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$!
                $BUDGET $B/island-fault hog -t $NCPU -s $((SECS + 5)) & FAULT=$! ;;
    hog_normal) $B/island-watchdog -t 500 -p 55 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$!
                $B/island-fault hog -t $((NCPU * 2)) -s $((SECS + 5)) & FAULT=$! ;;
    flood)      $B/island-watchdog -t 500 -p 55 -- $BUDGET $B/island-rich > "$OUT.wd" & WD=$!
                $BUDGET $B/island-fault flood -m 256 -s $((SECS + 5)) & FAULT=$! ;;
    hang)       $B/island-watchdog -t 500 -p 55 -- $BUDGET $B/island-fault hang -s 3600 > "$OUT.wd" & WD=$! ;;
    crash_loop) $B/island-watchdog -t 500 -p 55 -- $BUDGET $B/island-fault crash > "$OUT.wd" & WD=$! ;;
  esac
  measure $SC
  stop_all
done
