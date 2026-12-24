/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 22_read_blob.c - The loader on the firmware side: it walks through the ENI block IN PLACE,
 * without allocating memory, and checks what the MainDevice is going to need. Chapter 7, section 7.4.
 *   gcc -std=c11 -Wall -Wextra -O2 22_read_blob.c -o 22_read_blob
 *   ./22_read_blob eni.bin
 * On the microcontroller the block is not read from a file: it is the constant array in the .h that
 * 22_eni_to_blob.py generates, linked into flash. Here it is read from a file, to test it on a PC.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t crc32(const uint8_t *p, size_t n)       /* the same CRC as zlib.crc32 */
{
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
    }
    return ~c;
}
/* Little-endian read, byte by byte: the block does not have to be aligned, and a 32-bit
 * access to an unaligned address can fault on a microcontroller (section 7.3 of Volume 2). */
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
                                                (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static const char *TR[] = { "?", "IP", "PS", "SO", "SP", "OP", "PI", "SI", "OI", "IB", "BI", "OS" };

int main(int argc, char **argv)
{
    static uint8_t blob[64 * 1024];                    /* in the firmware: the array in flash */
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
    if (!f) { fprintf(stderr, "usage: %s <block.bin>\n", argv[0]); return 2; }
    size_t n = fread(blob, 1, sizeof blob, f);
    fclose(f);

    if (n < 32 || memcmp(blob, "ENIP", 4) != 0) { puts("not an ENIP block"); return 1; }
    uint16_t flags = le16(blob + 6), nsub = le16(blob + 8), ncmd = le16(blob + 10);
    uint32_t cycle_us = le32(blob + 12), dc_ns = le32(blob + 16), length = le32(blob + 20);
    if (32 + length != n) {
        printf("length: the header says %u, the file has %zu\n", length, n - 32);
        return 1;
    }
    if (crc32(blob + 32, length) != le32(blob + 24)) { puts("CRC mismatch: damaged block"); return 1; }
    printf("ENIP v%u: %u SubDevices, %u commands, cycle %u us, DC %s\n", le16(blob + 4), nsub, ncmd,
           cycle_us, (flags & 1) ? "active" : "off");

    const uint8_t *p = blob + 32;                      /* a cursor and nothing else: no copies */
    unsigned total = 0;
    for (unsigned s = 0; s < nsub; s++) {
        unsigned cmds = le16(p + 14), regs = 0, sdos = 0;
        printf("  SubDevice %u: address %u, vendor 0x%X, product 0x%X, "
               "outputs %u bits, inputs %u bits\n",
               s, le16(p), le32(p + 2), le32(p + 6), le16(p + 10), le16(p + 12));
        p += 16;
        for (unsigned c = 0; c < cmds; c++) {
            unsigned type_ = p[0], tr = p[1], addr = le16(p + 2), ln = le16(p + 6);
            if (type_ == 0) regs++; else sdos++;
            if (type_ == 1 && addr == 0x6060)          /* an example of what can be watched */
                printf("    %s: SDO 0x6060 <- %u (mode set by the ENI)\n", TR[tr < 12 ? tr : 0], p[8]);
            p += 8 + ln;
        }
        printf("    %u register commands and %u SDOs\n", regs, sdos);
        total += cmds;
    }
    if (total != ncmd || p != blob + n) { puts("the command count does not add up"); return 1; }
    /* The SYNC0 period has to match the cycle (section 7.5, defect 11). */
    if ((flags & 1) && dc_ns != cycle_us * 1000u)
        printf("WARNING: SYNC0 every %u ns and a cycle of %u us:\n"
               "         the SubDevices may reject Safe-Op -> Op "
               "(in the case in this chapter, AL code 0x001A)\n",
               dc_ns, cycle_us);
    return 0;
}
