/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* 25_mcast.c - Which multicast addresses an EtherNet/IP device uses by default.
 *
 * The algorithm in the specification (EtherNet/IP, TCP/IP object, attribute 9) starts from
 * the base address 239.192.1.0 and hands out blocks of 32 addresses according to the host
 * number (the part of the IP address that the netmask does not cover).
 *
 * Usage: ./25_mcast <ip> <netmask>       e.g.: ./25_mcast 192.0.2.10 255.255.255.0
 * Compile: gcc -std=c11 -Wall -Wextra -O2 25_mcast.c -o 25_mcast
 */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdint.h>
#include <arpa/inet.h>

#define CIP_MCAST_BASE 0xEFC00100u   /* 239.192.1.0 */
#define CIP_MCAST_NUM  32u           /* addresses per device, by default */

static void print_addr(const char *label, uint32_t ip)  /* ip in host order */
{
    struct in_addr a = { .s_addr = htonl(ip) };          /* inet_ntop expects network order */
    char txt[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &a, txt, sizeof txt);
    printf("%s %s (0x%08X)\n", label, txt, (unsigned)ip);
}

int main(int argc, char **argv)
{
    struct in_addr ip, mask;
    if (argc != 3 || inet_pton(AF_INET, argv[1], &ip) != 1 || inet_pton(AF_INET, argv[2], &mask) != 1) {
        fprintf(stderr, "usage: %s <ip> <netmask>\n", argv[0]);
        return 2;
    }
    uint32_t h_ip = ntohl(ip.s_addr), h_m = ntohl(mask.s_addr);
    uint32_t host = h_ip & ~h_m;                  /* host number within the subnet */
    uint32_t index = (host - 1) & 0x3FF;          /* only 10 bits: 1024 possible blocks */
    uint32_t begin = CIP_MCAST_BASE + index * CIP_MCAST_NUM;

    printf("host number            %u\n", (unsigned)host);
    printf("block index            %u (from 0 to 1023)\n", (unsigned)index);
    print_addr("first multicast       ", begin);      /* labels of the same width */
    print_addr("last multicast        ", begin + CIP_MCAST_NUM - 1);
    return 0;
}
