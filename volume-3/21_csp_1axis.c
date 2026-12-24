/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_csp_1axis.c - Cyclic Synchronous Position (CSP) for one axis: the application builds the ramp.
 * Chapter 6, section 6.6.
 *   gcc -std=c11 -Wall -Wextra -O2 21_csp_1axis.c -o 21_csp_1axis -lm
 *   ./21_csp_1axis               trapezoidal ramp from 0 to 1500 mrev and back
 *   ./21_csp_1axis jump          sends the target all at once, with no ramp
 *   ./21_csp_1axis no-copy       does not copy the actual position to the target during startup
 * The last two repeat a mistake on purpose: on a real motor, the axis may move before the drive
 * goes into fault. The whole program is for the simulator: it enables and moves as soon as it runs.
 * It ends on a fault, or if the drive stops reporting, is not enabled within 1 s, or disables itself;
 * in those cases it exits with 1.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "21_app_common.h"

/* Trapezoidal generator in integer arithmetic. Everything in micro-revolutions (µrev = mrev x 1000)
 * so that the rounding of each cycle does not add up: with whole mrev, 0.45 mrev per cycle would
 * be rounded to 0 or to 1 and the profile would come out distorted. */
typedef struct { int64_t pos, vel; } profile;       /* µrev and µrev/s */
#define DT_US          CYCLE_US
#define MAX_STEP_UREV  2000                         /* safety cap: 2 mrev per cycle */

/* Moves one cycle toward 'dest'. Returns 1 when it has arrived. vmax in µrev/s, accel in µrev/s^2. */
static int profile_step(profile *p, int64_t dest, int64_t vmax, int64_t accel)
{
    int64_t missing = dest - p->pos;
    int64_t dv = accel * DT_US / 1000000;            /* how much the velocity changes in one cycle */
    int64_t braking = p->vel * p->vel / (2 * accel); /* distance to brake from vel: v^2/2a */
    int64_t s = missing >= 0 ? 1 : -1;
    if (llabs(missing) <= braking)                  /* time to brake */
        p->vel -= (p->vel > 0 ? 1 : -1) * (llabs(p->vel) < dv ? llabs(p->vel) : dv);
    else if (llabs(p->vel) < vmax)                  /* if not, accelerate up to cruising velocity */
        p->vel += s * dv;
    if (llabs(p->vel) > vmax) p->vel = s * vmax;
    int64_t step = p->vel * DT_US / 1000000;
    if (llabs(step) > MAX_STEP_UREV) step = (step > 0 ? 1 : -1) * MAX_STEP_UREV;
    p->pos += step;
    if (llabs(dest - p->pos) <= 1000 && llabs(p->vel) <= dv) {  /* within 1 mrev and almost still */
        p->pos = dest; p->vel = 0;
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *variant = argc > 1 ? argv[1] : "";
    drive_sim d;
    drive_init(&d, CYCLE_US / 1e6, 4321);           /* the axis was left at 4321 units */
    int st = 0, segment = 0, has_origin = 0, got_data = 0, code = 0;
    int32_t origin = 0;
    long t0 = 0;
    profile p = {0, 0};
    static const int64_t DEST_MREV[] = { 1500, 0 };

    for (g_cycle = 0; g_cycle < 40000; g_cycle++) {
        uint16_t sw = d.sw;
        if ((sw == 0 && got_data) || (st < 3 && g_cycle > MS(1000))) {
            LOG("%s: quick stop\n", sw ? "not enabled within 1 s" : "no data from the drive");
            d.cw = CW_QUICK_STOP; drive_cycle(&d); code = 1;         /* the last command: brake */
            break;
        }
        if (sw != 0) {
            got_data = 1;
            d.mode = MODE_CSP;
            if (sw & SW_FAULT) {
                LOG("FAULT: 0x603F = 0x%04X, setpoint %d, position %d, error %d units\n",
                    d.error_code, d.target, d.pos_actual, d.target - d.pos_actual);
                code = 1; break;
            }
            if (st == 3 && (sw & 0x006F) != 0x0027) {                /* STO, for example: exits with 1 */
                LOG("the drive disabled itself: sw 0x%04X, position %d\n", sw, d.pos_actual);
                d.cw = CW_QUICK_STOP; drive_cycle(&d); code = 1; break;        /* if still moving, brake */
            }
            if (st < 3) {
                start(&d, &st, MODE_CSP);
                if (strcmp(variant, "no-copy") == 0) d.target = 0;        /* the mistake on purpose */
                if (st == 3) { origin = d.pos_actual; has_origin = 1; t0 = g_cycle + 1;
                               LOG("Operation Enabled in CSP, origin %d\n", origin); }
            } else if (has_origin && segment < 2) {
                int64_t dest = DEST_MREV[segment] * 1000;            /* to µrev */
                int arrived;
                if (strcmp(variant, "jump") == 0) { p.pos = dest; arrived = 1; }   /* no ramp */
                else arrived = profile_step(&p, dest, 1800 * 1000, 8000 * 1000); /* mrev: 1800/s, 8000/s^2 */
                d.target = origin + (int32_t)(p.pos * UNITS_PER_REV / 1000000); /* µrev -> units */
                d.cw = CW_ENABLE_OPERATION;                          /* in CSP there are no pulses */
                if (arrived) {
                    LOG("segment %d: reached %lld mrev in %ld cycles (%.3f s)\n", segment,
                        (long long)DEST_MREV[segment], g_cycle - t0 + 1, (g_cycle - t0 + 1) * CYCLE_US / 1e6);
                    segment++; t0 = g_cycle + 1;
                }
            } else
                d.cw = CW_ENABLE_OPERATION;                          /* still at the last point */
        }
        drive_cycle(&d);
    }
    LOG("end: sw 0x%04X, position %d (origin %d)\n", d.sw, d.pos_actual, origin);
    return code;
}
