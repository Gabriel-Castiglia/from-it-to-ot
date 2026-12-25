/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 19_sii.c - reads the contents of a SubDevice's EEPROM (SII):
   the ESC configuration area with its checksum, the identity, the mailboxes,
   and the list of categories. With no arguments it builds an example image; with one
   argument it reads a binary dump of an EEPROM (for example, the one exported by
   a configurator). It only reads: it does not talk to any device. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

#define MAX_SIZE 8192                    /* 64 kbit: more than any usual SII        */

static uint8_t sii[MAX_SIZE];
static size_t  size;                     /* valid bytes in sii[]                    */

/* The words of the SII are 16 bits wide and little-endian (chapter 2 of Volume 1). */
static uint16_t word(size_t w)  { return (uint16_t)(sii[2 * w] | sii[2 * w + 1] << 8); }
static uint32_t dword(size_t w) { return word(w) | (uint32_t)word(w + 1) << 16; }
static void put16(size_t w, uint16_t v) { sii[2 * w] = v & 0xFF; sii[2 * w + 1] = v >> 8; }
static void put32(size_t w, uint32_t v) { put16(w, v & 0xFFFF); put16(w + 1, v >> 16); }

/* CRC-8 of the SII: polynomial x^8 + x^2 + x + 1 (0x07), initial value 0xFF,
   over the first 14 bytes (words 0 to 6). It is stored in the low byte of
   word 7. The ESC checks it at power-on: if it does not match, the ESC does not
   load the configuration area and the PDI is not enabled. */
static uint8_t crc_sii(const uint8_t *p, size_t n)
{
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++)                      /* bit by bit, MSB first  */
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x07) : (uint8_t)(crc << 1);
    }
    return crc;
}

/* Builds an example SII, with made-up values, the way a tool would do it
   from the ESI (section 4.2). */
static void build_example(void)
{
    memset(sii, 0, sizeof sii);
    put16(0x0000, 0x0C05);               /* PDI control (0x0140): PDI type          */
    put16(0x0001, 0x0E00);               /* PDI configuration (0x0150)              */
    put16(0x0002, 100);                  /* SYNC pulse length: 100 × 10 ns = 1 µs   */
    put16(0x0003, 0x0000);               /* extended PDI configuration (0x0152)     */
    put16(0x0004, 0x0000);               /* station alias (goes to 0x0012)          */
    sii[14] = crc_sii(sii, 14);          /* word 7: checksum                        */
    put32(0x0008, 0x00000000);           /* Vendor ID (example: zero)               */
    put32(0x000A, 0x00010001);           /* Product Code                            */
    put32(0x000C, 0x00000002);           /* Revision Number                         */
    put32(0x000E, 0x00000000);           /* Serial Number (0 = not used)            */
    put16(0x0014, 0x1000); put16(0x0015, 0x0080);   /* Bootstrap output mailbox     */
    put16(0x0016, 0x1080); put16(0x0017, 0x0080);   /* Bootstrap input mailbox      */
    put16(0x0018, 0x1000); put16(0x0019, 0x0080);   /* standard output mailbox      */
    put16(0x001A, 0x1080); put16(0x001B, 0x0080);   /* standard input mailbox       */
    put16(0x001C, 0x000C);               /* protocols: CoE (0x04) + FoE (0x08)      */
    put16(0x003E, 0x000F);               /* size: (16 kbit / 1 kbit) - 1            */
    put16(0x003F, 0x0001);               /* format version                          */

    size_t w = 0x0040;                   /* from here on, the categories            */
    /* Category 10, Strings: count, then each text preceded by its length. */
    const char *txt[] = { "Example I/O", "IO-8" };
    uint8_t buf[64]; size_t n = 0;
    buf[n++] = 2;
    for (int i = 0; i < 2; i++) {
        size_t l = strlen(txt[i]);
        buf[n++] = (uint8_t)l; memcpy(buf + n, txt[i], l); n += l;
    }
    if (n % 2) buf[n++] = 0;             /* categories take up whole words          */
    put16(w, 10); put16(w + 1, (uint16_t)(n / 2)); memcpy(&sii[2 * (w + 2)], buf, n); w += 2 + n / 2;
    /* Category 41, SyncM: 8 bytes per SyncManager (start, length, control, -, enable, type). */
    static const uint8_t sm[4][8] = {
        { 0x00, 0x10, 0x80, 0x00, 0x26, 0x00, 0x01, 1 },   /* SM0 0x1000, 128 B, output mailbox */
        { 0x80, 0x10, 0x80, 0x00, 0x22, 0x00, 0x01, 2 },   /* SM1 0x1080, 128 B, input mailbox  */
        { 0x00, 0x11, 0x01, 0x00, 0x64, 0x00, 0x01, 3 },   /* SM2 0x1100,   1 B, outputs        */
        { 0x00, 0x14, 0x01, 0x00, 0x20, 0x00, 0x01, 4 } }; /* SM3 0x1400,   1 B, inputs         */
    put16(w, 41); put16(w + 1, 16); memcpy(&sii[2 * (w + 2)], sm, sizeof sm); w += 2 + 16;
    put16(w, 0xFFFF);                    /* end of the category list                */
    size = 2 * (w + 1);
}

