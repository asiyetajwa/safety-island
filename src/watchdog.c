/*
 * island-watchdog: supervises the rich side. It starts the command it is given with a heartbeat pipe on fd 3,
 * restarts it when it exits or when no heartbeat arrives for -t milliseconds (a hang: SIGKILL, then restart), and
 * backs off when it crash-loops (more than 5 restarts in 10 s: waits 1 s, doubling to at most 8 s). Every event is a
 * JSON line on stdout. The watchdog runs at a priority below the safety loop and above the rich side.
 *
 *   island-watchdog [-t timeout_ms] [-p fifo_priority] -- command args...
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "island.h"

static void event(const char *what, pid_t pid, int detail) {
    printf("{\"t_ms\":%llu,\"event\":\"%s\",\"pid\":%d,\"detail\":%d}\n", (unsigned long long)(island_now_ns() / 1000000ull), what, (int)pid, detail);
    fflush(stdout);
}

int main(int argc, char **argv) {
    int timeout = 500, prio = 0, opt;
    while ((opt = getopt(argc, argv, "t:p:")) != -1) {
        if (opt == 't') timeout = atoi(optarg);
        else if (opt == 'p') prio = atoi(optarg);
    }
    if (prio > 0) {
        struct sched_param sp = { .sched_priority = prio };
        if (sched_setscheduler(0, SCHED_FIFO, &sp) != 0) fprintf(stderr, "island-watchdog: SCHED_FIFO %d: %s\n", prio, strerror(errno));
    }
    if (optind >= argc) { fprintf(stderr, "usage: island-watchdog [-t ms] -- cmd...\n"); return 2; }
    uint64_t recent[6] = { 0 }; int ri = 0, backoff = 0;
    for (;;) {
        int p[2];
        if (pipe(p) < 0) return 1;
        pid_t pid = fork();
        if (pid == 0) {
            close(p[0]);
            if (p[1] != 3) { dup2(p[1], 3); close(p[1]); }
            execvp(argv[optind], argv + optind);
            _exit(127);
        }
        close(p[1]);
        event("start", pid, 0);
        int status = 0, why = 0; /* 1 exit, 2 hang */
        for (;;) {
            struct pollfd pf = { p[0], POLLIN, 0 };
            int r = poll(&pf, 1, timeout);
            if (r == 0) { kill(pid, SIGKILL); waitpid(pid, &status, 0); why = 2; break; }
            char buf[64];
            if (read(p[0], buf, sizeof buf) <= 0) { waitpid(pid, &status, 0); why = 1; break; }
        }
        close(p[0]);
        if (why == 2) event("hang_killed", pid, timeout);
        else event(WIFSIGNALED(status) ? "crashed" : "exited", pid, WIFSIGNALED(status) ? WTERMSIG(status) : WEXITSTATUS(status));
        uint64_t now = island_now_ns();
        recent[ri++ % 6] = now;
        uint64_t oldest = recent[ri % 6];
        if (ri >= 6 && now - oldest < 10000000000ull) {
            backoff = backoff ? (backoff * 2 > 8000 ? 8000 : backoff * 2) : 1000;
            event("crash_loop_backoff", pid, backoff);
            usleep((useconds_t)backoff * 1000);
        } else backoff = 0;
    }
}
