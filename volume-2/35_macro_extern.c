/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 35_macro_extern.c - Case 10.5: the function that the stack stopped exporting.
 *
 * The old version of the stack exported an undocumented wait function, and the
 * application declared it on its own with an extern. The new version removed it,
 * and the vendor suggested replacing it with a macro. This file shows the two
 * ways of applying that advice:
 *   gcc -std=c11 -Wall -Wextra -O2 -DBAD 35_macro_extern.c   -> does not compile (macro + extern)
 *   gcc -std=c11 -Wall -Wextra -O2       35_macro_extern.c   -> compiles (the macro REPLACES the extern)
 */
#define _DEFAULT_SOURCE        /* usleep() in glibc */
#include <stdint.h>
#include <stdio.h>
#include <unistd.h>            /* usleep(): not needed before, the function came from the stack */

/* The replacement macro the vendor suggested; the argument is still in milliseconds. */
#define stack_sleep_ms(n)   usleep((n) * 1000)

#ifdef BAD
/* The macro was added above and the old declaration was left in the middle of the file:
 * the preprocessor expands it too, and the compiler sees garbage. */
extern void stack_sleep_ms(uint32_t ms);
#endif

int main(void)
{
    stack_sleep_ms(10);        /* the existing calls do not change */
    puts("slept 10 ms");
    return 0;
}
