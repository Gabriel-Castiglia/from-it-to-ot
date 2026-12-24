/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 25_eip_target.c - A minimal EtherNet/IP target, for learning and for testing clients.
 *
 * It handles just enough to show the encapsulation and unconnected explicit messaging:
 *   UDP: ListIdentity.
 *   TCP: ListIdentity, RegisterSession, UnRegisterSession, and SendRRData with a Message
 *        Router that knows only the Identity object (class 0x01, instance 1, attributes 1-7).
 * It has no connections (Forward_Open), no implicit I/O, and none of the TCP/IP and Ethernet
 * Link objects that a real device is required to have: it is NOT a conformant device.
 *
 * Usage: ./25_eip_target [listen_ip] [port] [advertised_ip]
 *        (default 127.0.0.1 44818; advertised_ip is the one that goes inside ListIdentity)
 * Compile: gcc -std=c11 -Wall -Wextra -O2 25_eip_target.c -o 25_eip_target
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

/* EtherNet/IP is little-endian, except for the sockaddr in ListIdentity (big-endian). */
static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

/* The Identity object data of this sample device */
#define VENDOR      0x0000       /* Vendor ID: assigned by ODVA; 0 = no real vendor */
#define DEVICE_TYPE 0x002B       /* 43: Generic Device (keyable) */
#define PRODUCT     0x0001
#define REV_MAJOR   1
#define REV_MINOR   1
#define ID_STATUS   0x0030       /* bits 4-7 = 3: no I/O connections established */
#define SERIAL      0x0000ABCDu
static const char NAME[] = "Sample CIP device";

static uint32_t advertised_ip;   /* in network order */
static uint16_t eip_port;
static uint32_t active_session;  /* 0 = none registered */

/* Copies an Identity attribute into p; returns the bytes, or 0 if it does not exist. */
static size_t identity_attribute(int attr, uint8_t *p)
{
    switch (attr) {
    case 1: put16(p, VENDOR); return 2;
    case 2: put16(p, DEVICE_TYPE); return 2;
    case 3: put16(p, PRODUCT); return 2;
    case 4: p[0] = REV_MAJOR; p[1] = REV_MINOR; return 2;
    case 5: put16(p, ID_STATUS); return 2;
    case 6: put32(p, SERIAL); return 4;
    case 7: p[0] = (uint8_t)strlen(NAME);                /* SHORT_STRING: length + text */
            memcpy(p + 1, NAME, p[0]); return 1u + p[0];
    default: return 0;
    }
}

/* Builds the 0x000C item of ListIdentity (with its item count) and returns the length. */
static size_t identity_item(uint8_t *p)
{
    uint8_t *d = p + 6;                          /* item data, after count, type, and length */
    size_t n = 0;
    put16(d + n, 1); n += 2;                     /* version of the encapsulation protocol */
    uint16_t fam = htons(AF_INET), port = htons(eip_port);
    memcpy(d + n, &fam, 2); memcpy(d + n + 2, &port, 2); /* sockaddr: BIG-endian */
    memcpy(d + n + 4, &advertised_ip, 4);
    memset(d + n + 8, 0, 8); n += 16;
    for (int a = 1; a <= 7; a++)                 /* Identity attributes 1 to 7, in order */
        n += identity_attribute(a, d + n);
    d[n++] = 3;                                  /* device state: 3 = operational */
    put16(p, 1);                                 /* one item */
    put16(p + 2, 0x000C);                        /* type: CIP identity */
    put16(p + 4, (uint16_t)n);
    return 6 + n;
}

