/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_app_common.h - What the three example applications of chapter 6 share:
 * the cycle, the conversion from milliseconds to calls, and the startup. The two PP ones also share the stop.
 */
#ifndef APP_COMMON_H
#define APP_COMMON_H
#include <stdio.h>
#include <stdlib.h>
#include "21_drive_sim.h"

#define CYCLE_US  250                              /* the I/O cycle of the MainDevice     */
#define MS(x)     ((x) * 1000 / CYCLE_US)          /* milliseconds -> calls to the cycle  */
#define UNITS_PER_REV  10000                       /* user units per revolution: they are */
                                                   /* READ from the drive (section 6.4)   */
#define MREV(m)   ((int32_t)((int64_t)(m) * UNITS_PER_REV / 1000))   /* thousandths of a revolution -> units */

static long g_cycle;                               /* call counter, only for printing */
#define LOG(...)  (printf("%6ld %8.2f ms  ", g_cycle, g_cycle * CYCLE_US / 1000.0), printf(__VA_ARGS__))

/* One step of the CiA 402 startup. Called once per cycle; it NEVER waits.
 * st: 0 = send Shutdown, 1 = Switch on, 2 = Enable operation, 3 = ready.
 * During startup, the target is the actual position: without that, in CSP the axis jumps when enabled. */
static inline int start(drive_sim *d, int *st, int8_t mode)
{
    uint16_t state = d->sw & 0x006F;
    d->target = d->pos_actual;
    switch (*st) {
    case 0: d->cw = CW_SHUTDOWN;         if (state == 0x0021) *st = 1; break;
    case 1: d->cw = CW_SWITCH_ON;        if (state == 0x0023) *st = 2; break;
    case 2: d->cw = CW_ENABLE_OPERATION;
            if (state == 0x0027 && d->mode_in_use == mode) *st = 3;   /* and the mode confirmed */
            break;
    }
    return *st == 3;
}

/* One step of the stop: 0x0002 while the axis moves and 0x0000 only when it is still (100 ms without moving
 * more than 1 mrev). Once per cycle. Returns 1 when the drive gives no more torque, or is silent (sw = 0). */
typedef struct { int32_t pos; long still, cycles; } brake_on;   /* starts at zero */
static inline int brake(drive_sim *d, brake_on *f)
{
    uint16_t state = d->sw & 0x006F;
    int with_torque = state == 0x0027 || state == 0x0007 || (state & 0x004F) == 0x000F;
    if (!with_torque) {
        d->cw = d->sw ? CW_DISABLE_VOLTAGE : CW_QUICK_STOP;   /* no data: brake */
        *f = (brake_on){0};
        return 1;
    }
    f->still = labs((long)d->pos_actual - f->pos) <= MREV(1) ? f->still + 1 : 0;
    if (f->still == 0) f->pos = d->pos_actual;     /* it moved more than 1 mrev: new reference */
    d->cw = f->still >= MS(100) ? CW_DISABLE_VOLTAGE : CW_QUICK_STOP;
    if (f->still == MS(100))
        LOG("warning: still, with torque on, sw 0x%04X (is 0x605A 5 to 8?): sending 0x0000\n", d->sw);
    if (++f->cycles == MS(3000))
        LOG("warning: braking for 3 s and it does not stop: the emergency stop is needed\n");
    return 0;
}
#endif
