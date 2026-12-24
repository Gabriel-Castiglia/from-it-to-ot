#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""30_modbus_client.py - minimal Modbus TCP client, using only the standard library.

Sends a series of requests (reads, writes, and three deliberate errors), shows each request
and its response in hexadecimal, and leaves everything in a dump for text2pcap (section 7.3).

Usage:  python3 30_modbus_client.py <ip> [port] [dump_file]
It WRITES registers 5, 10, and 11 and turns on coil 3, which on a real device can start a
motor: run it only against the server of section 7.4 or a test bench device.
"""
import socket
import struct
import sys

ip = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 502
dump_file = open(sys.argv[3], "w") if len(sys.argv) > 3 else None


def record(direction, payload):
    """Writes a packet in the format of text2pcap -D: 'O' outbound, 'I' inbound."""
    if not dump_file:
        return
    dump_file.write(direction + "\n")
    for i in range(0, len(payload), 16):
        dump_file.write("%06x " % i + " ".join("%02x" % b for b in payload[i:i + 16]) + "\n")


def receive(s, n):
    """TCP is a stream: keep trying until there are n bytes (section 5.5 of Volume 1)."""
    buf = b""
    while len(buf) < n:
        chunk = s.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("the server closed the connection")
        buf += chunk
    return buf


transaction = 0


def ask(s, unit, pdu, what):
    global transaction
    transaction += 1
    # MBAP: transaction, protocol (always 0), length (unit + PDU), unit. Big-endian (">").
    adu = struct.pack(">HHHB", transaction, 0, len(pdu) + 1, unit) + pdu
    s.sendall(adu)
    record("O", adu)
    hdr = receive(s, 7)
    t, p, length, u = struct.unpack(">HHHB", hdr)
    rest = receive(s, length - 1)
    record("I", hdr + rest)
    print("%-36s -> %s" % (what, adu.hex(" ")))
    print("%-36s <- %s" % ("", (hdr + rest).hex(" ")))
    if t != transaction:
        print("   (!) the transaction in the response does not match the one in the request")
    if rest[0] & 0x80:
        print("   exception %02X in function %02X" % (rest[1], rest[0] & 0x7F))
    return rest


with socket.create_connection((ip, port), timeout=2) as s:
    # 03: read 2 holding registers from address 0 (the "40001" and "40002" of a manual)
    r = ask(s, 1, struct.pack(">BHH", 0x03, 0, 2), "03 read 2 registers from 0")
    print("   values:", struct.unpack(">%dH" % (r[1] // 2), r[2:]))
    # 06: write 230 to register 5
    ask(s, 1, struct.pack(">BHH", 0x06, 5, 230), "06 write 230 to register 5")
    # 16 (0x10): write a 32-bit value (100000) to two registers, high half first
    hi, lo = 100000 >> 16, 100000 & 0xFFFF
    ask(s, 1, struct.pack(">BHHBHH", 0x10, 10, 2, 4, hi, lo), "10 write 100000 to 10 and 11")
    r = ask(s, 1, struct.pack(">BHH", 0x03, 10, 2), "03 read registers 10 and 11")
    a, b = struct.unpack(">HH", r[2:])
    print("   as 32 bits: high first = %d, low first = %d" % (a << 16 | b, b << 16 | a))
    # 05: turn on coil 3 (FF00), and 01: read 8 coils
    ask(s, 1, struct.pack(">BHH", 0x05, 3, 0xFF00), "05 turn on coil 3")
    r = ask(s, 1, struct.pack(">BHH", 0x01, 0, 8), "01 read 8 coils from 0")
    print("   coils 7..0 (coil 0 on the right): {:08b}".format(r[2]))
    # Three deliberate errors
    ask(s, 1, struct.pack(">BHH", 0x03, 99, 2), "03 read 2 from 99 (out of range)")
    ask(s, 1, struct.pack(">BHH", 0x03, 0, 200), "03 read 200 registers (too many)")
    ask(s, 1, struct.pack(">BHH", 0x04, 0, 1), "04 input registers (not implemented)")

if dump_file:
    dump_file.close()
