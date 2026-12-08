/*
 * island-safety: the safety side. A 1 kHz infusion-pump dosing loop with a hard per-tick deadline.
 *
 *   QNX 8.0:  SCHED_FIFO at high priority, all memory locked; the tick is a timer pulse delivered on the loop's own
 *             channel (timer_create with SIGEV_PULSE) and received with MsgReceivePulse. The rich side can only reach
 *             this process through the resource manager /dev/island, served by a second thread: `cat /dev/island`
 *             reads the live status, and MsgSend with an _IO_MSG header asks for status or a rate change.
 *   Linux:    the same loop on clock_nanosleep(TIMER_ABSTIME) at SCHED_FIFO, memory locked; the boundary is a Unix
 *             socket served by a second thread.
 *
 * Every tick: wake, read the simulated flow sensor, run the dosing controller, command the motor, record timing.
 * A tick misses when its work finishes after the deadline (ISLAND_DEADLINE_NS after the scheduled tick time), or
 * when it is skipped entirely. Nothing in this file waits on the rich side.
 *
 *   island-safety [-p priority] [-c cpu]       (default priority 60 on QNX, 80 on Linux)
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "island.h"

#ifdef __QNXNTO__
#include <sys/neutrino.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/siginfo.h>
#define TICK_PULSE_CODE (_PULSE_CODE_MINAVAIL + 1)
#define ISLAND_MGRID    0x5349 /* "SI" */
#else
#include <sys/socket.h>
#include <sys/un.h>
#endif

static struct island_stats *S;
static pthread_mutex_t rate_lock = PTHREAD_MUTEX_INITIALIZER;
static float requested_rate = 120.0f;   /* ml/h, set by the rich side through the boundary, clamped */
static int prio_default =
#ifdef __QNXNTO__
    60;
#else
    80;
#endif

static void die(const char *what) { fprintf(stderr, "island-safety: %s: %s\n", what, strerror(errno)); exit(1); }

/* ---- the controlled plant: a syringe pump with a flow sensor ----------------------------------------------- */
/* Deterministic work of fixed size, identical on both systems: a small second-order plant integrated in 400
 * sub-steps per tick, and a PI controller on the delivered flow. */
static double plant_flow, plant_vel, ctrl_i;
static void control_step(double target_ml_h) {
    const double dt = 1e-3 / 400.0;
    double motor = 0;
    for (int k = 0; k < 400; k++) {
        double err = target_ml_h - plant_flow;
        ctrl_i += err * dt;
        motor = 0.8 * err + 6.0 * ctrl_i;
        if (motor > 2000) motor = 2000;
        if (motor < 0) motor = 0;
        double acc = (motor - plant_flow) * 40.0 - plant_vel * 9.0 + 0.001 * sin((double)k);
        plant_vel += acc * dt;
        plant_flow += plant_vel * dt;
    }
    S->dose_ml += plant_flow / 3600.0 / 1000.0; /* ml delivered this ms */
    S->rate_ml_h = target_ml_h;
}

static void publish_begin(void) { __atomic_add_fetch(&S->seq, 1, __ATOMIC_RELEASE); }
static void publish_end(void)   { __atomic_add_fetch(&S->seq, 1, __ATOMIC_RELEASE); }

static void record(uint64_t scheduled, uint64_t woke, uint64_t done, uint64_t skipped) {
    uint64_t wake = woke > scheduled ? woke - scheduled : 0;
    uint64_t fin = done > scheduled ? done - scheduled : 0;
    publish_begin();
    S->ticks++;
    S->overruns += skipped;
    S->misses += skipped + (fin > ISLAND_DEADLINE_NS ? 1 : 0);
    if (wake > S->worst_wake_ns) S->worst_wake_ns = wake;
    if (fin > S->worst_done_ns) S->worst_done_ns = fin;
    S->sum_wake_ns += wake;
    uint64_t b = wake / (ISLAND_HIST_US * 1000ull);
    S->hist[b < ISLAND_HIST_BUCKETS ? b : ISLAND_HIST_BUCKETS - 1]++;
    S->trace_ns[S->trace_head % ISLAND_TRACE_LEN] = fin > 0xffffffffull ? 0xffffffffu : (uint32_t)fin;
    S->trace_head++;
    publish_end();
}

