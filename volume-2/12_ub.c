/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 12_ub.c - an overflow check that the optimizer is entitled to delete */
#include <stdio.h>
#include <stdlib.h>      /* atoi                                                    */
#include <limits.h>      /* INT_MAX                                                 */

/* BAD: it checks AFTER adding. If a + 1 overflows, the behavior is already
   undefined; the compiler reasons that "a + 1 < a" can never be true. */
__attribute__((noinline))            /* do not merge it into main: see it alone     */
static int overflows_bad(int a)
{
    return a + 1 < a;
}

/* GOOD: it checks BEFORE adding, with arithmetic that never overflows. */
__attribute__((noinline))
static int overflows_good(int a)
{
    return a > INT_MAX - 1;
}

int main(int argc, char *argv[])
{
    int a = (argc > 1) ? atoi(argv[1]) : INT_MAX;   /* as an argument: so that the  */
                                                    /* compiler cannot foresee it   */
    printf("a = %d\n", a);
    printf("overflows_bad:  %d\n", overflows_bad(a));
    printf("overflows_good: %d\n", overflows_good(a));
    return 0;
}
