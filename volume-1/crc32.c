/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: crc32.c - compute the FCS of an Ethernet frame and verify it */
#include <stdint.h>   /* uint8_t, uint32_t                                     */
#include <stdio.h>    /* printf                                                */
#include <stddef.h>   /* size_t: the C type for sizes and counts               */
/* Ethernet CRC-32, computed bit by bit so that you can see the mechanism.
   'payload' points to the first byte; 'length' is how many bytes there are (of type size_t,
   an unsigned integer meant for counting bytes). The caller supplies both. */
static uint32_t crc32_ethernet(const uint8_t *payload, size_t length)
{
    uint32_t crc = 0xFFFFFFFFu;               /* the standard starts with every bit at 1    */
    for (size_t i = 0; i < length; i++) {     /* go through the bytes one by one            */
        crc ^= payload[i];                    /* bring the new byte into the low part       */
        for (int b = 0; b < 8; b++) {         /* process its 8 bits, lowest-order first     */
            if (crc & 1u)                     /* if the bit going out is 1...               */
                crc = (crc >> 1) ^ 0xEDB88320u; /* ...shift and "subtract" the polynomial   */
            else                              /* if it is 0...                              */
                crc >>= 1;                    /* ...just shift                              */
        }
    }
    return crc ^ 0xFFFFFFFFu;                 /* the standard inverts all bits at the end   */
}

int main(void)
{
    /* Reference test: the CRC-32 of the 9 characters "123456789" is 0xCBF43926. */
    const uint8_t test[] = "123456789";
    printf("CRC of \"123456789\" = 0x%08X (expected 0xCBF43926)\n",
           (unsigned)crc32_ethernet(test, 9));          /* 9: without the final 0           */

    /* The ARP frame of chapter 1: 42 useful bytes + 18 of padding = 60 bytes. */
    uint8_t frame[64] = {
        0xff,0xff,0xff,0xff,0xff,0xff, 0x00,0x00,0x5e,0x00,0x53,0x01, 0x08,0x06,  /* Ethernet */
        0x00,0x01, 0x08,0x00, 0x06, 0x04, 0x00,0x01,                              /* ARP...   */
        0x00,0x00,0x5e,0x00,0x53,0x01, 0xc0,0x00,0x02,0x01,
        0x00,0x00,0x00,0x00,0x00,0x00, 0xc0,0x00,0x02,0x0a
    };                                        /* unwritten bytes stay at 0: the padding     */

    uint32_t fcs = crc32_ethernet(frame, 60); /* the FCS is computed over the 60 bytes      */
    frame[60] = (uint8_t)(fcs);               /* and the LEAST significant byte goes first  */
    frame[61] = (uint8_t)(fcs >> 8);
    frame[62] = (uint8_t)(fcs >> 16);
    frame[63] = (uint8_t)(fcs >> 24);
    printf("FCS = 0x%08X -> on the cable: %02X %02X %02X %02X\n",
           (unsigned)fcs, frame[60], frame[61], frame[62], frame[63]);

    /* Verification as the receiver does it: CRC of the frame WITH its FCS.
       If nothing changed, the result is always the same constant: 0x2144DF1C. */
    printf("verification = 0x%08X (correct if it is 0x2144DF1C)\n",
           (unsigned)crc32_ethernet(frame, 64));
    frame[30] ^= 0x04;                        /* simulate one bit damaged on the cable      */
    printf("with one damaged bit = 0x%08X\n", (unsigned)crc32_ethernet(frame, 64));
    return 0;
}
