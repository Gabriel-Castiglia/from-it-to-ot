/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 14_old_c.c - pre-C23 C: it compiles with -std=gnu17, not with the GCC 15 default      */
typedef int bool;                  /* in C23, bool is already a keyword                  */
#define true 1
#define false 0
int add();                         /* before C23: "without stating the parameters"       */
int main(void)
{
    bool ok = true;
    return add(2, 3) + (ok ? 0 : 1);
}
int add(int a, int b) { return a + b; }