/* The Message Router: receives a CIP request and writes the response. */
static size_t router(const uint8_t *q, size_t n, uint8_t *r)
{
    uint8_t status = 0x00;
    size_t payload = 0;
    int cls = -1, inst = -1, attr = -1;
    if (n < 2 || 2u + q[1] * 2u > n) {
        status = 0x04;                           /* path segment error */
    } else {
        const uint8_t *p = q + 2, *end = q + 2 + q[1] * 2;
        while (p < end && status == 0) {         /* logical segments of 8 and 16 bits */
            int type_ = (p[0] >> 2) & 7, v;
            if ((p[0] & 0xE3) == 0x20 && p + 1 < end)      { v = p[1]; p += 2; }
            else if ((p[0] & 0xE3) == 0x21 && p + 3 < end) { v = le16(p + 2); p += 4; }
            else { status = 0x04; break; }
            if (type_ == 0) cls = v; else if (type_ == 1) inst = v; else if (type_ == 4) attr = v;
            else status = 0x04;
        }
    }
    const uint8_t *dq = q + 2 + (n >= 2 ? q[1] * 2 : 0);   /* request data, if any */
    size_t ndq = n >= 2 && 2u + q[1] * 2u <= n ? n - 2 - q[1] * 2u : 0;
    uint8_t serv = n ? q[0] : 0;
    if (status == 0 && (cls != 0x01 || inst < 0 || inst > 1))
        status = 0x05;                           /* path destination unknown */
    else if (status == 0 && inst == 0) {         /* instance 0: attributes of the CLASS */
        if (serv == 0x0E && attr == 1) { put16(r + 4, 1); payload = 2; }   /* class revision */
        else status = (serv == 0x0E) ? 0x14 : 0x08;
    } else if (status == 0) {
        switch (serv) {
        case 0x0E:                               /* Get_Attribute_Single */
            payload = identity_attribute(attr, r + 4);
            if (!payload) status = 0x14;         /* attribute not supported */
            break;
        case 0x01:                               /* Get_Attributes_All */
            for (int a = 1; a <= 7; a++) payload += identity_attribute(a, r + 4 + payload);
            break;
        case 0x10:                               /* Set_Attribute_Single */
            status = identity_attribute(attr, r + 4) ? 0x0E : 0x14;   /* 1-7: read-only */
            break;
        case 0x05:                               /* Reset, with the type as optional data */
            if (ndq && dq[0] > 2) status = 0x20; /* invalid parameter */
            else printf("[target] Reset type %u requested (this simulator does not restart)\n",
                        ndq ? dq[0] : 0);
            break;
        default:
            status = 0x08;                       /* service not supported */
        }
    }
    r[0] = serv | 0x80;                          /* response = service with bit 7 set to 1 */
    r[1] = 0;                                    /* reserved */
    r[2] = status;                               /* general status */
    r[3] = 0;                                    /* no additional status */
    printf("[target] service 0x%02X class 0x%02X inst %d attr %d -> status 0x%02X\n",
           serv, (unsigned)(cls < 0 ? 0 : cls), inst, attr, status);
    return 4 + (status ? 0 : payload);
}

/* Processes a complete encapsulation message and builds the response; 0 = do not respond. */
static size_t process(const uint8_t *m, uint8_t *r, int *close_it)
{
    uint16_t cmd = le16(m), length = le16(m + 2);
    uint32_t ses = le32(m + 4);
    const uint8_t *d = m + 24;
    size_t nr = 0;                               /* data bytes in the response */
    uint32_t status = 0;                         /* ENCAPSULATION status (not CIP) */
    memcpy(r, m, 24);                            /* the header is copied: same context */
    switch (cmd) {
    case 0x0063:                                 /* ListIdentity */
        nr = identity_item(r + 24);
        printf("[target] ListIdentity\n");
        break;
    case 0x0065:                                 /* RegisterSession */
        if (length != 4 || le16(d) != 1) {
            status = length != 4 ? 0x0065 : 0x0069;  /* invalid length, or version not supported */
        } else {
            active_session = 0x00010000u + (uint32_t)(rand() & 0xFFFF);
            ses = active_session;
            memcpy(r + 24, d, 4); nr = 4;        /* version and options are returned */
        }
        printf("[target] RegisterSession -> session 0x%08X\n", (unsigned)ses);
        break;
    case 0x0066:                                 /* UnRegisterSession: no response */
        printf("[target] UnRegisterSession\n");
        *close_it = 1;
        return 0;
    case 0x006F:                                 /* SendRRData: unconnected explicit */
        if (ses == 0 || ses != active_session) { status = 0x0064; break; }   /* invalid session */
        if (length < 16 || le16(d + 6) != 2 || le16(d + 8) != 0x0000 || le16(d + 12) != 0x00B2 ||
            16u + le16(d + 14) > length) { status = 0x0003; break; }         /* incorrect data */
        memset(r + 24, 0, 8); put16(r + 30, 2);  /* interface handle, timeout, 2 items */
        put16(r + 32, 0x0000); put16(r + 34, 0); /* null address item */
        put16(r + 36, 0x00B2);                   /* unconnected data item */
        nr = router(d + 16, le16(d + 14), r + 40);
        put16(r + 38, (uint16_t)nr);
        nr += 16;
        break;
    default:
        status = 0x0001;                         /* command not supported */
        printf("[target] command 0x%04X not supported\n", cmd);
    }
    if (status) nr = 0;
    put16(r + 2, (uint16_t)nr);
    put32(r + 4, ses);
    put32(r + 8, status);
    return 24 + nr;
}