static const char *cat_name(uint16_t t)
{
    switch (t) {
    case 10: return "Strings";  case 20: return "DataTypes"; case 30: return "General";
    case 40: return "FMMU";     case 41: return "SyncM";     case 50: return "TxPDO";
    case 51: return "RxPDO";    case 60: return "DC";        default: return "other";
    }
}

static int analyze(void)
{
    if (size < 0x40 * 2 + 4) {              /* 64-word header + one category         */
        printf("dump too short (%zu bytes)\n", size);
        return 1;
    }
    uint8_t calc = crc_sii(sii, 14), stored = sii[14];
    printf("checksum   stored 0x%02X, calculated 0x%02X  %s\n", stored, calc,
           calc == stored ? "OK" : "<-- MISMATCH: the ESC does not load the configuration");
    printf("alias      %u\n", word(0x0004));
    printf("vendor     0x%08X   product 0x%08X   revision 0x%08X\n",
           dword(0x0008), dword(0x000A), dword(0x000C));
    printf("std mbox   output 0x%04X (%u B)   input 0x%04X (%u B)   protocols 0x%04X\n",
           word(0x0018), word(0x0019), word(0x001A), word(0x001B), word(0x001C));
    printf("size       %u kbit\n", word(0x003E) + 1u);
    size_t w = 0x0040;
    while (2 * (w + 1) <= size) {
        uint16_t type_ = word(w);
        if (type_ == 0xFFFF) { printf("category   end (word 0x%04zX)\n", w); return calc != stored; }
        if (2 * (w + 2) > size) break;                      /* the length word is missing */
        uint16_t length = word(w + 1);
        printf("category   %-3u %-9s %3u words\n", type_, cat_name(type_), length);
        if (2 * (w + 2 + (size_t)length) > size) {          /* damaged or cut-off dump */
            printf("             the length runs past the end of the dump\n");
            break;
        }
        const uint8_t *d = &sii[2 * (w + 2)];
        if (type_ == 10) {                                  /* texts: length + bytes */
            size_t p = 1, end = 2 * (size_t)length;         /* without leaving the category */
            for (int i = 0; p < end && i < d[0] && p + 1 + d[p] <= end; i++) {
                printf("             text %d: \"%.*s\"\n", i + 1, d[p], (const char *)d + p + 1);
                p += 1 + d[p];
            }
        } else if (type_ == 41) {                           /* one line per SM       */
            for (int i = 0; i < length / 4; i++, d += 8)
                printf("             SM%d start 0x%04X length %4u control 0x%02X type %u\n",
                       i, d[0] | d[1] << 8, d[2] | d[3] << 8, d[4], d[7]);
        }
        w += 2 + length;
    }
    printf("the category list does not end in 0xFFFF\n");
    return 1;
}

int main(int argc, char **argv)
{
    if (argc > 1) {                                         /* dump of an EEPROM     */
        FILE *f = fopen(argv[1], "rb");
        if (!f) { perror(argv[1]); return 2; }
        size = fread(sii, 1, sizeof sii, f);
        fclose(f);
        return analyze();
    }
    build_example();
    printf("== example image (%zu bytes)\n", size);
    analyze();
    sii[8] = 7;                          /* alias changed "by hand", not recalculated */
    printf("\n== the same contents with the alias edited and the checksum not recalculated\n");
    return analyze() ? 0 : 1;            /* the failure is expected here: returns 0 */
}
