/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 21_units.c - User units of a CiA 402 servo: how many there are per revolution and what happens
 * if they are confused with encoder counts. Chapter 6, section 6.4.
 *   gcc -std=c11 -Wall -Wextra -O2 21_units.c -o 21_units
 *   ./21_units                       the values of a servo on a test bench (section 6.4)
 *   ./21_units ENC MOT SHAFT FEED SHAFT2 VMAX_RPM
 *        ENC = 0x608F:01 / 0x608F:02 (incr. per rev)   MOT/SHAFT = 0x6091:01 / 0x6091:02
 *        FEED/SHAFT2 = 0x6092:01 / 0x6092:02           VMAX_RPM  = 0x6080 (rpm)
 */
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv)
{
    /* Read by SDO from a real servo: 2^27 encoder, 36000:1 gear, 2^27 feed. */
    double enc = 134217728, mot = 36000, shaft = 1, feed = 134217728, shaft2 = 1, vmax_rpm = 7150;
    if (argc == 7) {
        enc = atof(argv[1]); mot = atof(argv[2]); shaft = atof(argv[3]);
        feed = atof(argv[4]); shaft2 = atof(argv[5]); vmax_rpm = atof(argv[6]);
    }
    /* Gear ratio    = motor revolutions / output shaft revolutions (0x6091).
     * Feed constant = user units / output shaft revolution (0x6092).
     * => units per MOTOR revolution = feed / gear.                                       */
    double gear = mot / shaft;
    double units_per_rev = (feed / shaft2) / gear;
    printf("encoder 0x608F      : %.0f increments per revolution\n", enc);
    printf("gear 0x6091         : %.0f:%.0f\n", mot, shaft);
    printf("feed 0x6092         : %.0f per %.0f shaft revolution(s)\n", feed, shaft2);
    printf("=> units/revolution : %.2f   (one unit = %.1f increments)\n",
           units_per_rev, enc / units_per_rev);

    /* Request 0.08 of a revolution with the correct scale and with the wrong one (the encoder's). */
    double request_rev = 0.08;
    double ok = request_rev * units_per_rev, wrong = request_rev * enc;
    printf("\n0.08 rev with the correct scale    : %12.0f units\n", ok);
    printf("0.08 rev assuming the encoder      : %12.0f units = %.2f actual revolutions\n",
           wrong, wrong / units_per_rev);

    /* The 0x6080 limit: a profile velocity above it is clipped with NO warning. */
    double limit = vmax_rpm / 60.0 * units_per_rev;    /* rpm -> units/s */
    printf("\nlimit 0x6080 = %.0f rpm = %.0f units/s\n", vmax_rpm, limit);
    static const double tests_rev_s[] = { 0.4, 20, 2880, 1152, 288 };
    for (unsigned i = 0; i < sizeof tests_rev_s / sizeof tests_rev_s[0]; i++) {
        double request = tests_rev_s[i] * units_per_rev;
        printf("  0x6081 = %10.0f units/s (%7.1f rpm) -> the drive uses %10.0f%s\n",
               request, tests_rev_s[i] * 60, request > limit ? limit : request,
               request > limit ? "   (clipped)" : "");
    }
    return 0;
}
