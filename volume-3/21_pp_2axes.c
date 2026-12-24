/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_pp_2axes.c - Two axes: homing, and then coordinated Profile Position.
 * Chapter 6, section 6.7.
 *   gcc -std=c11 -Wall -Wextra -O2 21_pp_2axes.c -o 21_pp_2axes -lm
 *   ./21_pp_2axes                   both axes with the same profile
 *   ./21_pp_2axes different-profile axis 2 was left with other ramps (two SDOs that did not go through)
 *   ./21_pp_2axes fault             axis 2 goes into fault halfway through a movement
 *   ./21_pp_2axes fault-6           the same, and axis 1 was left with 0x605A = 6: it stops and does not let go
 *   ./21_pp_2axes no-data           axis 2 stops reporting halfway through a movement
 * In each cycle the application writes the outputs of BOTH drives and then "the frame goes out":
 * both receive the target and bit 4 in the same cycle. If one axis faults, is disabled, stops
 * reporting, or takes too long, the other brakes with a ramp and the program ends without re-enabling:
 * a person commands that. It is for the simulator: it enables and moves as soon as it runs.
 */
#include <stdlib.h>
#include <string.h>
#include "21_app_common.h"

#define N 2
static drive_sim axis[N];
static int got_data[N];                            /* 1 once each drive has reported something valid */

static void configure(int different_profile)       /* what the app does in Pre-Op, by SDO */
{
    for (int k = 0; k < N; k++) {
        /* The homing method: first as the standard says (1 byte), then in 2 bytes. */
        uint32_t r = drive_sdo_write(&axis[k], OD_HOMING_METHOD, 0, 33, 1);
        printf("axis %d: 0x6098 <- 33 in 1 byte: %s", k + 1, r ? "" : "accepted\n");
        if (r) {
            printf("abort 0x%08X; ", r);
            r = drive_sdo_write(&axis[k], OD_HOMING_METHOD, 0, 33, 2);
            printf("in 2 bytes: %s\n", r ? "abort" : "accepted");
        }
        drive_sdo_write(&axis[k], OD_PROFILE_VEL, 0, MREV(800), 4);
        uint32_t accel = (different_profile && k == 1) ? MREV(2000) : MREV(4000);
        drive_sdo_write(&axis[k], OD_PROFILE_ACCEL, 0, accel, 4);
        drive_sdo_write(&axis[k], OD_PROFILE_DECEL, 0, accel, 4);        /* the braking ramp */
        drive_sdo_write(&axis[k], OD_QS_DECEL, 0, MREV(8000), 4);   /* the quick stop */
        drive_sdo_write(&axis[k], OD_QS_OPTION, 0, 2, 2);   /* and let it remove the torque at the end */
    }
}

/* Called in each cycle. Returns 1 if both axes have to brake. */
static int something_wrong(const int st[N], long in_step)
{
    int bad = 0;
    for (int k = 0; k < N; k++) {
        uint16_t sw = axis[k].sw;
        if (sw == 0) {                              /* before the first data, just wait */
            if (got_data[k]) { LOG("axis %d: stopped reporting\n", k + 1); bad = 1; }
        } else if (sw & SW_FAULT) {
            LOG("axis %d: FAULT, 0x603F = 0x%04X, pos %d\n", k + 1, axis[k].error_code, axis[k].pos_actual);
            bad = 1;
        } else if (st[k] == 3 && (sw & 0x006F) != 0x0027) {
            LOG("axis %d: it disabled itself, sw 0x%04X\n", k + 1, sw); bad = 1;
        }
    }
    if (!bad && in_step > MS(3000)) { LOG("the step ran out of time\n"); bad = 1; }
    return bad;
}

