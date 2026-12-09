#!/usr/bin/env bash
# Builds a QNX 8.0 QEMU image with mkqnximage, boots it under QEMU/KVM (same vCPUs and memory as the Linux guest),
# copies a project's binaries in over SSH, runs its harness and copies /out back.
# Usage: qnx-guest.sh BIN_DIR HARNESS_CMD OUT_DIR [SMP] [MEM]    (needs: source ~/qnx800/qnxsdp-env.sh)
set -euo pipefail
BIN=$1; CMD=$2; OUT=$3; SMP=${4:-2}; MEM=${5:-1G}
LOGS=~/qnxvm; VM=~/qnxvm/img; rm -rf $VM; mkdir -p $VM $LOGS; cd $VM
[ -f ~/.ssh/id_ed25519 ] || ssh-keygen -q -t ed25519 -N '' -f ~/.ssh/id_ed25519
mkqnximage --type=qemu --arch=x86_64 --hostname=island ${MKQNX_EXTRA:-} --ssh-ident=$HOME/.ssh/id_ed25519.pub --build > $LOGS/mk.log 2>&1 || { tail -40 $LOGS/mk.log; exit 1; }
ls -l output
DISK=output/disk-qemu.vmdk; cat output/options | grep -iE "qemu|net|disk|smp" | head -20 || true
echo "host cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2)"
SSH="ssh -p 2222 -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -o ConnectTimeout=5 -o LogLevel=ERROR root@127.0.0.1"
# Boot; a QNX kernel that crashes during boot ("Too early for per-cpu data", seen on Xeon 8573C hosts) gets three
# more tries: without AMX and 5-level paging, as a Skylake server, and with QEMU's generic CPU model
for CPU in host host,-amx-tile,-amx-int8,-amx-bf16,-la57 Skylake-Server-v4 max; do
  rm -f $LOGS/console.log
  ${QEMU_PIN:+taskset -c $QEMU_PIN} qemu-system-x86_64 -machine pc,accel=kvm -cpu $CPU -smp "$SMP" -m "$MEM" ${QEMU_EXTRA:-} \
    -drive file=$DISK,if=ide,snapshot=on -kernel output/ifs.bin \
    -netdev user,id=n0,hostfwd=tcp:127.0.0.1:2222-:22 -device virtio-net-pci,netdev=n0 \
    -object rng-random,filename=/dev/urandom,id=rng0 -device virtio-rng-pci,rng=rng0 \
    -display none -serial file:$LOGS/console.log &
  QPID=$!
  for i in $(seq 1 90); do $SSH true 2>/dev/null && break; kill -0 $QPID 2>/dev/null || break; grep -q "Shutdown\|Too early" $LOGS/console.log 2>/dev/null && break; sleep 2; done
  $SSH true 2>/dev/null && { echo "booted with -cpu $CPU"; break; }
  echo "boot failed with -cpu $CPU:"; tail -5 $LOGS/console.log; kill $QPID 2>/dev/null; wait $QPID 2>/dev/null; cp $LOGS/console.log $LOGS/console-failed-$CPU.log
done
$SSH 'uname -a; pidin info | head -5; df -k /tmp' || { tail -50 $LOGS/console.log; kill $QPID; exit 1; }
tar -C "$BIN" -cf - . | $SSH 'rm -rf /tmp/opt && mkdir -p /tmp/opt/bin /tmp/out && cd /tmp/opt/bin && tar -xf -'
[ -d "${GUEST_EXTRA:-/nonexistent}" ] && tar -C "$GUEST_EXTRA" -cf - . | $SSH 'cd /tmp/opt && tar -xf -'
$SSH "cd /tmp/opt && PATH=/tmp/opt/bin:\$PATH && export OUTDIR=/tmp/out && $CMD" 2>&1 | tail -40 || echo "harness exited non-zero"
mkdir -p "$OUT"; $SSH 'cd /tmp/out && tar -cf - .' | tar -C "$OUT" -xf -
kill $QPID || true
ls -l "$OUT"
