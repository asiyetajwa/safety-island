#!/usr/bin/env python3
"""Collects fault-suite results into dashboard/data.js and results/RESULTS.md. Every number comes from the files.

  harness/collect.py RUN_LABEL RUNNER_DIR [RUNNER_DIR ...]

Each RUNNER_DIR holds one runner's outputs: qnx.jsonl and linux-<mode>.jsonl as harness/run.sh wrote them, with
their 10 Hz traces beside them as <jsonl>.<scenario>.trace. With several runners, every figure is the median across
them, and the per-runner values are kept; the timing-margin trace shown is the median runner's.
"""
import gzip, shutil, tempfile

def half_up(x):
    """Rounds .5 up, as the dashboard does, so RESULTS.md and the dashboard print the same figure."""
    return int(x + 0.5)
import json, os, statistics, subprocess, sys

label, dirs = sys.argv[1], sys.argv[2:]
HERE = os.path.dirname(os.path.abspath(__file__))
ORDER = ["idle", "hog", "hog_normal", "flood", "hang", "crash_loop"]
NAMES = {"idle": "Idle", "hog": "CPU Hog (Rich Side)", "hog_normal": "CPU Hog (Normal Priority)", "flood": "Memory Flood",
         "hang": "Rich Side Hang", "crash_loop": "Crash Loop"}

def runs(path):
    out = {}
    # Runs before harness/run.sh's restart-count fix (Dec 9) could split a line after "rich_restarts":0 when the
    # rich side never started; such a line is rejoined with the next ("0\n0" was the single count 0).
    text = open(path).read().replace('"rich_restarts":0\n0,', '"rich_restarts":0,')
    for line in text.splitlines():
        d = json.loads(line)
        s = d["stat"]
        # The loop counts every tick it skipped as a miss itself. Ticks it never recorded at all only matter if the
        # loop stopped: the stat sample and the loop's counter are read a few ticks apart, so a gap of up to 5 ticks
        # (5 ms at 1 kHz) is sampling skew, seen on both systems at idle; anything larger counts as missed.
        gap = s["expected_ticks"] - s["ticks"] - s["overruns"]
        lost = gap if gap > 5 else 0
        trace = []
        tp = f"{path}.{d['scenario']}.trace"
        if os.path.exists(tp):
            for l in open(tp):
                try:
                    t = json.loads(l)
                except ValueError:
                    continue
                if t.get("up"):
                    trace.append([t["t_ms"], t["window_done_us"], t["window_misses"]])
        out[d["scenario"]] = {
            "ticks": s["expected_ticks"], "misses": s["misses"] + lost, "worst_us": s["worst_done_us"],
            "mean_wake_us": s["mean_wake_us"], "restarts": max(0, d["rich_restarts"] - 1), "requests": s["requests"],
            "trace": trace,
        }
    return out

def kernel_trace(f):
    """The ready-to-running figure from the system's own kernel trace taken during the CPU hog."""
    for ext, tool in ((".hog.txt", "kev_sched.py"), (".hog.ftrace", "ftrace_sched.py")):
        # the committed raw traces are gzipped; the tools read a plain file
        for path, opener in ((f + ext, None), (f + ext + ".gz", gzip.open)):
            if not os.path.exists(path):
                continue
            if opener:
                with opener(path, "rb") as src, tempfile.NamedTemporaryFile(suffix=ext, delete=False) as tmp:
                    shutil.copyfileobj(src, tmp)
                path = tmp.name
            out = subprocess.run([sys.executable, os.path.join(HERE, tool), path], capture_output=True, text=True, check=True).stdout
            return json.loads(out)
    return None

per = {}  # system key -> list of (runner, info)
for d in dirs:
    for name in sorted(os.listdir(d)):
        if not name.endswith(".jsonl"):
            continue
        f = os.path.join(d, name)
        first = json.loads(open(f).readline())
        if first["system"] == "QNX":
            first["rich_mode"] = "sporadic"  # island-budget always applies SCHED_SPORADIC on QNX; -m only matters on Linux
        key = "QNX 8.0" if first["system"] == "QNX" else f"Linux ({first['rich_mode']})"
        per.setdefault(key, []).append((os.path.basename(os.path.normpath(d)), {
            "runs": runs(f), "rich_mode": first["rich_mode"], "system": first["system"],
            "supervisor": first.get("supervisor", "island-watchdog"), "kernel_trace": kernel_trace(f)}))

