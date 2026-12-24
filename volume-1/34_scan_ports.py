#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# 34_scan_ports.py - A minimal TCP port scanner, to understand what nmap does
# inside. For EACH port in the list it tries to open a TCP connection (the
# three-way handshake of chapter 4): if it connects, the port is OPEN; if it is
# refused right away, it is CLOSED; if nobody answers, it is FILTERED.
#
# It does not replace nmap: it sends no raw SYNs, does not detect versions or
# operating systems, and opens the full connection. It is good for seeing the
# principle and for a quick check with nothing to install (standard library only).
#
# Scanning can hang a device or move a machine: only on a test bench, against a
# device of your own, with nothing connected to its outputs.
#
# Usage:  python3 34_scan_ports.py <host> <port|from-to> ...
# E.g.:   python3 34_scan_ports.py 127.0.0.1 22 80 440-450
import socket
import sys
import time


def state(ip, port, timeout):
    """Returns 'open', 'closed', or 'filtered' for one TCP port."""
    s = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    s.settimeout(timeout)
    try:
        s.connect((ip, port))          # tries the TCP three-way handshake
        return "open"                  # it connected: somebody is listening
    except ConnectionRefusedError:
        return "closed"                # immediate RST: nobody listens, but the host answers
    except (socket.timeout, OSError):
        return "filtered"              # silence, or a network error: firewall, host absent, or no route
    finally:
        s.close()                      # always close, whether it connected or not


def expand(args):
    """Turns '22 80 440-450' into a list of port numbers."""
    ports = []
    for a in args:
        if "-" in a:
            start, until = a.split("-", 1)
            ports.extend(range(int(start), int(until) + 1))
        else:
            ports.append(int(a))
    return ports


def main():
    if len(sys.argv) < 3:
        print("usage: python3 34_scan_ports.py <host> <port|from-to> ...")
        return 2
    host = sys.argv[1]
    try:
        ip = socket.gethostbyname(host)          # name -> IP, only once
    except OSError as e:
        print(f"could not resolve the name {host}: {e}")
        return 1
    try:
        ports = expand(sys.argv[2:])
    except ValueError:                           # something that is not a number
        ports = []
    if not ports or not all(0 < p < 65536 for p in ports):
        print("each port is a number from 1 to 65535, or a from-to range")
        return 2
    t0 = time.monotonic()
    open_ones = 0
    for p in ports:
        e = state(ip, p, timeout=0.5)
        if e != "closed":                        # keep quiet about closed ones (nmap sums up long lists)
            print(f"{host}:{p:<6} {e}")
        if e == "open":
            open_ones += 1
    dt = time.monotonic() - t0
    print(f"# {len(ports)} ports in {dt:.2f} s; {open_ones} open")
    return 0


if __name__ == "__main__":
    sys.exit(main())
