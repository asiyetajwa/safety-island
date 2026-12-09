#!/usr/bin/env bash
# Runs the whole fault suite on one Linux host with KVM, the way each CI runner does: the QNX 8.0 guest first, then
# the Linux guest in its three modes, each guest with one vCPU on a CPU of its own and the same KVM halt polling.
#   source ~/qnx800/qnxsdp-env.sh && scripts/run-suite.sh [OUT_DIR=results/local] [SECONDS=30]
# Needs: QNX SDP 8.0 (qcc, mkqnximage), qemu-system-x86, busybox-static, cpio, sudo; a host with at least 2 CPUs.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT=$(realpath -m "${1:-results/local}"); SECS=${2:-30}; SMP=1; MEM=1G
export QEMU_PIN=${QEMU_PIN:-1}
# the same host for both guests: KVM halt polling of one tick period, and this shell (and its children) off CPU 1
for kv in halt_poll_ns=1000000 halt_poll_ns_grow_start=1000000 halt_poll_ns_shrink=0; do
  echo ${kv#*=} | sudo tee /sys/module/kvm/parameters/${kv%%=*} >/dev/null || true; done
taskset -pc 0 $$ >/dev/null
W=$(mktemp -d); mkdir -p "$OUT"

make qnx
mkdir -p $W/extra/harness $W/extra/bin $W/extra/lib && cp harness/run.sh $W/extra/harness/
# QNX's own supervision and diagnostics go onto the target: QPLMS, tracelogger, traceprinter, hogs, on (runs the harness at priority 20)
for t in usr/sbin/plms usr/sbin/plmsctrl usr/sbin/tracelogger usr/bin/traceprinter usr/bin/hogs bin/on; do cp $QNX_TARGET/x86_64/$t $W/extra/bin/; done
for b in $W/extra/bin/*; do ntox86_64-readelf -d $b | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p'; done | sort -u | while read -r l; do
  case $l in libc.so*) continue ;; esac
  f=$(find $QNX_TARGET/x86_64/lib $QNX_TARGET/x86_64/usr/lib -name "$l" ! -name '*.sym' | head -1); [ -n "$f" ] && cp -L "$f" $W/extra/lib/
done
GUEST_EXTRA=$W/extra scripts/qnx-guest.sh "$PWD/build/qnx" "sh /tmp/opt/harness/run.sh /tmp/opt/bin /tmp/out/qnx.jsonl $SECS" "$OUT" $SMP $MEM

mkdir -p build/linux-static $W/extra-linux/harness && cp harness/run.sh $W/extra-linux/harness/
for b in safety rich fault stat watchdog budget; do gcc -O2 -static -std=gnu11 -o build/linux-static/island-$b src/$b.c -lpthread -lm -lrt; done
for mode in fifo deadline other; do
  GUEST_EXTRA=$W/extra-linux scripts/linux-guest.sh build/linux-static "sh /opt/harness/run.sh /opt/bin /out/linux-$mode.jsonl $SECS $mode" "$OUT" $SMP $MEM
done
echo "Results in $OUT. Next: python3 harness/collect.py \"my run\" $OUT"
