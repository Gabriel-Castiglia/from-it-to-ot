/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 10_hold_latency.c - holds /dev/cpu_dma_latency for as long as it lives */
/* Usage (as a systemd service or by hand): sudo ./10_hold_latency [microseconds] */
#include <stdio.h>               /* perror, printf                                  */
#include <stdlib.h>              /* atoi                                            */
#include <stdint.h>              /* int32_t                                         */
#include <fcntl.h>               /* open, O_WRONLY                                  */
#include <unistd.h>              /* write, pause, close                             */
#include <signal.h>              /* signal, SIGTERM, SIGINT                         */

static volatile sig_atomic_t keep_running = 1;
static void stop(int s) { (void)s; keep_running = 0; }  /* systemd sends SIGTERM to stop it */

int main(int argc, char *argv[])
{
    int32_t us = (argc > 1) ? atoi(argv[1]) : 0;      /* 0 = no slow idle state at all */

    int fd = open("/dev/cpu_dma_latency", O_WRONLY);  /* needs root                        */
    if (fd < 0) { perror("open /dev/cpu_dma_latency"); return 1; }

    /* The kernel expects a 32-bit binary integer (it also accepts hexadecimal text). */
    if (write(fd, &us, sizeof us) != sizeof us) { perror("write"); return 1; }
    printf("request: leave idle within %d us at most; held for as long as PID %d lives\n",
           (int)us, (int)getpid());
    fflush(stdout);                                   /* get it into the journal now       */

    signal(SIGTERM, stop);
    signal(SIGINT, stop);
    while (keep_running) pause();    /* sleep without using CPU; the request still stands   */

    close(fd);                       /* only here does the kernel drop the request          */
    return 0;
}
