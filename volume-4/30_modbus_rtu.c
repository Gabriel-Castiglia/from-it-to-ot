/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 30_modbus_rtu.c
 * Modbus RTU without a serial port: builds a frame (address + PDU + CRC), verifies the CRC of
 * a received frame, and computes the silent intervals of 1.5 and 3.5 characters for each speed.
 * It also builds the same frame in Modbus ASCII (':' + hex as text + LRC + CR LF).
 *
 * Usage: ./30_modbus_rtu build <address> <PDU bytes in hex...>
 *        ./30_modbus_rtu verify <bytes of the complete frame in hex...>
 *        ./30_modbus_rtu ascii <address> <PDU bytes in hex...>
 *        ./30_modbus_rtu timing
 * Compile: gcc -std=c11 -Wall -Wextra -Wpedantic -O2 30_modbus_rtu.c -o 30_modbus_rtu
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Modbus CRC-16: polynomial 0x8005 reflected (0xA001), initial value 0xFFFF.
 * It is processed bit by bit, from the least to the most significant bit of each byte. */
static uint16_t crc16_modbus(const uint8_t *p, size_t len)
{
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= p[i];                            /* the byte enters through the low half */
        for (int b = 0; b < 8; b++)
            crc = (crc & 1) ? (uint16_t)((crc >> 1) ^ 0xA001) : (uint16_t)(crc >> 1);
    }
    return crc;
}

/* Modbus ASCII LRC: sum of the bytes (address and PDU, not the characters) without the carry,
 * and then the two's complement. Adding up all the bytes plus the LRC gives 0. */
static uint8_t lrc_modbus(const uint8_t *p, size_t len)
{
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) sum = (uint8_t)(sum + p[i]);
    return (uint8_t)(-sum);
}

static size_t read_hex(int argc, char **argv, int from, uint8_t *buf, size_t max)
{
    size_t n = 0;
    for (int i = from; i < argc && n < max; i++) buf[n++] = (uint8_t)strtoul(argv[i], NULL, 16);
    return n;
}

int main(int argc, char **argv)
{
    uint8_t t[256];                             /* 256 bytes: the longest RTU frame */
    if (argc >= 4 && strcmp(argv[1], "build") == 0) {
        t[0] = (uint8_t)strtoul(argv[2], NULL, 0);      /* server address, 1..247 */
        size_t n = 1 + read_hex(argc, argv, 3, t + 1, 253);   /* PDU: up to 253 bytes */
        uint16_t crc = crc16_modbus(t, n);
        t[n++] = (uint8_t)(crc & 0xFF);         /* the CRC goes with the LOW byte first, */
        t[n++] = (uint8_t)(crc >> 8);           /* unlike the registers (big-endian) */
        for (size_t i = 0; i < n; i++) printf("%02X ", t[i]);
        printf("  (CRC = 0x%04X)\n", crc);
        return 0;
    }
    if (argc >= 4 && strcmp(argv[1], "ascii") == 0) {
        t[0] = (uint8_t)strtoul(argv[2], NULL, 0);
        size_t n = 1 + read_hex(argc, argv, 3, t + 1, 253);
        uint8_t lrc = lrc_modbus(t, n);
        printf(":");                            /* the ':' opens the frame */
        for (size_t i = 0; i < n; i++) printf("%02X", t[i]);   /* each byte, two characters */
        printf("%02X\\r\\n   (LRC = 0x%02X; %zu characters on the line)\n", lrc, lrc, 1 + 2 * (n + 1) + 2);
        return 0;
    }
    if (argc >= 5 && strcmp(argv[1], "verify") == 0) {
        size_t n = read_hex(argc, argv, 2, t, sizeof t);
        /* Useful property: the CRC computed over the WHOLE frame, CRC included, gives 0 */
        uint16_t rest = crc16_modbus(t, n);
        printf("%s (CRC over the whole frame = 0x%04X)\n",
               rest == 0 ? "valid frame" : "WRONG CRC", rest);
        return rest != 0;
    }
    if (argc == 2 && strcmp(argv[1], "timing") == 0) {
        /* An RTU character is 11 bits: start, 8 data bits, parity (or a second stop bit), and stop.
         * Above 19200 bit/s the specification fixes 750 µs and 1750 µs. */
        static const long speeds[] = {9600, 19200, 38400, 57600, 115200};
        printf(" bit/s    char(µs)  1.5 char(µs)  3.5 char(µs)\n");
        for (size_t i = 0; i < sizeof speeds / sizeof speeds[0]; i++) {
            double chr = 11.0 * 1e6 / (double)speeds[i];
            double t15 = speeds[i] > 19200 ? 750.0 : 1.5 * chr;
            double t35 = speeds[i] > 19200 ? 1750.0 : 3.5 * chr;
            printf("%6ld  %10.1f  %12.1f  %12.1f\n", speeds[i], chr, t15, t35);
        }
        return 0;
    }
    fprintf(stderr, "usage: build <addr> <pdu...> | verify <frame...> | ascii <addr> <pdu...> | timing\n");
    return 2;
}
