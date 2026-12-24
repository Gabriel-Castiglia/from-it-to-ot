/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: sensor.c - the implementation: whatever is not in sensor.h is private */
#include "sensor.h"
#include <stdlib.h>                  /* NULL                                        */

#define CHANNELS 4

struct sensor {                      /* the full definition lives ONLY here         */
    uint8_t channel;
    int32_t last;
};

unsigned sensor_total_readings = 0;          /* DEFINITION: reserves the space      */

static struct sensor table[CHANNELS];        /* static outside a function:          */
static int in_use[CHANNELS];                 /* invisible to the other .c files     */

static int32_t convert(uint16_t raw)         /* static: private helper              */
{
    return (int32_t)raw * 10 - 500;          /* sample conversion to thousandths    */
}

sensor_t *sensor_open(uint8_t channel)
{
    if (channel >= CHANNELS || in_use[channel]) return NULL;
    in_use[channel] = 1;                     /* no malloc: fixed memory (RTOS)      */
    table[channel].channel = channel;
    return &table[channel];
}

int sensor_read(sensor_t *s, int32_t *milli)
{
    if (s == NULL || milli == NULL) return -1;
    static uint16_t simulated = 100;         /* static inside: keeps its value      */
    simulated += 7;                          /* between calls                       */
    s->last = convert(simulated);
    *milli = s->last;
    sensor_total_readings++;
    return 0;
}

void sensor_close(sensor_t *s)
{
    if (s) in_use[s->channel] = 0;
}
