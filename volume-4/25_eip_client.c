/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 25_eip_client.c - A minimal EtherNet/IP originator: ListIdentity over UDP and
 * unconnected explicit messaging (RegisterSession + SendRRData) over TCP.
 *
 * Usage: ./25_eip_client <ip> [port] [prefix]
 *        With a prefix, it leaves <prefix>_udp.txt and <prefix>_tcp.txt with each message in the
 *        format that text2pcap -D reads (I = inbound, O = outbound), to open them in Wireshark.
 *        It writes an attribute and sends a service that does not exist: run it only against
 *        25_eip_target or a test bench device, never against one that controls a machine.
 * Compile: gcc -std=c11 -Wall -Wextra -O2 25_eip_client.c -o 25_eip_client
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

static uint16_t le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)le16(p) | ((uint32_t)le16(p + 2) << 16); }
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

static FILE *f_udp, *f_tcp;      /* dumps for text2pcap (they can be NULL) */
static uint32_t context = 0;     /* Sender Context: a different one for each request */

static void dump(FILE *f, char dir, const uint8_t *b, size_t n)
{
    if (!f) return;
    fprintf(f, "%c\n", dir);                     /* I or O before each packet */
    for (size_t i = 0; i < n; i++) {
        if (i % 16 == 0)                         /* each line starts with its offset */
            fprintf(f, "%s%06zx", i ? "\n" : "", i);
        fprintf(f, " %02x", b[i]);
    }
    fprintf(f, "\n");
}

/* Encapsulation header: 24 bytes, always the same fields. */
static void header(uint8_t *m, uint16_t cmd, uint16_t length, uint32_t session)
{
    memset(m, 0, 24);
    put16(m, cmd);                               /* command */
    put16(m + 2, length);                        /* length of what follows the header */
    put32(m + 4, session);                       /* session handle */
    /* m+8: status (0 in requests) */
    put32(m + 12, ++context);                    /* sender context: the target returns it unchanged */
    /* m+20: options (0) */
}

static int read_exact(int s, uint8_t *b, size_t n)
{
    for (size_t h = 0; h < n; ) {
        ssize_t k = recv(s, b + h, n - h, 0);
        if (k <= 0) return -1;
        h += (size_t)k;
    }
    return 0;
}

/* Sends a message over TCP and waits for the complete response; returns its total length. */
static int round_trip(int s, const uint8_t *m, size_t n, uint8_t *r, size_t max)
{
    dump(f_tcp, 'O', m, n);
    if (send(s, m, n, MSG_NOSIGNAL) != (ssize_t)n) return -1;
    if (read_exact(s, r, 24) < 0 || 24u + le16(r + 2) > max || read_exact(s, r + 24, le16(r + 2)) < 0)
        return -1;
    dump(f_tcp, 'I', r, 24u + le16(r + 2));
    return 24 + le16(r + 2);
}

static void list_identity(const struct sockaddr_in *dst)
{
    uint8_t m[24], r[600];
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    header(m, 0x0063, 0, 0);                     /* ListIdentity: no data, no session */
    dump(f_udp, 'O', m, 24);
    sendto(s, m, 24, 0, (const struct sockaddr *)dst, sizeof *dst);
    struct pollfd pf = { s, POLLIN, 0 };
    if (poll(&pf, 1, 1000) <= 0) { printf("ListIdentity: nobody answered within 1 s\n"); close(s); return; }
    ssize_t k = recv(s, r, sizeof r, 0);
    close(s);
    if (k < 24 + 6 + 34) { printf("ListIdentity: short response\n"); return; }
    dump(f_udp, 'I', r, (size_t)k);
    const uint8_t *d = r + 24 + 6;               /* after the header, count, type, and length */
    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, d + 6, ip, sizeof ip);    /* sockaddr: big-endian, as in a socket */
    printf("ListIdentity: item 0x%04X, %u bytes\n", le16(r + 26), le16(r + 28));
    printf("  advertised socket  %s:%u\n", ip, (unsigned)((d[4] << 8) | d[5]));
    printf("  vendor 0x%04X  type 0x%04X  product 0x%04X  revision %u.%u\n",
           le16(d + 18), le16(d + 20), le16(d + 22), d[24], d[25]);
    printf("  status 0x%04X  serial 0x%08X  name \"%.*s\"  device state %u\n",
           le16(d + 26), (unsigned)le32(d + 28), d[32], (const char *)(d + 33), d[33 + d[32]]);
}

