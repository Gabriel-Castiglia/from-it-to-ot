/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_pp_1axis.c - Profile Position (PP) application for one axis, against the simulated servo.
 * Chapter 6, section 6.5.
 *   gcc -std=c11 -Wall -Wextra -O2 21_pp_1axis.c -o 21_pp_1axis -lm
 *   ./21_pp_1axis             the correct application
 *   ./21_pp_1axis naive       without "arming" bit 10: it believes it arrives before it leaves
 *   ./21_pp_1axis no-arrival  short travel limit and 0x605A = 6: it stops, and the drive does not let go
 *   ./21_pp_1axis no-data     the drive stops reporting in the middle of a movement
 * app_cycle() has the shape of the cycle function of a real application: the MainDevice calls
 * it every 250 µs; inside there are no loops and no waits, only a chain of ifs that writes the
 * outputs and returns. helper() plays the part of the helper thread that sends the SDOs (here it
 * is called every 20 ms from the same loop, so that the run is reproducible).
 * Enabling, moving, and clearing a fault are three commands from a person, and none implies another. This
 * is the logic of the application, tested against a simulator: it does not replace the emergency stop.
 */
#include <stdlib.h>
#include <string.h>
#include "21_app_common.h"

typedef struct { int phase; int32_t mrev; } point;
static const point POINTS[] = { {0, 250}, {0, 0}, {0, -250}, {0, 0},     /* phase 0: gentle */
                                {1, 1000}, {1, -1000}, {1, 0} };         /* phase 1: fast   */
#define NPOINTS (int)(sizeof POINTS / sizeof POINTS[0])
static const uint32_t PHASE_VEL[]   = { 400, 1200 };    /* mrev/s   */
static const uint32_t PHASE_ACCEL[] = { 2000, 6000 };   /* mrev/s^2, speeding up and slowing down */
#define LIMIT_MREV 3000                                 /* first tests: nothing goes beyond 3 revolutions */

/* The "notes" between the cycle and the helper (section 6.5): each variable has a single writer
 * per direction, so no mutex is needed. */
static volatile int g_phase_requested = -1, g_phase_applied = -1, g_request_pending = 0;
static int g_naive;
static long g_travel_limit = MS(3000);

/* THE OPERATOR'S COMMAND WOULD GO HERE: a button or a screen. In the simulation, each command arrives
 * in a fixed cycle. With a real motor, do not write cycles here: the axis would move on its own. */
typedef enum { NONE, ENABLE, MOVE, RESET } command;
static command operator_command(void)
{
    static const struct { long cycle; command o; } SCRIPT[] = {
        {5, ENABLE}, {400, MOVE},                             /* the startup               */
        {19000, RESET}, {23000, ENABLE}, {27000, MOVE} };     /* after the simulated fault */
    for (size_t k = 0; k < sizeof SCRIPT / sizeof SCRIPT[0]; k++)
        if (SCRIPT[k].cycle == g_cycle) return SCRIPT[k].o;
    return NONE;
}

/* What is allowed now: 0 = nothing, 1 = having torque, 2 = moving. It only goes up with a command. */
static int g_permission, g_stopping;
static brake_on g_brake;

static void stop(drive_sim *d, const char *reason)    /* brakes with a ramp and goes back to waiting */
{
    LOG("%s: quick stop\n", reason);
    g_permission = 0; g_stopping = 1; g_brake = (brake_on){0}; d->cw = CW_QUICK_STOP;
}

static void helper(drive_sim *d)              /* the helper thread: it can take as long as it wants */
{
    if (!g_request_pending) return;
    int f = g_phase_requested;
    uint32_t r1 = drive_sdo_write(d, OD_PROFILE_VEL,   0, MREV(PHASE_VEL[f]),   4);
    uint32_t r2 = drive_sdo_write(d, OD_PROFILE_ACCEL, 0, MREV(PHASE_ACCEL[f]), 4);
    uint32_t r3 = drive_sdo_write(d, OD_PROFILE_DECEL, 0, MREV(PHASE_ACCEL[f]), 4);   /* for braking */
    if (r1 == 0 && r2 == 0 && r3 == 0) g_phase_applied = f;   /* only if all three went through */
    LOG("helper: phase %d -> 0x6081 = %u, 0x6083 = %u units\n", f,
        (unsigned)MREV(PHASE_VEL[f]), (unsigned)MREV(PHASE_ACCEL[f]));
    g_request_pending = 0;                            /* handled, whether it went well or not */
}

