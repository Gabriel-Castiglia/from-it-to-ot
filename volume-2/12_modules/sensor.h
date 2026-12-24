/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: sensor.h - all that the rest of the program sees of the sensor module */
#ifndef SENSOR_H                     /* include guard: if it was already included,  */
#define SENSOR_H                     /* the preprocessor skips it all up to #endif  */

#include <stdint.h>

typedef struct sensor sensor_t;      /* opaque type: declared, NOT defined, here    */

sensor_t *sensor_open(uint8_t channel);             /* NULL if nonexistent or busy  */
int       sensor_read(sensor_t *s, int32_t *milli); /* 0 = fine; -1 = error        */
void      sensor_close(sensor_t *s);

extern unsigned sensor_total_readings;              /* DECLARATION: it exists in    */
                                                    /* some .c, exactly once        */
#endif
