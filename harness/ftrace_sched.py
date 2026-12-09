#!/usr/bin/env python3
"""Reads an ftrace of sched_wakeup and sched_switch recorded on the Linux target and reports, from the kernel's own
events, how the safety loop was scheduled while the CPU hog ran: for every thread of island-safety, the time from
the wakeup (the thread made runnable) to the switch onto a CPU, and which processes held the CPUs. The Linux
counterpart of kev_sched.py, with the same output, so the two kernels are compared on the same figure.

  harness/ftrace_sched.py FTRACE_TXT
"""
import collections, json, re, sys

NAME = "island-safety"
head = re.compile(r"\[(\d+)\]\s+\S+\s+([\d.]+):\s+(sched_wakeup|sched_switch):\s+(.*)$")
kv = lambda s: dict(re.findall(r"(\w+)=(\S+)", s))
ready = {}; waits = []; running = collections.Counter(); cur = {}; t0 = t1 = None
for l in open(sys.argv[1], errors="replace"):
    m = head.search(l)
    if not m: continue
    cpu = int(m.group(1)); t = float(m.group(2)); ev = m.group(3); a = kv(m.group(4))
    t0 = t if t0 is None else t0; t1 = t
    if ev == "sched_wakeup":
        if a.get("comm") == NAME: ready[a["pid"]] = t
        continue
    left, _, right = m.group(4).partition("==>")
    p, n = kv(left), kv(right)
    if cpu in cur:
        name, since = cur.pop(cpu); running[name] += t - since
    nxt = n.get("next_comm", "?")
    cur[cpu] = ("idle" if n.get("next_pid") == "0" else nxt, t)
    if nxt == NAME and n.get("next_pid") in ready:
        waits.append((t - ready.pop(n["next_pid"])) * 1e6)
waits.sort()
total = sum(running.values()) or 1
share = sorted(((k, round(100 * v / total, 1)) for k, v in running.items()), key=lambda x: -x[1])
q = lambda f: round(waits[min(len(waits) - 1, int(f * len(waits)))], 1) if waits else None
print(json.dumps({"source": "ftrace sched_wakeup and sched_switch (Linux)", "seconds": round(t1 - t0, 3) if t0 is not None else None,
                  "safety_wakeups": len(waits), "ready_to_running_us": {"p50": q(.5), "p99": q(.99), "max": round(waits[-1], 1) if waits else None},
                  "cpu_share_percent": share[:6]}, indent=1))
