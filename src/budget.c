/*
 * island-budget: starts a rich-side command inside a CPU budget, then execs it (the policy carries across exec).
 *
 *   QNX 8.0:  SCHED_SPORADIC. The command runs at -h priority until it has used -b microseconds of CPU in a
 *             -P microsecond window, then drops to -l priority until the budget is replenished. However high its
 *             priority, it cannot hold the CPU for longer than its budget.
 *   Linux:    Linux has no SCHED_SPORADIC. -m picks the closest equivalent:
 *               fifo      SCHED_FIFO at -h, with the kernel's default real-time throttling (the plain POSIX policy)
 *               deadline  SCHED_DEADLINE with runtime -b and period -P (Linux's own budget scheduler)
 *               other     SCHED_OTHER (an ordinary process)
 *
 *   island-budget [-m fifo|deadline|other] [-b budget_us] [-P period_us] [-h prio] [-l low_prio] -- command args...
 */
#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifndef __QNXNTO__
#include <sys/syscall.h>
struct sched_attr_ {
    uint32_t size, sched_policy; uint64_t sched_flags; int32_t sched_nice; uint32_t sched_priority;
    uint64_t sched_runtime, sched_deadline, sched_period;
};
#endif

int main(int argc, char **argv) {
    long budget = 200, period = 1000; int high = 70, low = 10, opt; const char *mode = "fifo";
    while ((opt = getopt(argc, argv, "m:b:P:h:l:")) != -1) {
        if (opt == 'm') mode = optarg;
        else if (opt == 'b') budget = atol(optarg);
        else if (opt == 'P') period = atol(optarg);
        else if (opt == 'h') high = atoi(optarg);
        else if (opt == 'l') low = atoi(optarg);
    }
    if (optind >= argc) { fprintf(stderr, "usage: island-budget [opts] -- cmd...\n"); return 2; }
#ifdef __QNXNTO__
    (void)mode;
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = high;
    sp.sched_ss_low_priority = low;
    sp.sched_ss_max_repl = 16;
    sp.sched_ss_repl_period.tv_sec = period / 1000000;
    sp.sched_ss_repl_period.tv_nsec = (period % 1000000) * 1000;
    sp.sched_ss_init_budget.tv_sec = budget / 1000000;
    sp.sched_ss_init_budget.tv_nsec = (budget % 1000000) * 1000;
    if (sched_setscheduler(0, SCHED_SPORADIC, &sp) == -1) { fprintf(stderr, "island-budget: SCHED_SPORADIC: %s\n", strerror(errno)); return 1; }
    fprintf(stderr, "island-budget: SCHED_SPORADIC prio %d, low %d, budget %ld us per %ld us\n", high, low, budget, period);
#else
    (void)low;
    if (!strcmp(mode, "deadline")) {
        struct sched_attr_ a = { .size = sizeof a, .sched_policy = 6 /* SCHED_DEADLINE */,
                                 .sched_runtime = (uint64_t)budget * 1000, .sched_deadline = (uint64_t)period * 1000,
                                 .sched_period = (uint64_t)period * 1000 };
        if (syscall(SYS_sched_setattr, 0, &a, 0) != 0) { fprintf(stderr, "island-budget: SCHED_DEADLINE: %s\n", strerror(errno)); return 1; }
        fprintf(stderr, "island-budget: SCHED_DEADLINE runtime %ld us per %ld us\n", budget, period);
    } else if (!strcmp(mode, "fifo")) {
        struct sched_param sp = { .sched_priority = high };
        if (sched_setscheduler(0, SCHED_FIFO, &sp) != 0) { fprintf(stderr, "island-budget: SCHED_FIFO: %s\n", strerror(errno)); return 1; }
        fprintf(stderr, "island-budget: SCHED_FIFO prio %d (default RT throttling)\n", high);
    } else fprintf(stderr, "island-budget: SCHED_OTHER\n");
#endif
    execvp(argv[optind], argv + optind);
    fprintf(stderr, "island-budget: exec %s: %s\n", argv[optind], strerror(errno));
    return 127;
}
