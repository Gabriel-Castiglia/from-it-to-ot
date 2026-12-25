/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: endian.c - read and write 16- and 32-bit values without depending on the CPU */
#include <stdint.h>   /* uint8_t, uint16_t, uint32_t: fixed-size integers             */
#include <stdio.h>    /* printf: print to the screen                                   */

/* Each function receives 'p', a pointer (the memory address) to the FIRST byte of the
   field inside a buffer. 'const' promises that the function does not modify those bytes. */

/* 16-bit little-endian: p[0] is the low byte, p[1] the high byte. */
static uint16_t get_le16(const uint8_t *p)
{
    return (uint16_t)(p[0] | (p[1] << 8));    /* shift the high one by 8 and add    */
}

/* 32-bit little-endian: four bytes, from least to most significant. */
static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0]                     /* bits 0..7                          */
         | ((uint32_t)p[1] << 8)              /* bits 8..15                         */
         | ((uint32_t)p[2] << 16)             /* bits 16..23                        */
         | ((uint32_t)p[3] << 24);            /* bits 24..31: converted to uint32_t
                                                 BEFORE the shift; otherwise p[3]
                                                 becomes a signed int, and moving a 1
                                                 into bit 31 is undefined behavior   */
}

/* Write 'v' in little-endian: the low byte first, then the high byte. */
static void put_le16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;                        /* keep the lower 8 bits               */
    p[1] = (uint8_t)(v >> 8);                 /* bring the upper 8 down and store    */
}

/* 16-bit big-endian: the other way around, p[0] is the high byte. */
static uint16_t get_be16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

static void put_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);                 /* the high byte first                 */
    p[1] = (uint8_t)v;                        /* then the low byte                   */
}

int main(void)
{
    /* Four bytes just as they would arrive from the network, in this order. */
    uint8_t buf[4] = { 0x78, 0x56, 0x34, 0x12 };

    /* %08X prints in hexadecimal with 8 digits, padding with zeros on the left. */
    printf("le32 = 0x%08X\n", (unsigned)get_le32(buf));   /* 0x12345678 */
    printf("le16 = 0x%04X\n", (unsigned)get_le16(buf));   /* 0x5678     */
    printf("be16 = 0x%04X\n", (unsigned)get_be16(buf));   /* 0x7856     */

    uint8_t out[2];                                       /* 2-byte buffer to write into    */
    put_be16(out, 0x88A4);                                /* as it goes on the cable        */
    printf("in big-endian:    %02X %02X\n", out[0], out[1]);
    put_le16(out, 0x88A4);                                /* the same number, reversed      */
    printf("in little-endian: %02X %02X\n", out[0], out[1]);

    /* In which order does THIS machine store numbers? Store a 1 in 16 bits and look at
       the first byte of the variable: if it is 1, the low byte comes first.
       Looking at the bytes through a uint8_t pointer is allowed: it is the exception
       to the C rule about pointers of another type (section 2.5). */
    uint16_t x = 1;
    printf("this CPU is %s-endian\n", *(uint8_t *)&x ? "little" : "big");
    return 0;
}