static void app_cycle(drive_sim *d)
{
    static int st, mov, i, in_fault, armed, has_origin, got_data;
    static int32_t origin;                        /* the position when enabled for the first time */
    static long settle, start_left, ack_left, travel_left, pause_time, t_departure;
    uint16_t sw = d->sw;
    int32_t pos = d->pos_actual;
    command o = operator_command();

    if (sw == 0) {                                /* 1. no valid data                    */
        if (!got_data) return;                    /*    none has arrived yet             */
        if (!g_stopping) stop(d, "the drive stopped reporting");   /* it was coming and it stopped */
        g_permission = 0; d->cw = CW_QUICK_STOP;
        return;
    }
    got_data = 1;
    d->mode = MODE_PP;                            /* 2. the mode, in each cycle          */

    if (sw & SW_FAULT) {                          /* 3. fault: record it and wait for the command */
        if (!in_fault) LOG("FAULT: sw 0x%04X, 0x603F = 0x%04X, pos %d\n", sw, d->error_code, pos);
        in_fault = 1; g_permission = g_stopping = 0;
        if (o == RESET) LOG("command: fault reset\n");
        d->cw = (sw & 0x004F) == 0x000F ? CW_QUICK_STOP          /* still braking for the fault  */
              : (o == RESET) ? CW_FAULT_RESET : CW_DISABLE_VOLTAGE;    /* one pulse per command */
        d->target = pos;
        return;
    }
    if (in_fault) { LOG("fault cleared: the axis is still not enabled\n"); in_fault = 0; }
    if (g_permission == 0) {                      /* 4. no permission: brake and, once still, no torque */
        d->target = pos; st = 0; mov = 0;
        if (!brake(d, &g_brake)) return;
        if (g_stopping) { LOG("torque off, pos %d: waiting for the enable command\n", pos); g_stopping = 0; }
        if (o != ENABLE) return;
        LOG("command: enable\n"); g_permission = 1; start_left = MS(1000);
    }
    if (st < 3) {                                 /* 5. CiA 402 startup, with a time limit */
        if (start(d, &st, MODE_PP)) {
            if (!has_origin) { origin = pos; has_origin = 1; }
            LOG("Operation Enabled in PP, pos %d (origin %d)\n", pos, origin);
            settle = MS(150);
        } else if (--start_left <= 0) stop(d, "not enabled within 1 s");
        return;
    }
    /* 6. it is no longer enabled and nobody asked for that */
    if ((sw & 0x006F) != 0x0027) { stop(d, "it disabled itself (STO, power)"); return; }
    if (o == MOVE && g_permission == 1) { LOG("command: move\n"); g_permission = 2; }
    /* 7. just enabled, no move command yet, or already finished: still, with torque */
    if (settle > 0) { settle--; d->cw = CW_ENABLE_OPERATION; d->target = pos; return; }
    if (g_permission < 2 || i >= NPOINTS) { d->cw = CW_ENABLE_OPERATION; return; }

    int32_t target = origin + MREV(POINTS[i].mrev);
    switch (mov) {                                /* 8. the movement                      */
    case 0:
        if (abs(POINTS[i].mrev) > LIMIT_MREV) {   /* beyond ±3 revolutions from the origin: skip it */
            LOG("target %d mrev out of range: skipped\n", POINTS[i].mrev);
            d->cw = CW_ENABLE_OPERATION; i++; return;
        }
        /* request the profile of the phase, if needed */
        if (g_phase_applied != POINTS[i].phase) {
            if (!g_request_pending) { g_phase_requested = POINTS[i].phase; g_request_pending = 1; }
            d->cw = CW_ENABLE_OPERATION;          /* meanwhile, still where it is */
            return;
        }
        if (abs(target - pos) <= MREV(1)) { mov = 3; pause_time = MS(400); break; }  /* already there */
        d->target = target;                       /* target and bit 4 in the SAME call */
        d->cw = CW_ENABLE_OPERATION | CW_BIT_NEW_SETPOINT | CW_BIT_CHANGE_NOW;   /* 0x003F */
        ack_left = MS(100); t_departure = g_cycle; mov = 1;
        break;
    case 1:                                       /* bit 4 high until the acknowledge is seen (bit 12) */
        d->target = target; d->cw = 0x003F;
        if ((sw & SW_BIT12) || --ack_left <= 0) {
            if (!(sw & SW_BIT12)) LOG("warning: the drive did not show bit 12\n");
            travel_left = g_travel_limit; armed = g_naive; mov = 2;
        }
        break;
    case 2:                                       /* bit 4 low; wait for the arrival (bit 10) */
        d->target = target; d->cw = CW_ENABLE_OPERATION;
        if (!(sw & SW_TARGET_REACHED)) armed = 1; /* first, see bit 10 at 0 */
        if (armed && (sw & SW_TARGET_REACHED)) {
            LOG("reached %5d mrev (pos %6d) in %ld cycles\n",
                POINTS[i].mrev, pos - origin, g_cycle - t_departure);
            mov = 3; pause_time = MS(400);
        } else if (--travel_left <= 0) stop(d, "it did not arrive in time");
        break;
    case 3:                                       /* pause at the target */
        d->target = target; d->cw = CW_ENABLE_OPERATION;
        if (--pause_time <= 0) { i++; mov = 0; }
        break;
    }
}

int main(int argc, char **argv)
{
    drive_sim d;
    drive_init(&d, CYCLE_US / 1e6, 12345);        /* the axis starts at 12345, not at 0 */
    g_naive = (argc > 1 && strcmp(argv[1], "naive") == 0);
    if (argc == 1) d.fault_at_cycle = 15000;      /* a fault at 3.75 s */
    if (argc > 1 && strcmp(argv[1], "no-arrival") == 0) { g_travel_limit = MS(300); d.qs_option = 6; }
    if (argc > 1 && strcmp(argv[1], "no-data") == 0) d.silent_at_cycle = 2000;
    for (g_cycle = 0; g_cycle < 56000; g_cycle++) {   /* 14 s */
        app_cycle(&d);                            /* the application writes the RxPDO     */
        drive_cycle(&d);                          /* the frame: the drive processes it    */
        if (g_cycle % MS(20) == 0) helper(&d);    /* the helper thread, every 20 ms       */
    }
    LOG("end: sw 0x%04X, pos %d\n", d.sw, d.pos_actual);
    return 0;
}
