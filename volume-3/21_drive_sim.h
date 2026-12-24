/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_drive_sim.h - A SIMULATED CiA 402 servo, for testing applications without a motor or a bus.
 * Chapter 6. It imitates what a real drive does in each cycle: the state machine, the
 * delayed mode change, the set-point acknowledge in PP, the ramp that the drive builds in PP,
 * setpoint following in CSP, homing, the quick stop, and the faults. It does not
 * model the mechanics (inertia, current loop): the position follows the ideal setpoint.
 * The application writes the "RxPDO" fields and reads the "TxPDO" ones, as in the process image.
 */
#ifndef DRIVE_SIM_H
#define DRIVE_SIM_H
#include <math.h>
#include <stdint.h>
#include "21_cia402.h"

typedef struct {
    /* RxPDO: what the application writes in each cycle */
    uint16_t cw;          /* 0x6040 */
    int8_t   mode;        /* 0x6060 */
    int32_t  target;      /* 0x607A, user units */
    /* TxPDO: what the application reads in each cycle */
    uint16_t sw;          /* 0x6041 */
    int8_t   mode_in_use; /* 0x6061 */
    int32_t  pos_actual;  /* 0x6064 */
    int32_t  follow_err;  /* 0x60F4 */
    uint16_t error_code;  /* 0x603F */
    /* Parameters that the application changes by SDO */
    uint32_t profile_vel, profile_accel, following_window, max_vel;  /* 0x6081 0x6083 0x6065 0x6080 */
    uint32_t profile_decel, qs_decel;                         /* 0x6084 0x6085 */
    int16_t  homing_method;                                   /* 0x6098 */
    int16_t  qs_option;              /* 0x605A: 2 = brakes and lets go; 6 = brakes and keeps torque */
    /* Internal state of the drive (the application does not see it) */
    cia402_state state;
    uint16_t prev_cw;
    int      mode_wait;              /* cycles left until the requested mode takes effect */
    double   pos, vel;               /* actual position and velocity */
    double   pp_target;              /* the target that the drive took in PP */
    int      pp_running, pp_start, ack;
    int      homing;                 /* 0 nothing, 1 searching, 2 done */
    double   z_pulse;                /* where the physical homing reference is */
    int      ack_latency;            /* cycles between seeing bit 4 and starting to move */
    int      no_data;                /* initial cycles with the TxPDO at zero (Safe-Op) */
    long     cycle, fault_at_cycle;  /* fault_at_cycle > 0: injects a fault in that cycle */
    long     silent_at_cycle;        /* > 0: from that cycle on it neither reports nor receives (left Op) */
    double   dt;                     /* cycle, in seconds */
} drive_sim;

static inline void drive_init(drive_sim *d, double dt, double initial_pos)
{
    *d = (drive_sim){0};
    d->state = SWITCH_ON_DISABLED;   /* this is how a drive starts after Init -> Op */
    d->dt = dt;
    d->pos = initial_pos;            /* where the axis was left: it does not have to be 0 */
    d->profile_vel = 1000; d->profile_accel = d->profile_decel = 10000; d->following_window = 2000;
    d->qs_decel = 80000;             /* the quick stop ramp, 0x6085 */
    d->qs_option = 2;                /* the default value given by CiA 402 */
    d->max_vel = 100000;             /* the 0x6080 limit, in units/s for simplicity */
    d->ack_latency = 8;              /* 2 ms between the acknowledge and the start */
    d->no_data = 4;
    d->z_pulse = -3000;
}

/* SDO write. Returns 0 or the abort code, like a real drive. */
static inline uint32_t drive_sdo_write(drive_sim *d, uint16_t idx, uint8_t sub,
                                       int64_t value, int bytes)
{
    (void)sub;
    switch (idx) {
    case OD_PROFILE_VEL: case OD_PROFILE_ACCEL: case OD_FOLLOWING_WINDOW: case OD_QS_DECEL:
    case OD_PROFILE_DECEL:
        if (bytes != 4) return 0x06070010;            /* the length does not match the type */
        if (idx == OD_PROFILE_DECEL)    d->profile_decel    = (uint32_t)value;
        if (idx == OD_PROFILE_VEL)      d->profile_vel      = (uint32_t)value;
        if (idx == OD_PROFILE_ACCEL)    d->profile_accel    = (uint32_t)value;
        if (idx == OD_FOLLOWING_WINDOW) d->following_window = (uint32_t)value;
        if (idx == OD_QS_DECEL)         d->qs_decel         = (uint32_t)value;
        return 0;
    case OD_QS_OPTION:
        if (bytes != 2) return 0x06070010;
        if (value != 2 && value != 6) return 0x06090030;   /* the two that the simulator imitates */
        d->qs_option = (int16_t)value; return 0;
    case OD_HOMING_METHOD:
        /* Imitates a real firmware: the standard and the ESI say 1 byte, the drive demands 2 (section 6.8). */
        if (bytes != 2) return 0x06090030;            /* "value out of range" */
        d->homing_method = (int16_t)value;
        return 0;
    case OD_MODE:
        if (bytes != 1) return 0x06070010;
        d->mode = (int8_t)value; return 0;
    }
    return 0x06020000;                                /* the object does not exist */
}