static float current_rate(void) {
    pthread_mutex_lock(&rate_lock);
    float r = requested_rate;
    pthread_mutex_unlock(&rate_lock);
    return r;
}

/* The boundary's one write: a rate request, clamped. Returns the rate in force. */
static float set_rate(float r) {
    if (!(r >= ISLAND_RATE_MIN)) r = ISLAND_RATE_MIN;
    if (r > ISLAND_RATE_MAX) r = ISLAND_RATE_MAX;
    pthread_mutex_lock(&rate_lock);
    requested_rate = r;
    pthread_mutex_unlock(&rate_lock);
    return r;
}

static void fill_reply(struct island_reply *rep, int ok, float rate) {
    rep->ok = ok;
    rep->rate_ml_h = rate;
    rep->ticks = S->ticks;
    rep->misses = S->misses;
    __atomic_add_fetch(&S->requests, 1, __ATOMIC_RELAXED);
}

#ifdef __QNXNTO__
/* ---- QNX: the resource manager /dev/island ----------------------------------------------------------------- */
static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb) {
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    char buf[256];
    int n = snprintf(buf, sizeof buf, "ticks %llu misses %llu worst_wake_us %.1f worst_done_us %.1f rate_ml_h %.1f dose_ml %.3f requests %llu\n",
                     (unsigned long long)S->ticks, (unsigned long long)S->misses, S->worst_wake_ns / 1e3, S->worst_done_ns / 1e3,
                     S->rate_ml_h, S->dose_ml, (unsigned long long)S->requests);
    off_t off = ocb->offset;
    int left = off < n ? n - (int)off : 0;
    int nbytes = left < (int)msg->i.nbytes ? left : (int)msg->i.nbytes;
    if (nbytes) {
        SETIOV(ctp->iov, buf + off, nbytes);
        _IO_SET_READ_NBYTES(ctp, nbytes);
        ocb->offset += nbytes;
        return _RESMGR_NPARTS(1);
    }
    _IO_SET_READ_NBYTES(ctp, 0);
    return _RESMGR_NPARTS(0);
}

/* MsgSend(fd, {io_msg_t + island_msg}) arrives here as _IO_MSG; the server thread runs at the sender's priority. */
static int io_msg(resmgr_context_t *ctp, io_msg_t *msg, RESMGR_OCB_T *ocb) {
    (void)ocb;
    struct { io_msg_t hdr; struct island_msg m; } in;
    if (msg->i.mgrid != ISLAND_MGRID) return ENOSYS;
    if (resmgr_msgread(ctp, &in, sizeof in, 0) < (ssize_t)sizeof in) return EBADMSG;
    struct island_reply rep;
    if (in.m.op == ISLAND_OP_SET_RATE) fill_reply(&rep, 1, set_rate(in.m.rate_ml_h));
    else if (in.m.op == ISLAND_OP_STATUS) fill_reply(&rep, 1, current_rate());
    else return EINVAL;
    MsgReply(ctp->rcvid, EOK, &rep, sizeof rep);
    return _RESMGR_NOREPLY;
}

static void *boundary_thread(void *arg) {
    (void)arg;
    dispatch_t *dpp = dispatch_create();
    if (!dpp) die("dispatch_create");
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    io_funcs.msg = io_msg;
    iofunc_attr_init(&attr, S_IFNAM | 0666, NULL, NULL);
    if (resmgr_attach(dpp, NULL, ISLAND_RESMGR_PATH, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) die("resmgr_attach");
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if ((ctp = dispatch_block(ctp)) == NULL) die("dispatch_block");
        dispatch_handler(ctp);
    }
    return NULL;
}

/* ---- QNX: the loop, woken by a timer pulse on its own channel ---------------------------------------------- */
/* Each tick re-arms a one-shot timer for the absolute release time t0 + n * period (CLOCK_MONOTONIC), so the
 * release grid never drifts from the clock the timing is measured against, exactly as the Linux loop does with
 * clock_nanosleep(TIMER_ABSTIME). A tick that wakes after the next release was due has swallowed the ticks in
 * between; they are counted from the clock, the same way on both systems. */
