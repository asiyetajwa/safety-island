# Safety Island

A mixed-criticality guardian built for the QNX Global Hackathon, running on QNX 8.0.

Every robot and medical device runs a safety loop that must never miss its deadline, next to a rich workload that would love to steal its CPU. Safety Island is that guardian built natively on QNX: the safety loop runs at high SCHED_FIFO priority with a 1 kHz control tick, the untrusted workload is capped by a SCHED_SPORADIC execution budget, the two sides talk through a native MsgSend resource manager, and a watchdog with QPLMS restart supervises anything that dies.

A fault-injection suite attacks the rich side (process hang, crash loop, CPU saturation, memory flood) while the harness publishes the safety loop's deadline misses and worst-case jitter on QNX, then the identical workload and faults on Linux.

Build and run instructions land with the first working build. See SPEC.md for the design.
