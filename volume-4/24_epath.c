/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 24_epath.c - Builds and takes apart explicit CIP messages: service + EPATH + data.
 *
 * Usage: ./24_epath build <service> <class> <instance> <attribute>
 *           (numbers in decimal, or in hex with 0x; attribute 0 = no attribute)
 *        ./24_epath read <byte> <byte> ...
 *           (the bytes in hex, just as they appear in a log or in Wireshark;
 *            it also reads the symbolic segment 0x91 and Read_Tag responses)
 *
 * Compile: gcc -std=c11 -Wall -Wextra -O2 24_epath.c -o 24_epath
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* Logical types of a segment (bits 4-2 of the segment byte, CIP Vol. 1, appendix C) */
enum { L_CLASS = 0, L_INSTANCE = 1, L_MEMBER = 2, L_CONN_POINT = 3, L_ATTRIBUTE = 4 };
static const char *logical_name[8] = { "Class", "Instance", "Member", "Connection point",
                                       "Attribute", "Special", "Service ID", "Extended logical" };

static const char *service_name(uint8_t s)
{
    switch (s) {                                  /* the common services you see most often */
    case 0x01: return "Get_Attributes_All";
    case 0x02: return "Set_Attributes_All";
    case 0x03: return "Get_Attribute_List";
    case 0x05: return "Reset";
    case 0x0A: return "Multiple_Service_Packet";
    case 0x0E: return "Get_Attribute_Single";
    case 0x10: return "Set_Attribute_Single";
    case 0x4C: return "Read_Tag";
    case 0x4D: return "Write_Tag";
    case 0x4E: return "Forward_Close";
    case 0x52: return "Unconnected_Send";
    case 0x54: return "Forward_Open";
    case 0x5B: return "Large_Forward_Open";
    default:   return (s >= 0x4B && s <= 0x63) ? "(object-specific)" : "(other)";
    }
}

static const char *status_name(uint8_t e)
{
    switch (e) {                                  /* general status codes */
    case 0x00: return "Success";
    case 0x01: return "Connection failure (look at the extended status)";
    case 0x04: return "Path segment error (the path cannot be understood)";
    case 0x05: return "Path destination unknown (the class or the instance does not exist)";
    case 0x06: return "Partial transfer (only part of it arrived: request the rest)";
    case 0x08: return "Service not supported";
    case 0x09: return "Invalid attribute value";
    case 0x0C: return "Object state conflict";
    case 0x0E: return "Attribute not settable";
    case 0x10: return "Device state conflict";
    case 0x13: return "Not enough data";
    case 0x14: return "Attribute not supported (the class exists, the attribute does not)";
    case 0x15: return "Too much data";
    case 0x16: return "Object does not exist";
    case 0x1E: return "Embedded service error";
    case 0x20: return "Invalid parameter";
    default:   return "(see the table in the specification)";
    }
}

/* Writes a "padded" logical segment and returns how many bytes it took.
 * Values up to 0xFF: 1 byte. Up to 0xFFFF: a pad byte 00 and 2 little-endian bytes. */
static size_t logical_segment(uint8_t *p, int type_, uint32_t value)
{
    uint8_t base = (uint8_t)(0x20 | (type_ << 2)); /* 001 = logical segment, type in bits 4-2 */
    if (value <= 0xFF) {
        p[0] = base;                               /* format 00: 8-bit value */
        p[1] = (uint8_t)value;
        return 2;
    }
    p[0] = base | 0x01;                            /* format 01: 16-bit value */
    p[1] = 0x00;                                   /* the pad byte */
    p[2] = (uint8_t)(value & 0xFF);                /* little-endian: low byte first */
    p[3] = (uint8_t)(value >> 8);
    return 4;
}

