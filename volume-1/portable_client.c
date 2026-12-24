/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: portable_client.c - the same TCP client for Linux and for Windows */
#ifdef _WIN32                                  /* defined by the compiler on Windows  */
  #include <winsock2.h>                        /* the Windows sockets API             */
  #include <ws2tcpip.h>                        /* inet_pton on Windows                */
  typedef SOCKET sock_t;                       /* on Windows a socket is not an int   */
  #define CLOSE_SOCK(s) closesocket(s)
  #define LAST_ERROR    WSAGetLastError()      /* the errno of Windows sockets        */
  #define IS_INVALID(s) ((s) == INVALID_SOCKET)
#else                                          /* Linux: as in tcp_server.c, and...   */
  #include <unistd.h>
  #include <errno.h>                           /* ...errno, number of the last error  */
  #include <arpa/inet.h>
  #include <sys/socket.h>
  typedef int sock_t;
  #define CLOSE_SOCK(s) close(s)
  #define LAST_ERROR    errno
  #define IS_INVALID(s) ((s) < 0)
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char *argv[])
{
    if (argc != 3) { fprintf(stderr, "usage: %s IP PORT\n", argv[0]); return 1; }
#ifdef _WIN32
    WSADATA w;                                 /* Windows requires library startup    */
    if (WSAStartup(MAKEWORD(2, 2), &w) != 0) { fprintf(stderr, "WSAStartup\n"); return 1; }
#endif
    sock_t s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (IS_INVALID(s)) { fprintf(stderr, "socket: error %d\n", LAST_ERROR); return 1; }

    struct sockaddr_in d;
    memset(&d, 0, sizeof d);
    d.sin_family = AF_INET;
    d.sin_port = htons((unsigned short)atoi(argv[2]));
    if (inet_pton(AF_INET, argv[1], &d.sin_addr) != 1) { fprintf(stderr, "invalid IP\n"); return 1; }

    if (connect(s, (struct sockaddr *)&d, sizeof d) != 0) {
        fprintf(stderr, "connect: error %d\n", LAST_ERROR);     /* 10061 on Windows and
                                                   111 on Linux: connection refused   */
        CLOSE_SOCK(s);
        return 1;
    }
    const char *msg = "hello\n";
    send(s, msg, (int)strlen(msg), 0);         /* on Windows the length is an int     */
    char buf[256];
    int n = (int)recv(s, buf, (int)sizeof buf - 1, 0);
    if (n > 0) { buf[n] = '\0'; printf("response: %s", buf); }
    CLOSE_SOCK(s);
#ifdef _WIN32
    WSACleanup();                              /* and library cleanup at the end      */
#endif
    return 0;
}
