/*
 * island-fault: the faults the rich side can suffer, injected on purpose. Identical code on QNX and Linux.
 *
 *   island-fault hog   [-t threads] [-s seconds]      every thread spins on the CPU (CPU saturation)
 *   island-fault flood [-m megabytes] [-s seconds]    allocates and keeps touching memory (memory flood)
 *   island-fault hang  [-s seconds]                   stops answering its heartbeat (process hang)
 *   island-fault crash                                exits with SIGSEGV at once (used by the crash loop)
 *
 * The fault runs with whatever scheduling it inherits: the harness starts it inside the rich side's budget
 * (QNX: SCHED_SPORADIC; Linux: the closest equivalent, see README "QNX and Linux, Like for Like"), the same way on both systems.
 */
#define _GNU_SOURCE
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <sys/neutrino.h>
#include <sys/trace.h>
#endif
#include "plms_hb.h"

static volatile int stop;
static double secs = 10;

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

static void *spin(void *a) {
    (void)a;
    volatile uint64_t x = 0;
    while (!stop) for (int i = 0; i < 100000; i++) x += (uint64_t)i * 2654435761u;
    return NULL;
}

int main(int argc, char **argv) {
    if (argc < 2) { fprintf(stderr, "usage: island-fault hog|flood|hang|crash [-t n] [-m mb] [-s secs]\n"); return 2; }
    const char *mode = argv[1];
    int threads = (int)sysconf(_SC_NPROCESSORS_ONLN) * 2, mb = 256, opt;
    optind = 2;
    while ((opt = getopt(argc, argv, "t:m:s:")) != -1) {
        if (opt == 't') threads = atoi(optarg);
        else if (opt == 'm') mb = atoi(optarg);
        else if (opt == 's') secs = atof(optarg);
    }
    double end = now() + secs;
    island_started(mode);
#ifdef __QNXNTO__
    /* a user event in the kernel trace marks the fault, so tracelogger output shows exactly when it began */
    trace_logf(_NTO_TRACE_USERFIRST, "island-fault %s start", mode);
#endif
    if (!strcmp(mode, "hog")) {
        pthread_t t[256];
        if (threads > 256) threads = 256;
        for (int i = 0; i < threads; i++) pthread_create(&t[i], NULL, spin, NULL);
        while (now() < end) usleep(100000);
        stop = 1;
        for (int i = 0; i < threads; i++) pthread_join(t[i], NULL);
    } else if (!strcmp(mode, "flood")) {
        size_t n = (size_t)mb << 20, have = 0;
        char *p = NULL;
        long page = sysconf(_SC_PAGESIZE);
        while (now() < end) {
            if (have < n) { char *q = realloc(p, have + (16u << 20)); if (q) { p = q; have += 16u << 20; } }
            for (size_t i = 0; i < have; i += (size_t)page) p[i]++;
        }
        free(p);
    } else if (!strcmp(mode, "hang")) {
        sigset_t s; sigfillset(&s); sigdelset(&s, SIGKILL);
        sigprocmask(SIG_BLOCK, &s, NULL);
        while (now() < end) pause();
    } else if (!strcmp(mode, "crash")) {
        raise(SIGSEGV);
    } else { fprintf(stderr, "island-fault: unknown fault %s\n", mode); return 2; }
    return 0;
}
