# Devpost Submission: Safety Island

Category: Robotics & Medical, also entered for Best Use of QNX-Specific Technologies. Every number below comes from `results/RESULTS.md`, produced by `harness/collect.py` from run 48303809400: QNX 8.0 and Linux as QEMU/KVM guests with the same vCPU, memory and host settings, on three GitHub runners.

## Tagline

A 1 kHz infusion-pump loop on QNX 8.0 that missed no tick in 18 runs while the software beside it hogged the CPU, flooded memory, hung and crashed.

## Inspiration

We build software that sits beside safety-critical code, and we kept running into the same worry. The safety loop has a hard deadline. Right beside it runs a rich side (the user interface, telemetry, logging) that is ordinary code and will one day hang, crash or spin. The interface wants real-time priority to feel responsive, and the moment it has that, one bug can take the processor from the loop that keeps a patient safe. We wanted to see what the operating system itself can promise, so we built it on QNX 8.0 and attacked it.

## What It Does

Safety Island runs a simulated infusion pump's dosing loop at 1 kHz beside a faulty rich side, on one vCPU, and measures every tick:

- **The safety loop is QNX native.** It runs at SCHED_FIFO 60 with memory locked, woken by a timer pulse on its own channel (`timer_create` with `SIGEV_PULSE`, `MsgReceivePulse`). Its only door is a resource manager, `/dev/island`, reached by message.
- **The rich side gets real-time priority inside a budget.** SCHED_SPORADIC gives it priority 50 for 2 ms in every 10 ms, then makes it an ordinary process until the budget is replenished.
- **QPLMS supervises it.** QNX's Process Launch and Monitoring Service watches its heartbeat and restarts it when it hangs or dies.
- **A fault suite attacks it**: a CPU hog inside the rich side, another at ordinary priority beside it, a 256 MB memory flood, a hang and a crash loop, 30 seconds each.
- **A dashboard** shows every scenario, every runner and the kernel trace.

The results:

- **QNX 8.0 missed no tick in 18 runs** (six scenarios on three runners).
- **The rich side kept working.** During its own CPU hog it still answered 289 requests across the boundary (299 at idle). On Linux with SCHED_FIFO, the same hog starved it to 1.
- **The identical code on Linux** missed ticks in four of the five faults with the rich side at SCHED_FIFO, and in all five with SCHED_DEADLINE, Linux's own budget scheduler, where the memory flood cost 6,967 of 31,018 ticks.
- **QNX's kernel trace shows the scheduler at work.** During the hog, the safety loop went from ready to running in 3.8 µs at the median and 6.0 µs at p99 (`tracelogger`), against 6 µs and 8 µs on Linux with SCHED_FIFO (`ftrace`).

## How We Built It

- Built every binary with `qcc` from QNX SDP 8.0 and the target image with `mkqnximage`, booted under QEMU/KVM on GitHub runners.
- Used QNX's native IPC throughout: pulses for the tick, a resource manager for the boundary, `MsgSend` for rate requests.
- Budgeted the rich side with SCHED_SPORADIC and supervised it with QPLMS (`plms`, `plmsctrl`, `fsp_plms_WatchdogHeartbeat`).
- Saw what the system did with QNX's own diagnostics: `tracelogger` and `traceprinter` for every scheduling event, `hogs` for CPU per process, `slog2info` for the supervisor's log.
- Ran the same harness, fault code and timing code on Linux in three modes (SCHED_FIFO, SCHED_DEADLINE, SCHED_OTHER), in a guest with the same vCPU, memory, CPU placement and KVM settings.

## Challenges We Ran Into

- **Cloud runners are noisy.** Our first runs gave each guest two vCPUs on a two-CPU runner, and every system missed ticks even at idle. We pinned QEMU to a CPU of its own, moved the runner's own work to the other, and set the same KVM halt polling for both guests. Before that, QNX missed 8 to 19 ticks at idle; now it misses none.
- **Our own harness got in the way.** At QNX's default priority, the shell that times each scenario shared the CPU with the hog, so its clock ran late and the kernel trace missed the hog. It now runs at priority 20 with QNX's `on`. The safety loop was never affected.
- **The supervisor was too strict at start-up.** Beside a busy normal-priority hog, the rich side took longer than two heartbeat intervals to start, and QPLMS restarted it again and again. A 2 s start-up grace (`start_delay`) fixed it, with hang detection unchanged.

## Accomplishments That We're Proud Of

- 18 runs, every one at zero missed ticks, on a single vCPU where the scheduler must choose every millisecond.
- A rich side that has real-time priority and still cannot take the CPU from the safety loop, and keeps answering through its own hog.
- Every number traceable to raw harness output in the repository, with QNX's own trace beside it.

## What We Learned

- SCHED_SPORADIC is the piece Linux does not have. Linux holds its deadline only when the rich side gets no real-time priority at all (SCHED_OTHER missed no tick), which is the design where the interface can never be real time.
- On QNX, priorities are the contract, for our own tools too: a harness at the wrong priority measured the wrong thing.
- QNX's own tools answer the question "what did the scheduler do?" directly, so we never had to guess.

## What We Disclose

- Both systems ran as QEMU/KVM guests on GitHub-hosted runners, not on hardware. Absolute times include the cloud host; the comparison is fair because both guests had the same settings, one after the other on the same runner.
- Linux has no QPLMS, so the Linux runs use our own watchdog (500 ms heartbeat timeout). That changes how many restarts the hang and crash loop produce, not the safety loop's timing.
- The harness shell runs at priority 20 on QNX and as an ordinary process on Linux. It sleeps almost all the time.
- The infusion pump is simulated. Safety Island is a demonstration, not a certified medical device.
- Neither Adaptive Partitioning (discontinued in QNX 8.0) nor HAM (deprecated) is used.

## What's Next

- Run the suite on QNX hardware.
- Add MQTT telemetry from the rich side through Mosquitto for QNX, our other entry.
- More faults: priority inversion across the boundary and interrupt storms.

## Built With

QNX SDP 8.0, qcc, mkqnximage, SCHED_SPORADIC, QPLMS, resource managers, pulses and message passing, tracelogger, traceprinter, hogs, slog2info, C, Python, QEMU/KVM, GitHub Actions, Remotion

## Links

- Code: https://github.com/asiyetajwa/safety-island
