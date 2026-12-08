/*
 * Safety Island: shared definitions.
 *
 * Two sides on one machine:
 *   the safety side  - island-safety: a 1 kHz control loop with a hard deadline (an infusion pump dosing loop),
 *   the rich side    - island-rich:   telemetry, logging and the dashboard feed, deliberately ordinary code,
 *                      plus island-fault, which injects the faults the harness asks for.
 *
 * On QNX 8.0 the safety loop runs at high SCHED_FIFO priority, is woken by a timer pulse on its own channel, and
 * serves the rich side only through a native resource manager (/dev/island) reached with MsgSend. The rich side runs
 * under a SCHED_SPORADIC execution budget. On Linux the same code runs with the closest standard equivalents
 * (SCHED_FIFO + clock_nanosleep for the loop, a Unix socket for the boundary); see docs/LINUX_BASELINE.md.
 *
 * Timing is published through a shared memory segment that only the safety side writes.
 */
#ifndef ISLAND_H
#define ISLAND_H

#include <stdint.h>

#define ISLAND_SHM_NAME     "/island_stats"
#define ISLAND_PERIOD_NS    1000000LL      /* 1 kHz control tick */
#define ISLAND_DEADLINE_NS  1000000LL      /* each tick's work must finish before the next tick is due */
#define ISLAND_HIST_BUCKETS 64             /* wake-latency histogram, 10 us per bucket, last bucket = overflow */
#define ISLAND_HIST_US      10
#define ISLAND_TRACE_LEN    4096           /* ring of recent per-tick lateness, for the live margin graph */

#ifdef __QNXNTO__
#define ISLAND_RESMGR_PATH  "/dev/island"
#else
#define ISLAND_SOCKET_PATH  "/run/island.sock"
#endif

/* Written only by island-safety. Readers copy it out under the seq counter (even = stable). */
struct island_stats {
    volatile uint32_t seq;
    uint32_t pid;                 /* safety loop pid */
    uint64_t started_ns;          /* CLOCK_MONOTONIC when the loop started */
    uint64_t ticks;               /* control ticks executed */
    uint64_t misses;              /* ticks whose work finished after the deadline, plus ticks skipped entirely */
    uint64_t overruns;            /* ticks skipped entirely (timer overrun) */
    uint64_t worst_wake_ns;       /* worst wake latency: actual wake minus scheduled tick time */
    uint64_t worst_done_ns;       /* worst completion: work finished minus scheduled tick time */
    uint64_t sum_wake_ns;         /* for the mean */
    uint64_t hist[ISLAND_HIST_BUCKETS];
    uint64_t requests;            /* rich-side requests served over the boundary */
    /* the simulated pump */
    double   dose_ml;             /* delivered so far */
    double   rate_ml_h;           /* commanded rate */
    uint32_t trace_head;
    uint32_t trace_ns[ISLAND_TRACE_LEN]; /* completion time per tick, ns after the scheduled tick (saturates) */
};

/* Boundary messages: the rich side may read status and request a rate change; the safety side clamps it. */
enum island_op { ISLAND_OP_STATUS = 1, ISLAND_OP_SET_RATE = 2 };
struct island_msg {
    uint16_t type;                /* QNX: _IO_MAX + 1 so it never collides with resource manager I/O messages */
    uint16_t op;
    float    rate_ml_h;
};
struct island_reply {
    int32_t  ok;
    float    rate_ml_h;           /* the rate in force after the request (clamped) */
    uint64_t ticks, misses;
};

#define ISLAND_RATE_MIN 0.0f
#define ISLAND_RATE_MAX 999.0f

static inline uint64_t island_now_ns(void);

#include <time.h>
static inline uint64_t island_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

#endif