/* TCP is a stream: you have to read exactly n bytes (chapter 5 of Volume 1). */
static int read_exact(int s, uint8_t *b, size_t n)
{
    size_t h = 0;
    while (h < n) {
        ssize_t k = recv(s, b + h, n - h, 0);
        if (k <= 0) return -1;
        h += (size_t)k;
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *listen_ip = argc > 1 ? argv[1] : "127.0.0.1";
    eip_port = (uint16_t)(argc > 2 ? atoi(argv[2]) : 44818);
    struct sockaddr_in addr = { .sin_family = AF_INET, .sin_port = htons(eip_port) };
    if (inet_pton(AF_INET, listen_ip, &addr.sin_addr) != 1) { fprintf(stderr, "invalid ip\n"); return 2; }
    advertised_ip = addr.sin_addr.s_addr;
    if (argc > 3) inet_pton(AF_INET, argv[3], &advertised_ip);

    int one = 1;
    int lt = socket(AF_INET, SOCK_STREAM, 0), lu = socket(AF_INET, SOCK_DGRAM, 0);
    setsockopt(lt, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);   /* restart without waiting */
    if (bind(lt, (struct sockaddr *)&addr, sizeof addr) < 0 || listen(lt, 1) < 0 ||
        bind(lu, (struct sockaddr *)&addr, sizeof addr) < 0) { perror("bind"); return 1; }
    printf("[target] listening on %s:%u (TCP and UDP)\n", listen_ip, eip_port);
    fflush(stdout);

    int cli = -1;
    uint8_t m[600], r[600];
    for (;;) {
        struct pollfd pf[3] = { { cli < 0 ? lt : -1, POLLIN, 0 }, { lu, POLLIN, 0 }, { cli, POLLIN, 0 } };
        if (poll(pf, cli >= 0 ? 3 : 2, -1) < 0) break;
        if (pf[1].revents & POLLIN) {            /* UDP: one datagram = one message */
            struct sockaddr_in from; socklen_t l = sizeof from; int close_it = 0;
            ssize_t k = recvfrom(lu, m, sizeof m, 0, (struct sockaddr *)&from, &l);
            if (k >= 24 && le16(m) == 0x0063)    /* over UDP, only ListIdentity is answered */
                sendto(lu, r, process(m, r, &close_it), 0, (struct sockaddr *)&from, l);
        }
        if ((pf[0].revents & POLLIN) && cli < 0) /* one TCP client at a time */
            cli = accept(lt, NULL, NULL);
        else if (cli >= 0 && (pf[2].revents & (POLLIN | POLLHUP))) {
            int close_it = 0;
            if (read_exact(cli, m, 24) < 0 || le16(m + 2) > sizeof m - 24 ||
                read_exact(cli, m + 24, le16(m + 2)) < 0) {
                close_it = 1;                    /* the client hung up or sent something huge */
            } else {
                size_t nr = process(m, r, &close_it);
                if (nr) send(cli, r, nr, MSG_NOSIGNAL);
            }
            if (close_it) { close(cli); cli = -1; active_session = 0; }
        }
        fflush(stdout);
    }
    return 0;
}
