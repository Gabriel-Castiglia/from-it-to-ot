/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 14_date.c - a binary that changes with every compilation (section 9.7) */
#include <stdio.h>

int main(void)
{
    /* __DATE__ and __TIME__: the compiler writes the date and time of compilation */
    printf("compiled on %s at %s\n", __DATE__, __TIME__);
    return 0;
}
