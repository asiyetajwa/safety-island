#!/usr/bin/env python3
"""Reads a tracelogger kernel trace as printed by QNX's traceprinter and reports, from the kernel's own events, how the
safety loop was scheduled while the CPU hog ran: for every thread of island-safety, the time from READY to RUNNING
(how long it waited for a CPU) and which processes held the CPUs. Nothing here is measured by our own code.

  harness/kev_sched.py TRACEPRINTER_TXT [OUT_JSON]
"""
import json, re, sys, collections
src = sys.argv[1]
ev = re.compile(r"t:0x([0-9a-f]+) CPU:(\d+) THREAD\s+:(TH\w+)\s+pid:(\d+) tid:(\d+)")
hz = None; names = {}; last_pid = None
lines = open(src, errors="replace").read().splitlines()
for i, l in enumerate(lines):
    if "TRACE_CYCLES_PER_SEC::" in l: hz = int(l.split("::")[1])
    m = re.match(r"\s+pid:(\d+)$", l)
    if m: last_pid = int(m.group(1)); continue
    m = re.match(r"\s+name:(.*)$", l)
    # a process's name follows its pid line directly; a thread's name follows its tid line and is not a process name
    if m and last_pid is not None: names[last_pid] = m.group(1).rsplit("/", 1)[-1]
    last_pid = None
safety = {p for p, n in names.items() if n == "island-safety"}
ready = {}; waits = []; running = collections.Counter(); cur = {}; t0 = t1 = None
for l in lines:
    m = ev.search(l)
    if not m: continue
    t = int(m.group(1), 16); cpu = int(m.group(2)); st = m.group(3); pid = int(m.group(4)); tid = int(m.group(5))
    t0 = t if t0 is None else t0; t1 = t
    if cpu in cur:
        p, since = cur[cpu]
        if st == "THRUNNING": running[p] += t - since; cur.pop(cpu)
    if st == "THRUNNING": cur[cpu] = (pid, t)
    if pid in safety:
        if st == "THREADY": ready[tid] = t
        elif st == "THRUNNING" and tid in ready: waits.append((t - ready.pop(tid)) * 1e6 / hz)
waits.sort()
total = sum(running.values()) or 1
share = sorted(((names.get(p, str(p)), round(100 * c / total, 1)) for p, c in running.items()), key=lambda x: -x[1])
q = lambda f: round(waits[min(len(waits) - 1, int(f * len(waits)))], 1) if waits else None
out = {"source": "tracelogger + traceprinter (QNX 8.0)", "seconds": round((t1 - t0) / hz, 3) if hz and t0 else None,
       "safety_wakeups": len(waits), "ready_to_running_us": {"p50": q(.5), "p99": q(.99), "max": round(waits[-1], 1) if waits else None},
       "cpu_share_percent": share[:6]}
print(json.dumps(out, indent=1))
if len(sys.argv) > 2: json.dump(out, open(sys.argv[2], "w"))