static inline void drive_fault(drive_sim *d, uint16_t code)
{
    d->state = FAULT; d->error_code = code;
    d->vel = 0; d->pp_running = 0; d->homing = 0;     /* ideal braking, and no torque    */
}

/* One cycle of the drive: receives the RxPDO, advances one step, and leaves the TxPDO ready. */
static inline void drive_cycle(drive_sim *d)
{
    d->cycle++;
    int silent = d->silent_at_cycle && d->cycle >= d->silent_at_cycle;
    uint16_t cw = silent ? CW_QUICK_STOP : d->cw;     /* no network: brakes on its own, as with 0x6007 = 3 */
    int edge4 = (cw & 0x0010) && !(d->prev_cw & 0x0010);
    int edge7 = (cw & 0x0080) && !(d->prev_cw & 0x0080);
    d->prev_cw = cw;

    if (d->fault_at_cycle && d->cycle == d->fault_at_cycle && d->state == OPERATION_ENABLED)
        drive_fault(d, 0x2310);                       /* "continuous overcurrent" */

    /* The state machine: each command is recognized by a mask from the standard. */
    cia402_state before = d->state;
    switch (d->state) {
    case SWITCH_ON_DISABLED:
        if ((cw & 0x87) == 0x06)      d->state = READY_TO_SWITCH_ON; /* Shutdown            */
        break;
    case READY_TO_SWITCH_ON:
        if ((cw & 0x8F) == 0x07)      d->state = SWITCHED_ON;        /* Switch on           */
        else if (!(cw & 0x80) && (cw & 0x06) != 0x06) d->state = SWITCH_ON_DISABLED;  /* 0x0000 or 0x0002 */
        break;
    case SWITCHED_ON:
        if ((cw & 0x8F) == 0x0F)      d->state = OPERATION_ENABLED;  /* Enable operation    */
        else if ((cw & 0x87) == 0x06) d->state = READY_TO_SWITCH_ON;
        else if (!(cw & 0x80) && (cw & 0x06) != 0x06) d->state = SWITCH_ON_DISABLED;  /* same */
        break;
    case OPERATION_ENABLED:
        if ((cw & 0x8F) == 0x07)      d->state = SWITCHED_ON;        /* Disable operation   */
        else if ((cw & 0x87) == 0x06) d->state = READY_TO_SWITCH_ON;
        else if ((cw & 0x82) == 0x00) d->state = SWITCH_ON_DISABLED;
        else if ((cw & 0x86) == 0x02) d->state = QUICK_STOP_ACTIVE;  /* Quick stop          */
        break;
    case QUICK_STOP_ACTIVE:
        if ((cw & 0x82) == 0x00)      d->state = SWITCH_ON_DISABLED;
        break;
    case FAULT:
        if (edge7) { d->state = SWITCH_ON_DISABLED; d->error_code = 0; }  /* only the EDGE */
        break;
    default:
        break;
    }
    if (d->state == OPERATION_ENABLED && before != OPERATION_ENABLED) {
        d->pp_target = d->pos;                        /* in PP, it stays where it is */
        d->pp_running = 0; d->vel = 0; d->homing = 0;
    }

    /* The requested mode takes effect a few cycles later: until then, the old one rules. */
    if (d->mode != d->mode_in_use) {
        if (d->mode_wait == 0) d->mode_wait = 3;
        else if (--d->mode_wait == 0) {
            d->mode_in_use = d->mode; d->pp_running = 0; d->homing = 0; d->vel = 0;
            d->pp_target = d->pos;
        }
    }

    int enabled = (d->state == OPERATION_ENABLED);
    if (enabled && d->mode_in_use == MODE_PP) {
        if (edge4) {                                  /* takes the target of the cycle with the EDGE */
            d->ack = 1; d->pp_target = d->target; d->pp_start = d->ack_latency;
        }
        if (!(cw & 0x0010)) d->ack = 0;               /* the acknowledge drops when bit 4 drops */
        if (d->pp_start > 0 && --d->pp_start == 0) d->pp_running = 1;  /* starts later */
        if (d->pp_running) {                          /* the drive builds the trapezoidal ramp */
            double v_max = d->profile_vel < d->max_vel ? d->profile_vel : d->max_vel; /* 0x6080 clips */
            double missing = d->pp_target - d->pos, s = missing >= 0 ? 1.0 : -1.0;
            double v_goal = s * fmin(v_max, sqrt(2.0 * d->profile_decel * fabs(missing)));   /* uses 0x6084 */
            double a = s * d->vel >= 0 && fabs(v_goal) > fabs(d->vel) ? d->profile_accel : d->profile_decel;
            if (d->vel < v_goal) d->vel = fmin(d->vel + a * d->dt, v_goal);  /* accelerate... */
            else                 d->vel = fmax(d->vel - a * d->dt, v_goal);  /* ...or brake   */
            double step = d->vel * d->dt;
            if (fabs(step) >= fabs(missing) || fabs(missing) < 0.5) {     /* arrived */
                d->pos = d->pp_target; d->vel = 0; d->pp_running = 0;
            } else
                d->pos += step;
        }
    } else if (enabled && d->mode_in_use == MODE_CSP) {
        double error = d->target - d->pos;            /* the position stayed at the previous setpoint */
        if (fabs(error) > d->following_window) drive_fault(d, 0x8611);  /* "following error" */
        else { d->vel = error / d->dt; d->pos = d->target; }
    } else if (enabled && d->mode_in_use == MODE_HM) {
        if (edge4 && d->homing == 0) d->homing = 1;
        if (d->homing == 1) {                         /* turns in the negative direction to the Z pulse */
            d->vel = -20000.0; d->pos += d->vel * d->dt;
            if (d->pos <= d->z_pulse) { d->pos = 0; d->vel = 0; d->homing = 2; }  /* that defines zero */
        }
    }

    /* The quick stop brakes with 0x6085. Once still, 0x605A = 2 removes the torque; 6 keeps it. */
    if (d->state == QUICK_STOP_ACTIVE) {
        double dv = d->qs_decel * d->dt;
        d->vel = fabs(d->vel) <= dv ? 0 : d->vel - (d->vel > 0 ? dv : -dv);
        d->pos += d->vel * d->dt;
        if (d->vel == 0 && d->qs_option == 2) d->state = SWITCH_ON_DISABLED;
    } else if (d->state != OPERATION_ENABLED) d->vel = 0;   /* no torque: the simulator leaves it still */

    /* The TxPDO. Bits 4 (voltage) and 9 (remote) stay at 1, as in a real drive.            */
    static const uint16_t base[] = { 0x0000, 0x0040, 0x0021, 0x0023, 0x0027, 0x0007, 0x000F, 0x0008, 0 };
    uint16_t sw = base[d->state] | 0x0010 | SW_REMOTE;
    if (d->state == OPERATION_ENABLED && d->mode_in_use == MODE_PP) {
        if (!d->pp_running) sw |= SW_TARGET_REACHED;  /* stays at 1 until it starts */
        if (d->ack) sw |= SW_BIT12;
    } else if (d->state == OPERATION_ENABLED && d->mode_in_use == MODE_HM) {
        if (d->homing == 2) sw |= SW_TARGET_REACHED | SW_BIT12;
    } else if (d->state == OPERATION_ENABLED && d->mode_in_use == MODE_CSP) {
        sw |= SW_BIT12;                               /* CSP: "following the setpoint" */
    }
    d->sw = d->no_data > 0 || silent ? 0 : sw;        /* with no valid data, the TxPDO stays at 0 */
    if (d->no_data > 0) d->no_data--;
    d->pos_actual = (int32_t)lround(d->pos);
    d->follow_err = d->target - d->pos_actual;        /* simplified: 0x60F4 is 0x6062 - 0x6064 */
}
#endif
