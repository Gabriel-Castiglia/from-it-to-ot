/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 12_analyzer.c - two errors that -Wall -Wextra -O0 lets through with no warning */
#include <stdlib.h>      /* malloc, free                                            */
#include <string.h>      /* memset                                                  */

int *alloc_buffer(size_t n)
{
    int *b = malloc(n * sizeof *b);
    memset(b, 0, n * sizeof *b);     /* ERROR 1: malloc may have returned NULL      */
    return b;
}

static void release(int *b)          /* frees elsewhere: -Wall -O0 does not follow it */
{
    free(b);
}

int last_value(int *b)
{
    release(b);
    return b[0];                     /* ERROR 2: reads memory already freed         */
}
