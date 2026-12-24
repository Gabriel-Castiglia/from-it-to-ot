/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 29_classify.c
 * The sorting done by the driver of a field device with several protocols (section 6.4):
 * it reads the EtherType (skipping the VLAN tag if there is one) and decides whether the
 * industrial protocol stack "consumes" the frame or it goes on to the IP stack. It is a
 * teaching model, not the code of a real driver.
 *
 * Usage: ./29_classify <frame bytes in hex, starting at the destination MAC>
 *        ./29_classify demo          classifies a set of example frames
 * Compile: gcc -std=c11 -Wall -Wextra -Wpedantic -O2 29_classify.c -o 29_classify
 */
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum destination { CONSUMED, TO_IP_STACK, DROPPED };

struct result {
    uint16_t ethertype;             /* the "real" EtherType, after the VLAN tag */
    int      has_vlan;              /* 1 if there was an 802.1Q tag */
    unsigned pcp, vid;              /* priority (0..7) and VLAN ID (0..4095) */
    const char *protocol;
    enum destination destination;
};

static uint16_t be16(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }

static struct result classify(const uint8_t *t, size_t len)
{
    struct result r = {0, 0, 0, 0, "frame too short", DROPPED};
    if (len < 14) return r;
    size_t pos = 12;                /* after the two MAC addresses */
    uint16_t et = be16(t + pos);
    if (et == 0x8100) {             /* TPID: there is a 4-byte VLAN tag (chapter 3 of Volume 1) */
        if (len < 18) return r;
        uint16_t tci = be16(t + 14);
        r.has_vlan = 1;
        r.pcp = tci >> 13;          /* the top 3 bits: priority */
        r.vid = tci & 0x0FFF;       /* the low 12 bits: VLAN ID (0 = priority only) */
        pos += 4;                   /* the real EtherType is 4 bytes further on */
        et = be16(t + pos);
    }
    r.ethertype = et;
    switch (et) {                   /* the ones this device "knows" */
    case 0x890F: r.protocol = "CC-Link IE TSN";     r.destination = CONSUMED;    break;
    case 0x88F7: r.protocol = "PTP (layer 2)";      r.destination = CONSUMED;    break;
    case 0x0800: r.protocol = "IPv4";               r.destination = TO_IP_STACK; break;
    case 0x0806: r.protocol = "ARP";                r.destination = TO_IP_STACK; break;
    case 0x88CC: r.protocol = "LLDP";               r.destination = CONSUMED;    break;
    default:     r.protocol = "unknown";            r.destination = DROPPED;     break;
    }
    return r;
}

static void show(const char *name, const uint8_t *t, size_t len)
{
    static const char *txt[] = {"consumed by its stack", "to the IP stack", "dropped"};
    struct result r = classify(t, len);
    size_t chars = 0;               /* %-24s counts bytes; in UTF-8 an accented letter takes 2 bytes */
    for (const char *c = name; *c; c++) if ((*c & 0xC0) != 0x80) chars++;
    printf("%s%*s EtherType 0x%04X  %-16s", name, (int)(chars < 24 ? 24 - chars : 0), "",
           r.ethertype, r.protocol);
    if (r.has_vlan) printf(" VLAN %u PCP %u", r.vid, r.pcp);
    else            printf("              ");
    printf("  -> %s\n", txt[r.destination]);
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "demo") == 0) {
        /* Only the first 18 bytes matter: destination MAC, source MAC, VLAN, EtherType */
        static const uint8_t cclink_vlan[] = {0x00,0x00,0x5E,0x00,0x53,0x10, 0x02,0,0,0,0,0x01,
                                              0x81,0x00, 0xC0,0x00, 0x89,0x0F};   /* PCP 6, VLAN 0 */
        static const uint8_t cclink[]      = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF, 0x02,0,0,0,0,0x01,
                                              0x89,0x0F, 0,0,0,0};
        static const uint8_t ptp[]         = {0x01,0x80,0xC2,0x00,0x00,0x0E, 0x02,0,0,0,0,0x01,
                                              0x88,0xF7, 0,0,0,0};
        static const uint8_t ipv4_vlan[]   = {0x02,0,0,0,0,0x10, 0x02,0,0,0,0,0x01,
                                              0x81,0x00, 0x00,0x0A, 0x08,0x00};   /* PCP 0, VLAN 10 */
        static const uint8_t arp[]         = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF, 0x02,0,0,0,0,0x01,
                                              0x08,0x06, 0,0,0,0};
        static const uint8_t ecat[]        = {0xFF,0xFF,0xFF,0xFF,0xFF,0xFF, 0x02,0,0,0,0,0x01,
                                              0x88,0xA4, 0,0,0,0};
        show("cyclic with VLAN",      cclink_vlan, sizeof cclink_vlan);
        show("detection (broadcast)", cclink,      sizeof cclink);
        show("PTP / gPTP",            ptp,         sizeof ptp);
        show("IPv4 on VLAN 10",       ipv4_vlan,   sizeof ipv4_vlan);
        show("ARP",                   arp,         sizeof arp);
        show("EtherCAT",              ecat,        sizeof ecat);
        return 0;
    }
    if (argc < 15) { fprintf(stderr, "usage: %s demo | <at least 14 bytes in hex>\n", argv[0]); return 2; }
    uint8_t t[64]; size_t len = 0;
    for (int i = 1; i < argc && len < sizeof t; i++) t[len++] = (uint8_t)strtoul(argv[i], NULL, 16);
    show("frame", t, len);
    return 0;
}