/* A CIP request over SendRRData: null address item + unconnected data item. */
static void request(int s, uint32_t ses, const uint8_t *cip, size_t n)
{
    uint8_t m[128], r[600];
    header(m, 0x006F, (uint16_t)(16 + n), ses);
    memset(m + 24, 0, 6); put16(m + 30, 2);      /* interface handle (0 = CIP), timeout, two items */
    put16(m + 32, 0x0000); put16(m + 34, 0);     /* null address: there is no connection */
    put16(m + 36, 0x00B2); put16(m + 38, (uint16_t)n);   /* unconnected data */
    memcpy(m + 40, cip, n);
    printf("> ctx %u  CIP:", (unsigned)context);
    for (size_t i = 0; i < n; i++) printf(" %02X", cip[i]);
    int k = round_trip(s, m, 40 + n, r, sizeof r);
    if (k < 24) { printf("\n  no response\n"); return; }
    if (le32(r + 8) != 0) {                      /* the ENCAPSULATION failed, not CIP */
        printf("\n< encapsulation status 0x%04X (it did not reach CIP)\n", (unsigned)le32(r + 8));
        return;
    }
    if (k < 44) { printf("\n  CIP response cut short\n"); return; }
    const uint8_t *c = r + 40;                   /* the CIP response from the Message Router */
    printf("\n< ctx %u  CIP:", (unsigned)le32(r + 12));
    for (int i = 0; i < k - 40 && i < 24; i++) printf(" %02X", c[i]);
    printf("   -> general status 0x%02X\n", c[2]);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s <ip> [port] [prefix]\n", argv[0]); return 2; }
    struct sockaddr_in dst = { .sin_family = AF_INET,
                               .sin_port = htons((uint16_t)(argc > 2 ? atoi(argv[2]) : 44818)) };
    if (inet_pton(AF_INET, argv[1], &dst.sin_addr) != 1) { fprintf(stderr, "invalid ip\n"); return 2; }
    if (argc > 3) {
        char n[256];
        snprintf(n, sizeof n, "%s_udp.txt", argv[3]); f_udp = fopen(n, "w");
        snprintf(n, sizeof n, "%s_tcp.txt", argv[3]); f_tcp = fopen(n, "w");
    }

    list_identity(&dst);                         /* 1. who are you? (UDP, no session) */

    int s = socket(AF_INET, SOCK_STREAM, 0);     /* 2. TCP session */
    if (connect(s, (struct sockaddr *)&dst, sizeof dst) < 0) { perror("connect"); return 1; }
    uint8_t m[28], r[600];
    header(m, 0x0065, 4, 0);
    put16(m + 24, 1); put16(m + 26, 0);          /* protocol version 1, options 0 */
    if (round_trip(s, m, 28, r, sizeof r) < 0 || le32(r + 8)) { printf("RegisterSession failed\n"); return 1; }
    uint32_t ses = le32(r + 4);
    printf("RegisterSession: session 0x%08X\n", (unsigned)ses);

    static const uint8_t p1[] = { 0x0E, 0x03, 0x20, 0x01, 0x24, 0x01, 0x30, 0x01 };  /* attr 1 */
    static const uint8_t p2[] = { 0x0E, 0x03, 0x20, 0x01, 0x24, 0x01, 0x30, 0x07 };  /* attr 7 */
    static const uint8_t p3[] = { 0x0E, 0x03, 0x20, 0x01, 0x24, 0x01, 0x30, 0x19 };  /* attr 25 */
    static const uint8_t p4[] = { 0x0E, 0x03, 0x20, 0xF5, 0x24, 0x01, 0x30, 0x08 };  /* TCP/IP */
    static const uint8_t p5[] = { 0x10, 0x03, 0x20, 0x01, 0x24, 0x01, 0x30, 0x07, 0x01, 0x41 };
    static const uint8_t p6[] = { 0x4B, 0x02, 0x20, 0x01, 0x24, 0x01 };              /* 0x4B */
    request(s, ses, p1, sizeof p1);
    request(s, ses, p2, sizeof p2);
    request(s, ses, p3, sizeof p3);
    request(s, ses, p4, sizeof p4);
    request(s, ses, p5, sizeof p5);
    request(s, ses, p6, sizeof p6);
    request(s, ses + 1, p1, sizeof p1);          /* on purpose: wrong session */

    header(m, 0x0066, 0, ses);                   /* 3. close the session (no response) */
    dump(f_tcp, 'O', m, 24);
    send(s, m, 24, MSG_NOSIGNAL);
    close(s);
    if (f_udp) fclose(f_udp);
    if (f_tcp) fclose(f_tcp);
    return 0;
}
