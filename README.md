# Safety Island

A 1 kHz safety loop that keeps its deadline while the software beside it fails, built on QNX 8.0 with QNX's own tools. Built for the QNX Global Hackathon (Robotics & Medical).

**Across six faults on three runners, the safety loop on QNX 8.0 missed no tick.** The same code on Linux, given the same job, missed ticks under five of them.

## Why We Built It

We build software that sits next to safety-critical code, and we kept running into the same problem: the safety loop has a hard deadline, and right beside it runs a rich side (the user interface, telemetry, logging) that is ordinary code and will one day hang, crash, spin or eat memory. The rich side often needs real-time priority to feel responsive, and the moment you give it that, it can steal the CPU from the loop that must never be late.

So we built Safety Island: an infusion-pump dosing loop at 1 kHz, a rich side that is allowed real-time priority but only inside a budget, a supervised boundary between the two, and a fault suite that attacks the rich side while we measure every tick. Then we ran the identical code and faults on Linux, to see what the operating system itself contributes.

## How It Works on QNX 8.0

| Part | What it is | QNX feature |
|---|---|---|
| `island-safety` | The dosing loop: every millisecond, read the flow sensor, run the controller, command the motor, record the timing | SCHED_FIFO at priority 60, memory locked; the tick is a timer pulse (`timer_create` with `SIGEV_PULSE`) received with `MsgReceivePulse` |
| `/dev/island` | The only way into the safety side. `cat /dev/island` reads the live status; the rich side sends rate requests with `MsgSend` | A resource manager (`resmgr_attach`); its server thread runs at each sender's priority |
| `island-budget` | Starts the rich side inside a CPU budget | SCHED_SPORADIC: priority 50 for 2 ms of every 10 ms, then ordinary priority 10 until the budget is replenished |
| `island-rich` | The pump's user interface: a rate request across the boundary every 100 ms, and a heartbeat | Beats to QPLMS with `fsp_plms_WatchdogHeartbeat` |
| Supervisor | Restarts the rich side when it dies or stops beating (two missed 200 ms intervals) | QPLMS (`plms`, `plmsctrl`) |
| `island-fault` | The faults, injected on purpose | |
| Diagnostics | CPU per process during the hog, a kernel trace of every scheduling event, the supervisor's log | `hogs`, `tracelogger` and `traceprinter`, `slog2info` |

The faults, each 30 seconds with the safety loop running:

| Fault | What happens |
|---|---|
| Idle | The rich side works normally |
| CPU Hog (Rich Side) | Inside the rich side's budget, a thread per CPU spins forever |
| CPU Hog (Normal Priority) | Outside any budget, two threads per CPU spin at ordinary priority |
| Memory Flood | Inside the budget, the rich side allocates 256 MB and keeps touching it |
| Rich Side Hang | The rich side stops answering its heartbeat; the supervisor kills and restarts it |
| Crash Loop | The rich side crashes with SIGSEGV as soon as it starts, over and over |

## Results

Every number comes from `results/raw/`, produced by `harness/run.sh` on the targets and turned into `results/RESULTS.md` and the dashboard by `harness/collect.py`. Each figure is the median of three GitHub runners. On each runner, QNX 8.0 and Linux ran one after the other as QEMU/KVM guests with one vCPU on a CPU of its own and 1 GB of memory.

Ticks that missed their 1 ms deadline, out of about 31,000 per fault:

| Fault | QNX 8.0 | Linux, FIFO | Linux, DEADLINE | Linux, OTHER |
|---|---|---|---|---|
| Idle | **0** (worst 304 µs) | 0 (716 µs) | 0 (824 µs) | 0 (274 µs) |
| CPU Hog (Rich Side) | **0** (150 µs) | 2 (1,052 µs) | 4 (1,666 µs) | 0 (417 µs) |
| CPU Hog (Normal Priority) | **0** (185 µs) | 12 (11,993 µs) | 0 (928 µs) | 0 (310 µs) |
| Memory Flood | **0** (264 µs) | 0 (993 µs) | 5,570 (2,015 µs) | 0 (434 µs) |
| Rich Side Hang | **0** (408 µs) | 7 (1,083 µs) | 27 (1,763 µs) | 0 (647 µs) |
| Crash Loop | **0** (286 µs) | 2 (1,016 µs) | 28 (1,813 µs) | 0 (553 µs) |

QNX 8.0 missed no tick on any of the three runners, in any fault: 18 runs of 30 seconds, every one at zero.

The scheduler itself, from each kernel's own trace while the CPU hog ran (QNX's `tracelogger`, Linux's `ftrace`): the time from the safety loop being made ready to it running on the CPU.

