/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 12_frame.c - reading the header of an EtherCAT datagram in three ways */
#include <stdio.h>
#include <stdint.h>      /* uint8_t, uint16_t, uint32_t                             */
#include <stddef.h>      /* offsetof: how many bytes from the start a field sits    */
#include <string.h>      /* memcpy                                                  */
/* The header of an EtherCAT datagram (10 bytes, all little-endian):
   command (1), index (1), address (4), length and flags (2), IRQ (2).             */
struct dgram_natural {               /* the way anyone would write it               */
    uint8_t  cmd;
    uint8_t  idx;
    uint32_t addr;                   /* the compiler wants it at a multiple of 4    */
    uint16_t len;
    uint16_t irq;
};

struct __attribute__((packed)) dgram_packed {        /* no padding: as on the wire */
    uint8_t  cmd;
    uint8_t  idx;
    uint32_t addr;
    uint16_t len;
    uint16_t irq;
};
/* If someone touches the struct and it no longer measures 10, it must not compile. */
_Static_assert(sizeof(struct dgram_packed) == 10, "the header is 10 bytes long");

/* The portable way: build each number byte by byte, without structs. */
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int main(void)
{
    /* The 10 bytes of an FPRD: read 2 bytes from register 0x0130 of device 0x1001. */
    const uint8_t wire[10] = { 0x04, 0x05, 0x01, 0x10, 0x30, 0x01, 0x02, 0x00, 0x00, 0x00 };

    printf("natural:      sizeof = %zu, addr at offset %zu, len at offset %zu\n",
           sizeof(struct dgram_natural), offsetof(struct dgram_natural, addr),
           offsetof(struct dgram_natural, len));
    printf("packed:       sizeof = %zu, addr at offset %zu, len at offset %zu\n",
           sizeof(struct dgram_packed), offsetof(struct dgram_packed, addr),
           offsetof(struct dgram_packed, len));

    /* 1. Copy the bytes into the natural struct: the fields end up shifted. */
    struct dgram_natural n = { 0 };
    memcpy(&n, wire, sizeof wire);                /* 10 bytes into one of 12       */
    printf("natural:      cmd=0x%02x addr=0x%08x len=%u   <- wrong\n",
           (unsigned)n.cmd, (unsigned)n.addr, (unsigned)n.len);

    /* 2. Copy into the packed one: it matches the wire (on a little-endian CPU). */
    struct dgram_packed e;
    memcpy(&e, wire, sizeof e);
    printf("packed:       cmd=0x%02x addr=0x%08x len=%u\n",
           (unsigned)e.cmd, (unsigned)e.addr, (unsigned)e.len);

    /* 3. Byte by byte: the same on any CPU, with any compiler. */
    uint16_t lf = le16(wire + 6);                 /* length (11 bits) and flags    */
    printf("byte by byte: cmd=0x%02x device=0x%04x register=0x%04x length=%u\n",
           (unsigned)wire[0], (unsigned)le16(wire + 2), (unsigned)le16(wire + 4),
           (unsigned)(lf & 0x07FF));
    printf("              (full addr as a single number: 0x%08x)\n", (unsigned)le32(wire + 2));
    return 0;
}
