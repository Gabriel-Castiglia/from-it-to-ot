/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 27_dcp.c
 * Builds PROFINET DCP frames (Identify, Identify response, Set of the IP and of the name) and
 * validates station names. It sends nothing to the network: it prints the frame as a hex dump
 * with offsets, the format that text2pcap turns into a capture (section 4.3).
 *
 * Usage:
 *   ./27_dcp identify                        Identify request to all devices (multicast)
 *   ./27_dcp identify <name>                 Identify request filtered by name
 *   ./27_dcp response <name> <ip> <netmask> <gateway>
 *   ./27_dcp set-ip <ip> <netmask> <gateway> Set request for the IP parameter (permanent)
 *   ./27_dcp set-name <name>                 Set request for the station name
 *   ./27_dcp validate <name>                 applies the station name rules
 * Compile: gcc -std=c11 -Wall -Wextra -Wpedantic -O2 27_dcp.c -o 27_dcp
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <arpa/inet.h>              /* inet_pton: text "192.0.2.10" -> 4 bytes */

/* Example MACs: the block 00:00:5E:00:53:xx, reserved for documentation (chapter 3 of Volume 1) */
static const uint8_t MAC_CONTROLLER[6] = {0x00, 0x00, 0x5E, 0x00, 0x53, 0x01};
static const uint8_t MAC_DEVICE[6]     = {0x00, 0x00, 0x5E, 0x00, 0x53, 0x10};
/* Identify destination: the multicast address that the specification reserves for DCP */
static const uint8_t MAC_DCP_IDENTIFY[6] = {0x01, 0x0E, 0xCF, 0x00, 0x00, 0x00};

static uint8_t frame[1514];         /* an Ethernet frame without FCS (the network card adds it) */
static size_t  n;                   /* bytes written so far */
static void fits(size_t k) { if (n + k > sizeof frame) { fprintf(stderr, "frame overflow\n"); exit(1); } }
static void u8(uint8_t v)   { fits(1); frame[n++] = v; }
static void u16(uint16_t v) { u8((uint8_t)(v >> 8)); u8((uint8_t)v); }  /* PROFINET is big-endian */
static void u32(uint32_t v) { u16((uint16_t)(v >> 16)); u16((uint16_t)v); }
static void bytes(const void *p, size_t len) { fits(len); memcpy(frame + n, p, len); n += len; }

/* Ethernet header + FrameID + DCP header. Returns the offset of DCPDataLength, which is
 * filled in at the end, once the size of the blocks is known. */
static size_t header(const uint8_t dst[6], const uint8_t src[6], uint16_t frame_id,
                     uint8_t service_id, uint8_t service_type, uint32_t xid,
                     uint16_t delay_or_reserved)
{
    n = 0;
    bytes(dst, 6); bytes(src, 6);
    u16(0x8892);                    /* EtherType of real-time PROFINET */
    u16(frame_id);                  /* which kind of PROFINET frame it is */
    u8(service_id);                 /* 3 Get, 4 Set, 5 Identify, 6 Hello */
    u8(service_type);               /* 0 request, 1 successful response */
    u32(xid);                       /* transaction number: pairs request and response */
    u16(delay_or_reserved);         /* Identify: ResponseDelay; the rest: reserved (0) */
    size_t len_pos = n;
    u16(0);                         /* DCPDataLength, corrected at the end */
    return len_pos;
}

/* A DCP block: option, suboption, length, and in responses a 2-byte BlockInfo
 * (in a Set, the BlockQualifier takes the same place). If the length is odd, one
 * pad byte is added, and it is NOT counted in the block length. */
static void block(uint8_t option, uint8_t suboption, int with_info, uint16_t info,
                  const void *payload, size_t len)
{
    u8(option); u8(suboption);
    u16((uint16_t)(len + (with_info ? 2 : 0)));
    if (with_info) u16(info);
    bytes(payload, len);
    if ((len + (with_info ? 2 : 0)) % 2) u8(0);
}

static void close_it(size_t len_pos)
{
    size_t dcp_length = n - (len_pos + 2);            /* what comes after the field */
    frame[len_pos] = (uint8_t)(dcp_length >> 8);
    frame[len_pos + 1] = (uint8_t)dcp_length;
    while (n < 60) u8(0);           /* Ethernet minimum: 60 bytes without FCS (chapter 3 of Volume 1) */
}

static void dump(void)              /* "offset  bytes" format that text2pcap understands */
{
    for (size_t i = 0; i < n; i += 16) {
        printf("%06zx ", i);
        for (size_t j = i; j < i + 16 && j < n; j++) printf(" %02x", frame[j]);
        printf("\n");
    }
}

static int ip4(const char *txt, uint8_t out[4])
{
    if (inet_pton(AF_INET, txt, out) != 1) { fprintf(stderr, "invalid IP: %s\n", txt); return -1; }
    return 0;
}

