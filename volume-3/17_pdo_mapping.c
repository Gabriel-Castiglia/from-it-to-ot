/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 17_pdo_mapping.c - read a PDO mapping list the way a MainDevice reads it.
   1) Decodes the Data field of the SDOs of an ENI ("10004160" -> 0x6041:00, 16 bits).
   2) Works out which byte of the process image each object falls on.
   3) Checks that the application's struct has the same size as the mapping.
   Compile: gcc -std=c11 -Wall -Wextra -O2 17_pdo_mapping.c -o 17_pdo_mapping */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

/* A mapping entry is an UNSIGNED32: index (16 bits) | subindex (8) | length in bits (8). */
static uint16_t index_of(uint32_t e)  { return (uint16_t)(e >> 16); }
static uint8_t  subindex(uint32_t e)  { return (uint8_t)(e >> 8); }
static uint8_t  bits(uint32_t e)      { return (uint8_t)e; }

/* The ENI Data comes as hexadecimal text in wire order: low byte first. */
static uint32_t from_eni(const char *hex)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
        char pair[3] = { hex[2 * i], hex[2 * i + 1], 0 };   /* two characters = one byte */
        v |= (uint32_t)strtoul(pair, NULL, 16) << (8 * i);  /* byte i goes to position i */
    }
    return v;
}

/* The struct an application would use for the inputs (TxPDO 0x1A00).
   pack(1): no padding between fields; without it, the compiler aligns and everything shifts. */
#pragma pack(push, 1)
struct inputs {
    uint16_t error;            /* 0x603F */
    uint16_t statusword;       /* 0x6041 */
    int8_t   mode_display;     /* 0x6061 */
    int32_t  position_actual;  /* 0x6064 */
};
#pragma pack(pop)

/* The same struct without pack, to see what the compiler does. */
struct inputs_unpacked {
    uint16_t error;
    uint16_t statusword;
    int8_t   mode_display;
    int32_t  position_actual;
};

int main(void)
{
    /* The Data of SDOs 0x1A00:01..04 exactly as they appear in an ENI. */
    const char *data_eni[] = { "10003F60", "10004160", "08006160", "20006460" };
    const char *name[]     = { "error code", "statusword", "mode in use", "actual position" };
    unsigned bit = 0;                          /* running position inside the block */

    printf("entry    Data(ENI)  value       object     bits  byte\n");
    for (int i = 0; i < 4; i++) {
        uint32_t e = from_eni(data_eni[i]);
        printf("1A00:%02d  %s   0x%08X  0x%04X:%02X  %3u   %2u   %s\n",
               i + 1, data_eni[i], (unsigned)e, index_of(e), subindex(e), bits(e),
               bit / 8, name[i]);
        bit += bits(e);                        /* the next one starts where this one ended */
    }
    printf("total: %u bits = %u bytes\n", bit, bit / 8);
    printf("sizeof(struct inputs) with pack(1) = %zu\n", sizeof(struct inputs));
    printf("sizeof(struct inputs) without pack = %zu\n", sizeof(struct inputs_unpacked));
    return (sizeof(struct inputs) * 8 == bit) ? 0 : 1;   /* 0 = they match */
}
