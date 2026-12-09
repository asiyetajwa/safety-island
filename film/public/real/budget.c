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