/* Station name rules (the ones you run into most in practice; the specification has
 * a few more). Returns NULL if the name is valid, or the reason for the rejection. */
static const char *validate(const char *s)
{
    size_t len = strlen(s);
    if (len == 0 || len > 240) return "total length outside 1..240";
    size_t label = 0;               /* length of the current label (between dots) */
    for (size_t i = 0; i <= len; i++) {
        char c = s[i];
        if (c == '.' || c == '\0') {
            if (label == 0) return "empty label (dot at the start, at the end, or doubled)";
            if (label > 63) return "a label is longer than 63 characters";
            if (s[i - 1] == '-') return "a label ends with a hyphen";
            label = 0;
            continue;
        }
        if (label == 0 && c == '-') return "a label starts with a hyphen";
        if (isupper((unsigned char)c)) return "uppercase: only lowercase is allowed";
        if (!(islower((unsigned char)c) || isdigit((unsigned char)c) || c == '-'))
            return "character not allowed (only a-z, 0-9, hyphen, and dot)";
        label++;
    }
    unsigned a, b, c4, d; char rest;               /* does it look like an IPv4 address? */
    if (sscanf(s, "%u.%u.%u.%u%c", &a, &b, &c4, &d, &rest) == 4)
        return "has the n.n.n.n form of an IP address";
    /* The first label cannot be "port-xyz" or "port-xyz-abcde" (all digits):
     * that form is reserved for the names of the ports. */
    size_t e1 = strcspn(s, ".");                   /* length of the first label */
    int digits = 1;
    for (size_t i = 5; i < e1; i++)
        if (i != 8 && !isdigit((unsigned char)s[i])) digits = 0;
    if (strncmp(s, "port-", 5) == 0 && digits && (e1 == 8 || (e1 == 14 && s[8] == '-')))
        return "the first label has the reserved form port-xyz or port-xyz-abcde";
    return NULL;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: see the comment at the top\n"); return 2; }
    const char *cmd = argv[1];
    size_t p;

    if (strcmp(cmd, "identify") == 0) {
        /* Identify: FrameID 0xFEFE, multicast. ResponseDelay spreads the responses over time;
         * here it is 1, no spreading: with many devices, a larger value is sent. */
        p = header(MAC_DCP_IDENTIFY, MAC_CONTROLLER, 0xFEFE, 5, 0, 0x00001001, 1);
        if (argc > 2) block(0x02, 0x02, 0, 0, argv[2], strlen(argv[2])); /* filter: name */
        else          block(0xFF, 0xFF, 0, 0, "", 0);                    /* "all" */
    } else if (strcmp(cmd, "response") == 0 && argc == 6) {
        uint8_t ip[12];
        if (ip4(argv[3], ip) || ip4(argv[4], ip + 4) || ip4(argv[5], ip + 8)) return 1;
        p = header(MAC_CONTROLLER, MAC_DEVICE, 0xFEFF, 5, 1, 0x00001001, 0);
        block(0x02, 0x02, 1, 0x0000, argv[2], strlen(argv[2]));    /* NameOfStation */
        block(0x01, 0x02, 1, 0x0001, ip, 12);                      /* IP; info 1 = IP set */
        uint8_t id[4] = {0x00, 0x00, 0x00, 0x01};                  /* EXAMPLE VendorID (zero) and DeviceID */
        block(0x02, 0x03, 1, 0x0000, id, 4);                       /* DeviceID */
        uint8_t role[2] = {0x01, 0x00};                            /* bit 0: IO-Device */
        block(0x02, 0x04, 1, 0x0000, role, 2);                     /* DeviceRole */
    } else if (strcmp(cmd, "set-ip") == 0 && argc == 5) {
        uint8_t ip[12];
        if (ip4(argv[2], ip) || ip4(argv[3], ip + 4) || ip4(argv[4], ip + 8)) return 1;
        /* Set: FrameID 0xFEFD, unicast to the device. BlockQualifier 1 = save (permanent) */
        p = header(MAC_DEVICE, MAC_CONTROLLER, 0xFEFD, 4, 0, 0x00001002, 0);
        block(0x01, 0x02, 1, 0x0001, ip, 12);
    } else if (strcmp(cmd, "set-name") == 0 && argc == 3) {
        const char *reason = validate(argv[2]);
        if (reason) { fprintf(stderr, "name rejected: %s\n", reason); return 1; }
        p = header(MAC_DEVICE, MAC_CONTROLLER, 0xFEFD, 4, 0, 0x00001003, 0);
        block(0x02, 0x02, 1, 0x0001, argv[2], strlen(argv[2]));
    } else if (strcmp(cmd, "validate") == 0 && argc == 3) {
        const char *reason = validate(argv[2]);
        printf("%-28s %s\n", argv[2], reason ? reason : "valid");
        return reason ? 1 : 0;
    } else {
        fprintf(stderr, "wrong command or number of arguments\n");
        return 2;
    }
    close_it(p);
    dump();
    return 0;
}
