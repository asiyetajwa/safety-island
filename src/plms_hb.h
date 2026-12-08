/*
 * Heartbeats to QNX's Process Launch and Monitoring Service (QPLMS) when the process runs under plms.
 * plms starts the component with ISLAND_PLMS=1 and a monitor task; the process connects with
 * fsp_plms_Connect(FSP_PLMS_SETUP_PROCESS_HB) and beats with fsp_plms_WatchdogHeartbeat(). A process that stops
 * beating misses max_miss intervals, plms stops it (SIGTERM, then SIGKILL) and its recovery task restarts it.
 * On Linux, and on QNX outside plms, these are no-ops and island-watchdog's fd 3 pipe is used instead.
 * ISLAND_EVENTS names a file where each start of the process appends one line, so restarts are counted the same
 * way whichever supervisor did the restart.
 */
#ifndef PLMS_HB_H
#define PLMS_HB_H
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#if defined(__QNXNTO__) && defined(ISLAND_PLMS)
#include <fsp/plms.h>
static fsp_plms_HandleType *plms_h;
static inline void plms_hb_init(int beat) {
    if (!getenv("ISLAND_PLMS") || !beat) return;
    plms_h = fsp_plms_Connect(NULL, FSP_PLMS_SETUP_PROCESS_HB);
    if (!plms_h) perror("fsp_plms_Connect");
}
static inline void plms_hb(void) { if (plms_h) fsp_plms_WatchdogHeartbeat(plms_h); }
#else
static inline void plms_hb_init(int beat) { (void)beat; }
static inline void plms_hb(void) {}
#endif
static inline void island_started(const char *who) {
    const char *f = getenv("ISLAND_EVENTS");
    FILE *e = f ? fopen(f, "a") : NULL;
    if (e) { fprintf(e, "{\"event\":\"start\",\"who\":\"%s\",\"pid\":%d}\n", who, (int)getpid()); fclose(e); }
}
#endif
