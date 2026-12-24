/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 11_pagemap.c - which physical frames sit behind a 64 KiB buffer       */
/* Usage: sudo ./11_pagemap   (without root, the kernel shows frames as zero)  */
#define _GNU_SOURCE              /* for MAP_ANONYMOUS on some systems           */
#include <stdio.h>               /* printf, perror                              */
#include <stdint.h>              /* uint64_t                                    */
#include <stdlib.h>              /* exit                                        */
#include <string.h>              /* memset                                      */
#include <fcntl.h>               /* open                                        */
#include <unistd.h>              /* pread, sysconf, close                       */
#include <sys/mman.h>            /* mmap, mlock                                 */

#define PAGES 16

int main(void)
{
    long ps = sysconf(_SC_PAGESIZE);                       /* 4096 on x86-64              */
    size_t size = PAGES * ps;

    /* 1. Ask for 64 KiB of ordinary memory: contiguous in VIRTUAL addresses. */
    unsigned char *buf = mmap(NULL, size, PROT_READ | PROT_WRITE,
                              MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (buf == MAP_FAILED) { perror("mmap"); exit(1); }
    memset(buf, 0xA5, size);                               /* 2. touch it: now it exists in RAM */
    mlock(buf, size);                                      /* 3. keep it off the disk while we look */

    /* 4. /proc/self/pagemap: 8 bytes per virtual page; bits 0-54 = physical frame number. */
    int fd = open("/proc/self/pagemap", O_RDONLY);
    if (fd < 0) { perror("open pagemap"); exit(1); }

    printf("page    virtual address      physical frame follows the previous one?\n");
    uint64_t previous = 0; int contiguous = 0;
    for (int i = 0; i < PAGES; i++) {
        uintptr_t v = (uintptr_t)(buf + i * ps);
        uint64_t e;
        if (pread(fd, &e, sizeof e, (v / ps) * sizeof e) != sizeof e) { perror("pread"); exit(1); }
        uint64_t frame = e & ((1ULL << 55) - 1);           /* page frame number (PFN)      */
        int follows = (i > 0 && frame == previous + 1);
        contiguous += follows;
        printf("%4d    0x%016lx   0x%09llx    %s\n", i, (unsigned long)v,
               (unsigned long long)frame, i == 0 ? "-" : (follows ? "yes" : "NO"));
        previous = frame;
    }
    printf("%d of %d steps between neighboring virtual pages land on neighboring physical frames\n",
           contiguous, PAGES - 1);
    close(fd);
    return 0;
}