| | Median | p99 | Worst |
|---|---|---|---|
| QNX 8.0 | 3.9 µs | 5.8 µs | 21.4 µs |
| Linux, FIFO | 5 µs | 8 µs | 124 µs |
| Linux, DEADLINE | 9 µs | 14 µs | 34 µs |
| Linux, OTHER | 6 µs | 12 µs | 757 µs |

What we read from it:

- **QNX bounds the rich side without starving it.** With SCHED_SPORADIC, the rich side gets real-time priority for 2 ms of every 10 ms. When its hog spun, the safety loop never missed, and the rich side itself kept serving its requests (290 in the 30 s). On Linux with SCHED_FIFO, the same hog starved the rich side (1 request) and still cost the safety loop ticks.
- **Linux's own budget scheduler is the closest match, and it struggles under memory pressure.** SCHED_DEADLINE gives the rich side a 2 ms per 10 ms reservation like ours. Under the memory flood the safety loop missed 5,570 ticks.
- **Linux holds when the rich side gets no real-time priority at all.** With SCHED_OTHER, the rich side never competes with the safety loop, and Linux missed none. That is a valid design, but it is the one where the user interface cannot have real-time priority.
- **QNX's scheduler answers faster.** From ready to running, QNX's p99 was 5.8 µs and its worst case 21.4 µs, against 8 µs and 124 µs for Linux's FIFO policy.

## QNX and Linux, Like for Like

Linux has no SCHED_SPORADIC, so the Linux runs use the closest equivalent for the rich side, set by `island-budget -m`:

- **FIFO:** SCHED_FIFO at priority 50 with the kernel's default real-time throttling (the plain POSIX policy).
- **DEADLINE:** SCHED_DEADLINE with a 2 ms runtime per 10 ms period, Linux's own budget scheduler.
- **OTHER:** SCHED_OTHER, an ordinary process with no real-time priority.

The safety loop runs at SCHED_FIFO with memory locked on both systems (priority 60 on both, above the rich side). On Linux the boundary is a Unix socket and the supervisor is `island-watchdog`, our own restart-on-heartbeat watchdog. The fault code, the timing code and the harness are identical.

## What We Disclose

- **Virtual machines, not hardware.** Both systems ran as QEMU/KVM guests on GitHub-hosted runners, themselves virtual machines on a cloud host. Absolute times include that host. The comparison is fair because both guests had the same vCPU, memory, CPU placement and KVM settings, one after the other on the same runner.
- **How we got clean numbers.** Our first runs gave each guest two vCPUs on a two-CPU runner, and every system missed ticks even at idle. The guest was competing with the runner itself. We now pin QEMU to one CPU and move everything else on the runner to the other. We also turn on KVM's halt polling (1 ms, the same for both guests), so the cloud host never takes away an idle vCPU's CPU. Without it, an idle guest woke 1 to 4 ms late now and then, and QNX missed 8 to 19 ticks at idle. The settings are in `scripts/run-suite.sh`.
- **One vCPU.** The safety loop and the faults share one CPU, so the scheduler has to choose every millisecond. That is the hard case.
- **Our watchdog on Linux.** Linux has no QPLMS, so the Linux runs use `island-watchdog`. It declares a hang after 500 ms without a heartbeat, where QPLMS waits for two missed 200 ms intervals, which changes how many restarts the hang and crash loop produce, not the safety loop's timing.
- **Neither Adaptive Partitioning nor HAM.** QNX 8.0 discontinued Adaptive Partitioning and deprecates HAM, so Safety Island uses neither. Isolation comes from SCHED_SPORADIC, priorities, message passing and QPLMS.

## Run It Yourself

You need QNX SDP 8.0 (a free non-commercial licence from myQNX), a Linux host with KVM and at least two CPUs, `qemu-system-x86`, `busybox-static` and `cpio`.

```sh
source ~/qnx800/qnxsdp-env.sh
make qnx                       # qcc build for QNX 8.0 x86_64, into build/qnx
make                           # the Linux build
scripts/run-suite.sh results/local 30
python3 harness/collect.py "my run" results/local
open dashboard/index.html
```

`scripts/run-suite.sh` builds a QNX 8.0 image with `mkqnximage`, boots it, copies Safety Island and QNX's own tools in (QPLMS, `tracelogger`, `traceprinter`, `hogs`), runs the fault suite, then does the same in a Linux guest in each of its three modes.

## Made Possible By QNX

QNX SDP 8.0 and `qcc` build every binary, and `mkqnximage` builds the target. The safety loop is QNX native: a timer pulse on its own channel, `MsgReceivePulse`, and a resource manager as its only door. SCHED_SPORADIC keeps the rich side inside its budget, QPLMS supervises it, and `tracelogger`, `traceprinter`, `hogs` and `slog2info` let us see exactly what the system did. Thanks to the QNX team for the free SDP licence and the documentation that made this possible.

## Licence

MIT (`LICENSE`).