int main(int argc, char **argv)
{
    int different_profile = argc > 1 && strcmp(argv[1], "different-profile") == 0;
    drive_init(&axis[0], CYCLE_US / 1e6, 1500);        /* each axis was left in its own place...   */
    drive_init(&axis[1], CYCLE_US / 1e6, 2200);
    axis[0].z_pulse = -1800; axis[1].z_pulse = -2600;  /* ...and so was its physical reference */
    axis[1].ack_latency = 12;                          /* axis 2 takes longer to start            */
    if (argc > 1 && strncmp(argv[1], "fault", 5) == 0) axis[1].fault_at_cycle = 12000;
    if (argc > 1 && strcmp(argv[1], "no-data") == 0) axis[1].silent_at_cycle = 12000;
    configure(different_profile);
    if (argc > 1 && strcmp(argv[1], "fault-6") == 0) axis[0].qs_option = 6;   /* an SDO that failed */

    static const int32_t POINTS[] = { 500, -500, 1000, 0 };   /* mrev, the same for both */
    int st[N] = {0}, seq = 0, prev_seq = 0, i = 0;
    long in_step = 0, t_pulse = 0, t_ack[N] = {0}, t_arr[N] = {0};
    int armed[N] = {0};
    brake_on br[N] = {{0}};

    for (g_cycle = 0; g_cycle < 60000 && seq < 7; g_cycle++) {
        int ready = 1;
        for (int k = 0; k < N; k++) { if (axis[k].sw) got_data[k] = 1; ready &= got_data[k]; }
        in_step = (seq == prev_seq) ? in_step + 1 : 0;   /* how long it has been in this step */
        prev_seq = seq;
        if (seq < 6 && something_wrong(st, in_step)) { LOG("braking both axes\n"); seq = 6; }
        if (ready || seq == 6) switch (seq) {
        case 0:                                     /* enable both, in homing mode */
            for (int k = 0; k < N; k++) { axis[k].mode = MODE_HM; start(&axis[k], &st[k], MODE_HM); }
            if (st[0] == 3 && st[1] == 3) { LOG("both in Operation Enabled, mode 6\n"); seq = 1; }
            break;
        case 1:                                     /* start homing: bit 4 on both */
            for (int k = 0; k < N; k++) axis[k].cw = 0x001F;
            if ((axis[0].sw & axis[1].sw & (SW_BIT12 | SW_TARGET_REACHED)) == (SW_BIT12 | SW_TARGET_REACHED)) {
                LOG("homing finished on both: pos %d and %d\n", axis[0].pos_actual, axis[1].pos_actual);
                seq = 2;
            }
            break;
        case 2:                                     /* switch to PP and confirm it in 0x6061 */
            for (int k = 0; k < N; k++) {
                axis[k].mode = MODE_PP; axis[k].cw = CW_ENABLE_OPERATION; axis[k].target = axis[k].pos_actual;
            }
            if (axis[0].mode_in_use == MODE_PP && axis[1].mode_in_use == MODE_PP) {
                LOG("both in PP\n"); seq = 3;
            }
            break;
        case 3:                                     /* the same target and the pulse, in the SAME frame */
            if (i == 4) { seq = 7; break; }           /* finished */
            for (int k = 0; k < N; k++) {
                axis[k].target = MREV(POINTS[i]); axis[k].cw = 0x003F;
                t_ack[k] = t_arr[k] = -1; armed[k] = 0;
            }
            t_pulse = g_cycle; seq = 4;
            break;
        case 4:                                     /* bit 4 drops only with the acknowledge of BOTH */
            for (int k = 0; k < N; k++) {
                if ((axis[k].sw & SW_BIT12) && t_ack[k] < 0) t_ack[k] = g_cycle - t_pulse;
            }
            if (t_ack[0] >= 0 && t_ack[1] >= 0) {
                for (int k = 0; k < N; k++) axis[k].cw = CW_ENABLE_OPERATION;
                seq = 5;
            }
            break;
        case 5:                                     /* wait for both to arrive */
            for (int k = 0; k < N; k++) {
                if (!(axis[k].sw & SW_TARGET_REACHED)) armed[k] = 1;
                if (armed[k] && (axis[k].sw & SW_TARGET_REACHED) && t_arr[k] < 0) t_arr[k] = g_cycle - t_pulse;
            }
            if (t_arr[0] >= 0 && t_arr[1] >= 0) {
                LOG("point %5d mrev: ack %ld/%ld cycles, arrival %ld/%ld cycles, difference %ld cycles\n",
                    POINTS[i], t_ack[0], t_ack[1], t_arr[0], t_arr[1], labs(t_arr[0] - t_arr[1]));
                i++; seq = 3;
            }
            break;
        case 6: {                                   /* brake with a ramp; no torque, no re-enabling */
            int finished = 0;
            for (int k = 0; k < N; k++) finished += brake(&axis[k], &br[k]);
            if (finished < N) break;
            for (int k = 0; k < N; k++) {
                if (axis[k].sw) LOG("axis %d: torque off, pos %d\n", k + 1, axis[k].pos_actual);
                else            LOG("axis %d: no data, it may still be moving\n", k + 1);
            }
            LOG("waiting for a command from a person\n");
            seq = 8;
            break;
        }
        }
        for (int k = 0; k < N; k++) drive_cycle(&axis[k]);   /* the frame goes out */
    }
    return seq == 7 ? 0 : 1;
}
