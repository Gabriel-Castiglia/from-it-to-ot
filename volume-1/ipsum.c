/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: ipsum.c - the checksum of the IPv4 header from chapter 2 */
#include <stdio.h>    /* printf                     */
#include <stdint.h>   /* uint8_t, uint16_t, uint32_t */
#include <stddef.h>   /* size_t                     */

/* One's complement sum of 16-bit words in big-endian (RFC 1071).
   'p' points to the first byte of the header and 'n' is its length in bytes: 20 in IPv4
   without options. main() supplies both. */
static uint16_t internet_checksum(const uint8_t *p, size_t n)
{
    uint32_t s = 0;                            /* 32 bits to leave room for carries    */
    for (size_t i = 0; i + 1 < n; i += 2)      /* two bytes at a time                  */
        s += (uint32_t)((p[i] << 8) | p[i + 1]); /* each word, read in big-endian      */
    if (n & 1)                                 /* if the length were odd...            */
        s += (uint32_t)(p[n - 1] << 8);        /* ...the last byte is the high byte    */
    while (s >> 16)                            /* while anything is left above bit 15  */
        s = (s & 0xFFFF) + (s >> 16);          /* add the carry back in at the bottom  */
    return (uint16_t)~s;                       /* and invert all the bits              */
}

int main(void)
{
    uint8_t h[20] = {                          /* the IPv4 header from chapter 2       */
        0x45, 0x00, 0x00, 0x34, 0x1c, 0x46, 0x40, 0x00,
        0x40, 0x06, 0x00, 0x00,                /* offset 10-11: checksum, 0 for now    */
        0xc0, 0x00, 0x02, 0x01,                /* source      192.0.2.1                */
        0xc0, 0x00, 0x02, 0x0a };              /* destination 192.0.2.10               */

    uint16_t sum = internet_checksum(h, sizeof h); /* sizeof h = 20: the array size    */
    printf("computed checksum = 0x%04X\n", sum); /* expected: 0x9A72                   */

    h[10] = (uint8_t)(sum >> 8);               /* stored in big-endian                 */
    h[11] = (uint8_t)sum;
    printf("verification      = 0x%04X (0 = good header)\n", internet_checksum(h, sizeof h));
    return 0;
}