static int build(uint8_t serv, uint32_t cls, uint32_t inst, uint32_t attr)
{
    uint8_t m[32];
    size_t n = 2;                                  /* m[0] service, m[1] path size */
    n += logical_segment(m + n, L_CLASS, cls);
    n += logical_segment(m + n, L_INSTANCE, inst);
    if (attr != 0)
        n += logical_segment(m + n, L_ATTRIBUTE, attr);
    m[0] = serv;
    m[1] = (uint8_t)((n - 2) / 2);                 /* the size is given in 16-bit WORDS */
    printf("%s, class 0x%02X, instance %u, attribute %u:\n  ", service_name(serv),
           (unsigned)cls, (unsigned)inst, (unsigned)attr);
    for (size_t i = 0; i < n; i++)
        printf("%02X ", m[i]);
    printf("\n");
    return 0;
}

/* Walks an EPATH of 'length' bytes; returns 0 if it understood all of it. */
static int read_path(const uint8_t *p, size_t length)
{
    size_t i = 0;
    while (i < length) {
        uint8_t s = p[i];
        int seg_type = s >> 5;                     /* bits 7-5 */
        if (seg_type == 0) {                       /* port segment: routing to another network */
            if (i + 1 >= length) { printf("    !! port segment cut short\n"); return -1; }
            if (s >= 0x0F) { printf("    !! %02X: extended port or link, not supported\n", s); return -1; }
            printf("    %02X %02X       Port %u, link address %u\n", s, p[i + 1], s & 0x0F, p[i + 1]);
            i += 2;
            continue;
        }
        if (s == 0x91) {                           /* data segment (100), ANSI extended symbol */
            if (i + 1 >= length) { printf("    !! symbolic segment cut short\n"); return -1; }
            size_t n = p[i + 1], pad = n & 1;      /* odd length: one 00 pad byte at the end */
            if (i + 2 + n + pad > length) { printf("    !! the symbol does not fit in the path\n"); return -1; }
            printf("    %02X %02X       Symbol of %zu bytes: \"%.*s\"%s\n", s, p[i + 1], n, (int)n,
                   (const char *)p + i + 2, pad ? " + 00 pad byte" : "");
            i += 2 + n + pad;
            continue;
        }
        if (seg_type != 1) {
            printf("    %02X          segment of type %d: this program reads only logical and port segments\n",
                   s, seg_type);
            return -1;
        }
        int type_ = (s >> 2) & 0x07;               /* bits 4-2 */
        int format = type_ == 5 ? 3 : s & 0x03;    /* bits 1-0; type 5 (electronic key) is not read */
        uint32_t v;
        if (format == 0 && i + 1 < length) {
            v = p[i + 1];
            printf("    %02X %02X       %s = 0x%02X (%u)\n", s, p[i + 1], logical_name[type_],
                   (unsigned)v, (unsigned)v);
            i += 2;
        } else if (format == 1 && i + 3 < length) {
            if (p[i + 1] != 0x00)
                printf("    !! expected the pad byte 00 and found %02X: is the pad missing?\n", p[i + 1]);
            v = (uint32_t)p[i + 2] | ((uint32_t)p[i + 3] << 8);   /* little-endian */
            printf("    %02X %02X %02X %02X %s = 0x%04X (%u), 16 bits\n", s, p[i + 1], p[i + 2],
                   p[i + 3], logical_name[type_], (unsigned)v, (unsigned)v);
            i += 4;
        } else {
            printf("    !! segment %02X is incomplete or its format is not supported\n", s);
            return -1;
        }
    }
    return 0;
}