static void run_loop(int prio) {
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
        control_step(current_rate());
        uint64_t done = island_now_ns();
        uint64_t skipped = woke > scheduled ? (woke - scheduled) / ISLAND_PERIOD_NS : 0;
        record(scheduled, woke, done, skipped);
        n += 1 + skipped;
    }
}
#else
/* ---- Linux: the boundary on a Unix socket ------------------------------------------------------------------ */
static void *boundary_thread(void *arg) {
    (void)arg;
    int s = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    if (s < 0) die("socket");
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    strncpy(a.sun_path, ISLAND_SOCKET_PATH, sizeof a.sun_path - 1);
    unlink(ISLAND_SOCKET_PATH);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 16) < 0) die("bind");
    chmod(ISLAND_SOCKET_PATH, 0666);
    for (;;) {
        int c = accept(s, NULL, NULL);
        if (c < 0) continue;
        struct island_msg m;
        while (recv(c, &m, sizeof m, 0) == (ssize_t)sizeof m) {
            struct island_reply rep;
            if (m.op == ISLAND_OP_SET_RATE) fill_reply(&rep, 1, set_rate(m.rate_ml_h));
            else fill_reply(&rep, m.op == ISLAND_OP_STATUS, current_rate());
            send(c, &rep, sizeof rep, MSG_NOSIGNAL);
        }
        close(c);
    }
    return NULL;
}

/* ---- Linux: the loop on absolute clock_nanosleep ------------------------------------------------------------ */
static void run_loop(int prio) {
    (void)prio;
    uint64_t t0 = island_now_ns() + 10 * ISLAND_PERIOD_NS;
    uint64_t n = 0;
    for (;;) {
        uint64_t scheduled = t0 + n * ISLAND_PERIOD_NS;
        struct timespec ts = { (time_t)(scheduled / 1000000000ull), (long)(scheduled % 1000000000ull) };
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL) == EINTR) {}
        uint64_t woke = island_now_ns();
        control_step(current_rate());
        uint64_t done = island_now_ns();
        /* a tick that wakes after the next one was due has swallowed the ticks in between */
        uint64_t skipped = woke > scheduled ? (woke - scheduled) / ISLAND_PERIOD_NS : 0;
        record(scheduled, woke, done, skipped);
        n += 1 + skipped;
    }
}
#endif

int main(int argc, char **argv) {
    int prio = prio_default, cpu = -1, opt;
    while ((opt = getopt(argc, argv, "p:c:")) != -1) {
        if (opt == 'p') prio = atoi(optarg);
        else if (opt == 'c') cpu = atoi(optarg);
        else { fprintf(stderr, "usage: island-safety [-p priority] [-c cpu]\n"); return 2; }
    }
    (void)cpu;
    /* Shared stats: created fresh by each safety loop start, readable by everyone. */
    shm_unlink(ISLAND_SHM_NAME);
    int fd = shm_open(ISLAND_SHM_NAME, O_RDWR | O_CREAT | O_EXCL, 0644);
    if (fd < 0) die("shm_open");
    if (ftruncate(fd, sizeof *S) < 0) die("ftruncate");
    S = mmap(NULL, sizeof *S, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (S == MAP_FAILED) die("mmap");
    memset(S, 0, sizeof *S);
    S->pid = (uint32_t)getpid();
    S->started_ns = island_now_ns();
    S->rate_ml_h = requested_rate;

    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0) fprintf(stderr, "island-safety: mlockall: %s (continuing)\n", strerror(errno));

    /* The boundary thread runs at the default priority; on QNX it then runs at each sender's priority. */
    pthread_t bt;
    if (pthread_create(&bt, NULL, boundary_thread, NULL) != 0) die("pthread_create");

    struct sched_param sp = { .sched_priority = prio };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != 0) die("SCHED_FIFO (run as root)");
    fprintf(stderr, "island-safety: pid %d, SCHED_FIFO %d, 1 kHz, deadline %lld us\n", getpid(), prio, ISLAND_DEADLINE_NS / 1000);
    run_loop(prio);
    return 0;
}
