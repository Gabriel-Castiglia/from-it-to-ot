/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 12_asan.c - a memory error that shows no symptom... until you measure it */
#include <stdio.h>

int main(void)
{
    int channel[5] = { 0 };          /* valid indexes: 0 to 4                       */
    for (int i = 0; i <= 5; i++)     /* <= : off by one, it writes channel[5]       */
        channel[i] = i * 10;
    printf("channel 0 = %d\n", channel[0]);
    return 0;
}
