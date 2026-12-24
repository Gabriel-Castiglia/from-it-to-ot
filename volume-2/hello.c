/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: hello.c - read a file and show it, with direct system calls */
#include <fcntl.h>               /* open and its options (O_RDONLY)                  */
#include <unistd.h>              /* read, write, close                               */

int main(void)
{
    char buf[64];                                    /* room for what is read         */
    int fd = open("greeting.txt", O_RDONLY);         /* ask for the file, read-only   */
    if (fd < 0) return 1;                            /* -1: missing or no permission  */
    ssize_t n = read(fd, buf, sizeof buf);           /* fetch up to 64 bytes          */
    if (n > 0 && write(1, buf, (size_t)n) < 0)       /* send them to output (fd 1)    */
        return 1;
    close(fd);                                       /* give the descriptor back      */
    return 0;
}
