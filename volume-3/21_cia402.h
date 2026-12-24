/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_cia402.h - CiA 402 constants and decoding of the statusword.
 * Chapter 6. No dependencies: used by 21_states.c and the servo simulator.
 */
#ifndef CIA402_H
#define CIA402_H
#include <stdint.h>

/* Profile objects used in the chapter (index; the subindex is 0 unless stated otherwise). */
#define OD_ERROR_CODE       0x603F   /* U16, input: code of the last fault                  */
#define OD_CONTROLWORD      0x6040   /* U16, output: the commands                           */
#define OD_STATUSWORD       0x6041   /* U16, input: the state and the flags                 */
#define OD_MODE             0x6060   /* S8,  output: the requested mode                     */
#define OD_MODE_IN_USE      0x6061   /* S8,  input: the mode the drive is really in         */
#define OD_POS_ACTUAL       0x6064   /* S32, input: where it is, in user units              */
#define OD_FOLLOWING_WINDOW 0x6065   /* U32: following error tolerated                      */
#define OD_TARGET_POS       0x607A   /* S32, output: where to go                            */
#define OD_QS_OPTION        0x605A   /* S16: how the quick stop brakes and where it ends    */
#define OD_PROFILE_VEL      0x6081   /* U32: cruising velocity in PP (units/s)              */
#define OD_PROFILE_ACCEL    0x6083   /* U32: acceleration in PP (units/s^2)                 */
#define OD_PROFILE_DECEL    0x6084   /* U32: deceleration in PP (units/s^2)                 */
#define OD_QS_DECEL         0x6085   /* U32: quick stop deceleration                        */
#define OD_HOMING_METHOD    0x6098   /* S8 by the standard; see the pitfall in section 6.8  */

/* Controlword: the commands of the state machine (section 6.2). */
#define CW_DISABLE_VOLTAGE      0x0000  /* cuts torque, no braking: only with the axis still */
#define CW_SHUTDOWN             0x0006  /* to Ready to Switch On                             */
#define CW_SWITCH_ON            0x0007  /* to Switched On                                    */
#define CW_ENABLE_OPERATION     0x000F  /* to Operation Enabled: the motor has torque        */
#define CW_QUICK_STOP           0x0002  /* bit 2 at 0: brakes with the 0x6085 ramp           */
#define CW_FAULT_RESET          0x0080  /* bit 7: the 0->1 EDGE clears the fault             */
#define CW_BIT_NEW_SETPOINT     0x0010  /* bit 4: PP new set-point / HM start                */
#define CW_BIT_CHANGE_NOW       0x0020  /* bit 5: PP change set immediately                  */

/* Statusword: individual bits. */
#define SW_FAULT            0x0008   /* bit 3                                                */
#define SW_SWITCH_ON_DISAB  0x0040   /* bit 6                                                */
#define SW_REMOTE           0x0200   /* bit 9: the drive accepts the controlword             */
#define SW_TARGET_REACHED   0x0400   /* bit 10: target reached                               */
#define SW_BIT12            0x1000   /* bit 12: PP set-point acknowledge; HM homing attained */
#define SW_BIT13            0x2000   /* bit 13: PP following error; HM homing error          */

/* Modes of operation (0x6060 / 0x6061). */
#define MODE_PP   1   /* Profile Position: the drive builds the ramp      */
#define MODE_PV   3   /* Profile Velocity                                  */
#define MODE_PT   4   /* Profile Torque                                    */
#define MODE_HM   6   /* Homing                                            */
#define MODE_CSP  8   /* Cyclic Synchronous Position: the app builds the ramp */
#define MODE_CSV  9   /* Cyclic Synchronous Velocity                       */
#define MODE_CST 10   /* Cyclic Synchronous Torque                         */

/* The eight states of the standard. */
typedef enum { NOT_READY, SWITCH_ON_DISABLED, READY_TO_SWITCH_ON, SWITCHED_ON,
               OPERATION_ENABLED, QUICK_STOP_ACTIVE, FAULT_REACTION_ACTIVE, FAULT,
               UNKNOWN_STATE } cia402_state;

static const char *const CIA402_NAME[] = {
    "Not Ready to Switch On", "Switch On Disabled", "Ready to Switch On", "Switched On",
    "Operation Enabled", "Quick Stop Active", "Fault Reaction Active", "Fault", "(invalid pattern)" };

/* The state comes from 6 bits (0, 1, 2, 3, 5, and 6). Four states are recognized with the mask
 * 0x006F; the other four ignore bit 5 and use 0x004F. This is the table of the standard. */
static inline cia402_state cia402_decode(uint16_t sw)
{
    switch (sw & 0x004F) {
    case 0x0000: return NOT_READY;
    case 0x0040: return SWITCH_ON_DISABLED;
    case 0x000F: return FAULT_REACTION_ACTIVE;
    case 0x0008: return FAULT;
    }
    switch (sw & 0x006F) {
    case 0x0021: return READY_TO_SWITCH_ON;
    case 0x0023: return SWITCHED_ON;
    case 0x0027: return OPERATION_ENABLED;
    case 0x0007: return QUICK_STOP_ACTIVE;
    }
    return UNKNOWN_STATE;
}

/* What to write in the controlword to move one step toward Operation Enabled. Knowing what comes
 * next is not the same as sending it: a person has to command enabling and clearing a fault.
 * In Quick Stop Active the motor is braking: hold 0x0002. Sending 0x0000 would remove the torque
 * halfway down the ramp; send it only with the axis still, which is up to whoever watches the position.
 * Returns -1 when there is nothing to send (wait), and otherwise the value to write. */
static inline int cia402_step_to_operation(cia402_state e)
{
    switch (e) {
    case SWITCH_ON_DISABLED: return CW_SHUTDOWN;           /* transition 2  */
    case READY_TO_SWITCH_ON: return CW_SWITCH_ON;          /* transition 3  */
    case SWITCHED_ON:        return CW_ENABLE_OPERATION;   /* transition 4  */
    case OPERATION_ENABLED:  return CW_ENABLE_OPERATION;   /* stay here     */
    case QUICK_STOP_ACTIVE:  return CW_QUICK_STOP;         /* hold the stop         */
    case FAULT:              return CW_FAULT_RESET;        /* transition 15: one PULSE */
    default:                 return -1;                    /* NOT_READY, fault reaction: wait */
    }
}
#endif
