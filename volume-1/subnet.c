/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: subnet.c - work out the network, broadcast, and host range of an address with a prefix */
#include <stdio.h>    /* printf, sscanf                                              */
#include <stdint.h>   /* uint32_t                                                    */

/* Prints an address stored in 32 bits as four numbers separated by dots.
   'name' is the label shown in front; 'ip' is the address. */
static void show(const char *name, uint32_t ip)
{
    printf("%s: %u.%u.%u.%u\n", name,                  /* %s: the label; %u: unsigned */
           (unsigned)(ip >> 24), (unsigned)((ip >> 16) & 0xFF),  /* most significant  */
           (unsigned)((ip >> 8) & 0xFF), (unsigned)(ip & 0xFF)); /* ... to least      */
}

int main(int argc, char *argv[])          /* argc: how many words were typed to run
                                             it; argv: those words, as text             */
{
    unsigned a, b, c, d, prefix;          /* the four bytes and the /n                  */
    if (argc != 2 ||                      /* exactly one argument is needed...          */
        sscanf(argv[1], "%u.%u.%u.%u/%u", &a, &b, &c, &d, &prefix) != 5 ||   /* ...in
                                             this format; sscanf returns the count read */
        a > 255 || b > 255 || c > 255 || d > 255 || prefix > 32) {
        printf("usage: %s a.b.c.d/n   (for example 192.0.2.77/26)\n", argv[0]);
        return 1;                         /* 1 = ended with an error                    */
    }

    uint32_t ip = (a << 24) | (b << 16) | (c << 8) | d;     /* the 4 bytes in one number */
    uint32_t netmask = prefix ? 0xFFFFFFFFu << (32 - prefix) : 0;    /* 'prefix' ones on the
                                             left; with /0 the netmask is all zeros      */
    uint32_t netw = ip & netmask;         /* AND: clears the host part                   */
    uint32_t broadcast = netw | ~netmask; /* OR with inverted netmask: all 1s at the end */

    show("address", ip);
    show("netmask", netmask);
    show("network", netw);
    show("broadcast", broadcast);
    if (prefix <= 30) {                   /* /31 and /32 have no usual host range        */
        show("first", netw + 1);          /* the first number after the network's own    */
        show("last", broadcast - 1);      /* the last one before the broadcast           */
        printf("hosts: %u\n", (unsigned)(broadcast - netw - 1));    /* 2^(32-n) - 2      */
    }
    return 0;
}
