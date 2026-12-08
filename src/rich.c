/*
 * island-rich: the rich side. It plays the pump's user interface: it sends a dosing-rate request across the
 * boundary every 100 ms (cycling through a profile), logs the reply, and beats a heartbeat to its supervisor:
 * QPLMS (fsp_plms_WatchdogHeartbeat) on QNX, island-watchdog's fd 3 pipe on Linux.
 * It never touches the safety loop except through the boundary.
 *
 *   QNX 8.0:  the boundary is /dev/island; each request is one MsgSend on the open file descriptor (an _IO_MSG
 *             with our manager id).
 *   Linux:    the boundary is the Unix socket /run/island.sock.
 * Its CPU budget is set by island-budget, which starts it.
 *
 *   island-rich [-n requests] [-r rate]   (-n 0 runs forever; -r sends a single request and exits)
 */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "island.h"
#include "plms_hb.h"
#ifdef __QNXNTO__
#include <sys/neutrino.h>
#include <sys/iomsg.h>
#define ISLAND_MGRID 0x5349
#else
#include <sys/socket.h>
#include <sys/un.h>
#endif

static int boundary_open(void) {
#ifdef __QNXNTO__
    return open(ISLAND_RESMGR_PATH, O_RDWR);
#else
    int s = socket(AF_UNIX, SOCK_SEQPACKET, 0);
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    strncpy(a.sun_path, ISLAND_SOCKET_PATH, sizeof a.sun_path - 1);
    if (s >= 0 && connect(s, (struct sockaddr *)&a, sizeof a) < 0) { close(s); return -1; }
    return s;
#endif
}

static int boundary_call(int fd, uint16_t op, float rate, struct island_reply *rep) {
    struct island_msg m = { 0, op, rate };
#ifdef __QNXNTO__
    struct { io_msg_t hdr; struct island_msg m; } msg;
    memset(&msg, 0, sizeof msg);
    msg.hdr.i.type = _IO_MSG;
    msg.hdr.i.combine_len = sizeof msg.hdr;
    msg.hdr.i.mgrid = ISLAND_MGRID;
    msg.m = m;
    return MsgSend(fd, &msg, sizeof msg, rep, sizeof *rep) == -1 ? -1 : 0;
#else
    if (send(fd, &m, sizeof m, 0) != (ssize_t)sizeof m) return -1;
    return recv(fd, rep, sizeof *rep, 0) == (ssize_t)sizeof *rep ? 0 : -1;
#endif
}

int main(int argc, char **argv) {
    long n = 0; float one = -1; int opt;
    while ((opt = getopt(argc, argv, "n:r:")) != -1) {
        if (opt == 'n') n = atol(optarg);
        else if (opt == 'r') one = (float)atof(optarg);
    }
    if (one < 0) { island_started("rich"); plms_hb_init(1); }
    int fd = boundary_open();
    if (fd < 0) { fprintf(stderr, "island-rich: boundary: %s\n", strerror(errno)); return 1; }
    struct island_reply rep;
    if (one >= 0) {
        if (boundary_call(fd, ISLAND_OP_SET_RATE, one, &rep)) return 1;
        printf("{\"ok\":%d,\"rate_ml_h\":%.1f,\"ticks\":%llu,\"misses\":%llu}\n", rep.ok, rep.rate_ml_h,
               (unsigned long long)rep.ticks, (unsigned long long)rep.misses);
        return 0;
    }
    static const float profile[] = { 120, 120, 125, 130, 130, 125, 120, 115, 110, 115 };
    int hb = fcntl(3, F_GETFD) != -1 ? 3 : -1;
    for (long i = 0; n == 0 || i < n; i++) {
        uint64_t t = island_now_ns();
        if (boundary_call(fd, ISLAND_OP_SET_RATE, profile[i % 10], &rep)) { fprintf(stderr, "island-rich: call failed\n"); return 1; }
        uint64_t rtt = island_now_ns() - t;
        if (i % 10 == 0) { printf("{\"req\":%ld,\"rtt_us\":%.1f,\"rate_ml_h\":%.1f}\n", i, rtt / 1e3, rep.rate_ml_h); fflush(stdout); }
        if (hb >= 0 && write(hb, "b", 1) < 0) hb = -1;
        plms_hb();
        usleep(100000);
    }
    return 0;
}
