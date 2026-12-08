/*
 * island-stat: reads the safety loop's shared statistics (consistent snapshot via the sequence counter) and prints
 * one JSON line, or one per interval with -i. The harness and the dashboard feed read this; it never touches the loop.
 *   island-stat [-i milliseconds] [-r]     (-r resets the window: reports deltas since the previous line)
 */
#define _GNU_SOURCE
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#include "island.h"

static int snapshot(const struct island_stats *S, struct island_stats *out) {
    for (int tries = 0; tries < 1000; tries++) {
        uint32_t a = __atomic_load_n(&S->seq, __ATOMIC_ACQUIRE);
        if (a & 1) continue;
        memcpy(out, (const void *)S, sizeof *out);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&S->seq, __ATOMIC_ACQUIRE) == a) return 0;
    }
    return -1;
}

int main(int argc, char **argv) {
    int interval = 0, opt;
    while ((opt = getopt(argc, argv, "i:")) != -1) if (opt == 'i') interval = atoi(optarg);
    int fd = shm_open(ISLAND_SHM_NAME, O_RDONLY, 0);
    if (fd < 0) { printf("{\"up\":false}\n"); return 1; }
    const struct island_stats *S = mmap(NULL, sizeof *S, PROT_READ, MAP_SHARED, fd, 0);
    if (S == MAP_FAILED) return 1;
    static struct island_stats prev, cur;
    if (interval) snapshot(S, &prev);
    do {
        if (interval) usleep((useconds_t)interval * 1000);
        if (snapshot(S, &cur)) continue;
        /* Window: worst finish time among the ticks recorded since the previous line, from the trace ring. */
        uint64_t from = interval ? prev.trace_head : (cur.trace_head > ISLAND_TRACE_LEN ? cur.trace_head - ISLAND_TRACE_LEN : 0);
        if (cur.trace_head - from > ISLAND_TRACE_LEN) from = cur.trace_head - ISLAND_TRACE_LEN;
        uint32_t wmax = 0;
        for (uint64_t i = from; i < cur.trace_head; i++) { uint32_t v = cur.trace_ns[i % ISLAND_TRACE_LEN]; if (v > wmax) wmax = v; }
        int alive = kill((pid_t)cur.pid, 0) == 0;
        printf("{\"up\":%s,\"pid\":%u,\"t_ms\":%llu,\"ticks\":%llu,\"misses\":%llu,\"overruns\":%llu,"
               "\"worst_wake_us\":%.1f,\"worst_done_us\":%.1f,\"mean_wake_us\":%.2f,\"window_done_us\":%.1f,"
               "\"window_ticks\":%llu,\"expected_ticks\":%llu,\"window_misses\":%llu,\"rate_ml_h\":%.1f,\"dose_ml\":%.4f,\"requests\":%llu,\"hist_10us\":[",
               alive ? "true" : "false", cur.pid, (unsigned long long)((island_now_ns() - cur.started_ns) / 1000000ull),
               (unsigned long long)cur.ticks, (unsigned long long)cur.misses, (unsigned long long)cur.overruns,
               cur.worst_wake_ns / 1e3, cur.worst_done_ns / 1e3, cur.ticks ? cur.sum_wake_ns / 1e3 / (double)cur.ticks : 0.0,
               wmax / 1e3, (unsigned long long)(cur.ticks - prev.ticks),
               (unsigned long long)((island_now_ns() - cur.started_ns) / ISLAND_PERIOD_NS > 10 ? (island_now_ns() - cur.started_ns) / ISLAND_PERIOD_NS - 10 : 0),
               (unsigned long long)(cur.misses - prev.misses),
               cur.rate_ml_h, cur.dose_ml, (unsigned long long)cur.requests);
        int last = ISLAND_HIST_BUCKETS - 1;
        while (last > 0 && !cur.hist[last]) last--;
        for (int i = 0; i <= last; i++) printf("%s%llu", i ? "," : "", (unsigned long long)cur.hist[i]);
        printf("]}\n");
        fflush(stdout);
        prev = cur;
    } while (interval);
    return 0;
}