def median_run(items, sc):
    """The scenario's figures as medians across runners; the trace of the runner with the median miss count."""
    rs = [(r, i["runs"][sc]) for r, i in items if sc in i["runs"]]
    if not rs:
        return None
    out = {k: statistics.median(x[k] for _, x in rs) for k in ("ticks", "misses", "worst_us", "mean_wake_us", "restarts", "requests")}
    mid = sorted(rs, key=lambda x: x[1]["misses"])[(len(rs) - 1) // 2]
    out["trace"] = mid[1]["trace"]
    out["each"] = [{"runner": r, "misses": x["misses"], "ticks": x["ticks"], "worst_us": x["worst_us"]} for r, x in rs]
    return out

data = {"label": label, "runners": len(dirs), "scenarios": [{"id": k, "name": NAMES[k]} for k in ORDER], "systems": {}}
for key in sorted(per, key=lambda k: (not k.startswith("QNX"), ["fifo", "deadline", "other"].index(k[7:-1]) if k.startswith("Linux") else 0)):
    items = per[key]
    info = items[0][1]
    sysd = {"rich_mode": info["rich_mode"], "system": info["system"], "supervisor": info["supervisor"],
            "runs": {sc: r for sc in ORDER if (r := median_run(items, sc))}}
    kts = [(r, i["kernel_trace"]) for r, i in items if i["kernel_trace"] and i["kernel_trace"]["safety_wakeups"]]
    if kts:
        q = {k: statistics.median(t["ready_to_running_us"][k] for _, t in kts) for k in ("p50", "p99", "max")}
        mid = sorted(kts, key=lambda x: x[1]["ready_to_running_us"]["p99"])[(len(kts) - 1) // 2][1]
        sysd["kernel_trace"] = {"source": mid["source"], "seconds": round(sum(t["seconds"] for _, t in kts), 1), "runners": len(kts),
                                "safety_wakeups": sum(t["safety_wakeups"] for _, t in kts), "ready_to_running_us": q,
                                "cpu_share_percent": mid["cpu_share_percent"],
                                "each": [{"runner": r, **t["ready_to_running_us"]} for r, t in kts]}
    data["systems"][key] = sysd

os.makedirs(os.path.join(HERE, "..", "dashboard"), exist_ok=True)
with open(os.path.join(HERE, "..", "dashboard", "data.js"), "w") as fh:
    fh.write("window.ISLAND_DATA = " + json.dumps(data, separators=(",", ":")) + ";\n")

rows = ["| Fault | " + " | ".join(f"{k} misses | {k} worst (µs)" for k in data["systems"]) + " |",
        "|---|" + "---|---|" * len(data["systems"])]
for k in ORDER:
    cells = []
    for sysd in data["systems"].values():
        r = sysd["runs"].get(k)
        cells += [f"{half_up(r['misses']):,} of {half_up(r['ticks']):,}", f"{half_up(r['worst_us']):,}"] if r else ["", ""]
    rows.append(f"| {NAMES[k]} | " + " | ".join(cells) + " |")
os.makedirs(os.path.join(HERE, "..", "results"), exist_ok=True)
with open(os.path.join(HERE, "..", "results", "RESULTS.md"), "w") as fh:
    fh.write(f"# Fault Suite Results\n\nRun: {label}. Generated by harness/collect.py from the harness output; nothing is typed by hand. "
             f"{'Each figure is the median of the ' + str(len(dirs)) + ' runners; dashboard/data.js keeps every runner. ' if len(dirs) > 1 else ''}"
             "A tick misses when its 1 ms of work finishes after its deadline or is skipped.\n\n")
    fh.write("\n".join(rows) + "\n")
    kt = [(k, v["kernel_trace"]) for k, v in data["systems"].items() if v.get("kernel_trace")]
    if kt:
        fh.write("\n## The scheduler itself, from each kernel's own trace\n\n"
                 "During the CPU hog, each kernel's own tracer recorded every time the safety loop was made ready and every "
                 "time it was put on a CPU: tracelogger on QNX 8.0, ftrace (sched_wakeup to sched_switch) on Linux. "
                 "The time between the two is the operating system's own scheduling delay: most of the cloud host's noise "
                 "lands before the wakeup (a late timer interrupt) and never shows here, though the host can still stall a "
                 "vCPU in between, on either system. ftrace prints microseconds; tracelogger counts CPU cycles.\n\n"
                 "| System | Trace | Wakeups | p50 (µs) | p99 (µs) | Max (µs) | Who held the CPUs |\n|---|---|---|---|---|---|---|\n")
        for k, t in kt:
            r = t["ready_to_running_us"]
            held = ", ".join(f"{n} {p}%" for n, p in t["cpu_share_percent"][:3])
            fh.write(f"| {k} | {t['source']}, {t['seconds']} s over {t.get('runners', 1)} runner{'s' if t.get('runners', 1) > 1 else ''} | {t['safety_wakeups']:,} | {r['p50']} | {r['p99']} | {r['max']} | {held} |\n")
print("\n".join(rows))
