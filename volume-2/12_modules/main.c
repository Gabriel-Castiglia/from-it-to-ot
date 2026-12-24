/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: main.c - uses the sensor module without knowing how it is built inside */
#include <stdio.h>
#include "sensor.h"                  /* quotes: look in this directory first        */

int main(void)
{
    sensor_t *s = sensor_open(2);
    if (!s) { fprintf(stderr, "channel in use or nonexistent\n"); return 1; }
    for (int i = 0; i < 3; i++) {
        int32_t v;
        if (sensor_read(s, &v) == 0) printf("reading %d: %d thousandths\n", i, (int)v);
    }
    /* s->last = 0;  does not compile: outside sensor.c the struct is incomplete  */
    printf("total readings: %u\n", sensor_total_readings);
    sensor_close(s);
    return 0;
}