/* Data of a Read_Tag response: the data type (UINT) and then the value, in little-endian. */
static void read_value(const uint8_t *d, size_t n)
{
    static const struct { uint8_t code; const char *name; size_t size; } types[] = {
        { 0xC1, "BOOL", 1 }, { 0xC2, "SINT", 1 }, { 0xC3, "INT", 2 }, { 0xC4, "DINT", 4 },
        { 0xC6, "USINT", 1 }, { 0xC7, "UINT", 2 }, { 0xC8, "UDINT", 4 }, { 0xCA, "REAL", 4 } };
    if (d[1] != 0x00) {                            /* A0 02 = structure, followed by an identifier */
        printf("    %02X %02X       type: structure or other (not taken apart)\n", d[0], d[1]);
        return;
    }
    for (size_t k = 0; k < sizeof types / sizeof types[0]; k++) {
        if (types[k].code != d[0])
            continue;
        printf("    %02X %02X       data type %s (%zu bytes)\n", d[0], d[1], types[k].name, types[k].size);
        if (n < 2 + types[k].size || d[0] == 0xCA)
            return;                                /* REAL: this program does not convert it */
        uint32_t v = 0;
        for (size_t b = 0; b < types[k].size; b++)
            v |= (uint32_t)d[2 + b] << (8 * b);    /* little-endian: the first byte is the low one */
        printf("    value: 0x%0*X = %u\n", (int)(2 * types[k].size), (unsigned)v, (unsigned)v);
        return;
    }
    printf("    %02X %02X       data type 0x%02X: see the table in section 1.8\n", d[0], d[1], d[0]);
}

static int read_it(const uint8_t *m, size_t n)
{
    if (n < 2) { printf("too short\n"); return 1; }
    if (m[0] & 0x80) {                             /* bit 7 set to 1: this is a RESPONSE */
        if (n < 4) { printf("response cut short\n"); return 1; }
        uint8_t serv = m[0] & 0x7F;
        printf("Response to 0x%02X %s\n", serv, service_name(serv));
        printf("  general status 0x%02X: %s\n", m[2], status_name(m[2]));
        size_t extra = (size_t)m[3] * 2;           /* additional status, in words */
        if (extra && 4 + extra <= n) {
            printf("  additional status:");
            for (size_t i = 0; i < extra; i += 2)
                printf(" 0x%04X", (unsigned)(m[4 + i] | (m[5 + i] << 8)));
            printf("\n");
        }
        if (n > 4 + extra)
            printf("  data: %zu bytes (response header: %zu bytes)\n", n - 4 - extra, 4 + extra);
        if (serv == 0x4C && n >= 6 + extra)
            read_value(m + 4 + extra, n - 4 - extra);
        return 0;
    }
    size_t length = (size_t)m[1] * 2;              /* path size: WORDS, not bytes */
    printf("Request 0x%02X %s, path of %u words = %zu bytes\n", m[0], service_name(m[0]),
           m[1], length);
    if (2 + length > n) {
        printf("  !! the path says %zu bytes and there are only %zu\n", length, n - 2);
        return 1;
    }
    if (read_path(m + 2, length) != 0)
        return 1;
    if (n > 2 + length)
        printf("  request data: %zu B\n", n - 2 - length);   /* "B" avoids printing "1 bytes" */
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 6 && strcmp(argv[1], "build") == 0) {
        unsigned long v[4];                        /* service, class, instance, attribute */
        for (int i = 0; i < 4; i++) v[i] = strtoul(argv[i + 2], NULL, 0);
        if (v[0] > 0x7F || v[1] > 0xFFFF || v[2] > 0xFFFF || v[3] > 0xFFFF) {
            fprintf(stderr, "service: up to 0x7F; class, instance, and attribute: up to 0xFFFF\n"); return 2;
        }
        return build((uint8_t)v[0], (uint32_t)v[1], (uint32_t)v[2], (uint32_t)v[3]);
    }
    if (argc >= 3 && strcmp(argv[1], "read") == 0) {
        uint8_t m[256];
        size_t n = 0;
        for (int i = 2; i < argc && n < sizeof m; i++)
            m[n++] = (uint8_t)strtoul(argv[i], NULL, 16);   /* each argument: one byte in hex */
        return read_it(m, n);
    }
    fprintf(stderr, "usage: %s build <serv> <class> <inst> <attr> | read <hex> <hex> ...\n", argv[0]);
    return 2;
}
