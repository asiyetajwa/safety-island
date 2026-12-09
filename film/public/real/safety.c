    int chid = ChannelCreate(_NTO_CHF_PRIVATE);
    if (chid == -1) die("ChannelCreate");
    int coid = ConnectAttach(0, 0, chid, _NTO_SIDE_CHANNEL, 0);
    if (coid == -1) die("ConnectAttach");
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, TICK_PULSE_CODE, 0);
    timer_t tid;
    if (timer_create(CLOCK_MONOTONIC, &ev, &tid) == -1) die("timer_create");
    /* QNX 8.0 keeps a fixed clock tick; a small timer tolerance asks for a high-resolution expiry instead of the
     * next tick (needs the PROCMGR_AID_HIGH_RESOLUTION_TIMER ability, which root has). */
    struct itimerspec tol = { .it_value = { 0, 1000 } };
    if (timer_settime(tid, TIMER_TOLERANCE, &tol, NULL) == -1) fprintf(stderr, "island-safety: TIMER_TOLERANCE: %s (tick-aligned)\n", strerror(errno));
    struct timespec res;
    clock_getres(CLOCK_MONOTONIC, &res);
    fprintf(stderr, "island-safety: clock tick %ld ns\n", res.tv_nsec);
    uint64_t t0 = island_now_ns() + 10 * ISLAND_PERIOD_NS;
    uint64_t n = 0;
    for (;;) {
        uint64_t scheduled = t0 + n * ISLAND_PERIOD_NS;
        struct itimerspec its = { .it_value = { (time_t)(scheduled / 1000000000ull), (long)(scheduled % 1000000000ull) } };
        if (timer_settime(tid, TIMER_ABSTIME, &its, NULL) == -1) die("timer_settime");
        struct _pulse p;
        for (;;) {
            if (MsgReceivePulse(chid, &p, sizeof p, NULL) == -1) { if (errno == EINTR) continue; die("MsgReceivePulse"); }
            if (p.code == TICK_PULSE_CODE) break;
        }
        uint64_t woke = island_now_ns();
