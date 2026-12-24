# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 29_slmp_read.py - read words from a device over SLMP (binary 3E frame, 0x0401).
# Usage: python3 29_slmp_read.py <ip> <port> <D|W> <first> <count>
#        python3 29_slmp_read.py demo    starts a toy SLMP server on this PC and queries it
# Uses only the standard library. It is a model written for this book (section 6.5).
import socket, struct, sys, threading

CODE = {"D": 0xA8, "W": 0xB4}        # device code: D (data), W (link register)


def request(dev, first, count):
    """Builds the request frame. All the numbers are little-endian."""
    body = struct.pack("<HHH", 0x0010, 0x0401, 0x0000)    # timer, command, subcommand
    body += struct.pack("<I", first)[:3]                  # head device number: 3 bytes
    body += bytes([CODE[dev]]) + struct.pack("<H", count)
    # 50 00: 3E request. Network 00, station FF, module 03FF, multidrop 00: "the device I am talking to"
    return bytes.fromhex("5000 00 ff ff03 00") + struct.pack("<H", len(body)) + body


def response(frame):
    """Returns (end code, words). Code 0 = no error."""
    if frame[:2] != b"\xd0\x00":                          # D0 00: 3E response
        raise ValueError("not a 3E response")
    length, end = struct.unpack_from("<HH", frame, 7)     # the length counts from the end code on
    payload = frame[11:9 + length]
    if end:
        return end, []
    return end, list(struct.unpack("<%dH" % (len(payload) // 2), payload))


def toy_server(sock):
    """A device with D100 = 1000, D101 = 2000, D102 = 3000, and nothing beyond D199."""
    memory = {100: 1000, 101: 2000, 102: 3000}
    while True:
        q, origin = sock.recvfrom(1500)
        first = int.from_bytes(q[15:18], "little")
        n = struct.unpack_from("<H", q, 19)[0]
        if first + n > 200:                               # out of range: end code C056
            r = struct.pack("<H", 0xC056)
        else:
            values = [memory.get(first + i, 0) for i in range(n)]
            r = struct.pack("<H%dH" % n, 0, *values)      # end code 0 and the words
        hdr = bytes.fromhex("d000 00 ff ff03 00") + struct.pack("<H", len(r))
        sock.sendto(hdr + r, origin)


def read_it(ip, port, dev, first, count):
    q = request(dev, first, count)
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.settimeout(5.0)                                 # UDP gives no notice when something is lost
        s.sendto(q, (ip, port))
        r, _ = s.recvfrom(1500)
    print("request :", q.hex(" "))
    print("response:", r.hex(" "))
    end, words = response(r)
    if end:
        print("end code 0x%04X: the device rejected the request" % end)
    for i, v in enumerate(words):
        print(("W%X = %d" if dev == "W" else "D%d = %d") % (first + i, v))   # W numbers are in hexadecimal


if sys.argv[1:] == ["demo"]:
    srv = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    srv.bind(("127.0.0.1", 0))                            # any free port
    threading.Thread(target=toy_server, args=(srv,), daemon=True).start()
    read_it("127.0.0.1", srv.getsockname()[1], "D", 100, 3)
    read_it("127.0.0.1", srv.getsockname()[1], "D", 198, 4)
else:
    read_it(sys.argv[1], int(sys.argv[2]), sys.argv[3], int(sys.argv[4]), int(sys.argv[5]))
