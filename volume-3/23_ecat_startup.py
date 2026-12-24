#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""23_ecat_startup.py - Makes the capture of an EtherCAT startup, from Init to Op (section 8.2).
Imaginary network: a single SubDevice with 4 bytes of outputs and 4 of inputs. The identity is
made up (Vendor ID 0x12345678). It uses the parts of 23_ecat_pcap.py, which has to be in
the same folder. Each frame leaves (WKC 0, U/L bit at 0) and returns (WKC added up, U/L bit at 1).

Usage: python3 23_ecat_startup.py startup.pcap
"""
import importlib, struct, sys

pc = importlib.import_module("23_ecat_pcap")          # the name starts with a digit
ADDR = 0x03E9                                         # station address assigned to it: 1001
packets, t, idx = [], 0.0, 0


def round_trip(cmd, adp, ado, payload, wkc, return_payload=None):
    """Adds the outbound and return copies of a one-datagram frame; moves the clock 100 µs forward.
    In APWR (2) and BRD (7), the SubDevice adds 1 to the ADP: it returns one higher than it left."""
    global t, idx
    packets.append((t, pc.frame([pc.datagram(cmd, idx, adp, ado, payload, 0)], False)))
    returned = return_payload if return_payload is not None else payload
    return_adp = adp + 1 if cmd in (2, 7) else adp
    packets.append((t + 12e-6, pc.frame([pc.datagram(cmd, idx, return_adp, ado, returned, wkc)], True)))
    t += 100e-6; idx = (idx + 1) & 0xFF


def u16(v): return struct.pack("<H", v)
def u32(v): return struct.pack("<I", v)
def sm(begin, length, control): return struct.pack("<HHBBBB", begin, length, control, 0, 1, 0)
def fmmu(logical, physical, type_): return struct.pack("<IHBBHBBB3x", logical, 4, 0, 7, physical, 0, type_, 1)


def sdo_write(index, sub, value, size, counter):
    """Expedited SDO request (value in the same frame) to SM0 and its response, read from SM1."""
    mbx = struct.pack("<HHBB", 10, 0, 0, 0x03 | counter << 4)        # type 3 = CoE
    command = 0x23 | (4 - size) << 2                                  # expedited download, n = 4 - size
    request = mbx + u16(2 << 12) + struct.pack("<BHB", command, index, sub) + value.ljust(4, b"\0")
    round_trip(5, ADDR, 0x1000, request.ljust(128, b"\0"), 1)        # FPWR to the output mailbox
    resp = mbx + u16(3 << 12) + struct.pack("<BHB", 0x60, index, sub) + bytes(4)
    round_trip(4, ADDR, 0x1080, bytes(128), 1, resp.ljust(128, b"\0"))   # FPRD from the input mailbox


def main():
    round_trip(7, 0, 0x0000, bytes(2), 1)                            # BRD: how many SubDevices there are
    round_trip(2, 0, 0x0010, u16(ADDR), 1)                           # APWR: station address 1001
    for word, value in ((0x08, 0x12345678), (0x0A, 0x00000001), (0x0C, 0x00010000)):
        round_trip(5, ADDR, 0x0502, u16(0x0100) + u32(word), 1)      # FPWR: read that word of the SII
        round_trip(4, ADDR, 0x0508, bytes(4), 1, u32(value))         # FPRD: the data that was read
    round_trip(5, ADDR, 0x0800, sm(0x1000, 128, 0x26) + sm(0x1080, 128, 0x22), 1)    # SM0 and SM1
    round_trip(5, ADDR, 0x0120, u16(0x0002), 1)                      # FPWR AL control: Pre-Op
    round_trip(4, ADDR, 0x0130, bytes(2), 1, u16(0x0002))            # FPRD AL status: Pre-Op
    c = 1
    for index, pdo in ((0x1C12, 0x1600), (0x1C13, 0x1A00)):          # PDO assignment by SDO
        for sub, value, size in ((0, b"\0", 1), (1, u16(pdo), 2), (0, b"\1", 1)):
            sdo_write(index, sub, value, size, c); c = c % 7 + 1
    round_trip(5, ADDR, 0x0810, sm(0x1100, 4, 0x64) + sm(0x1180, 4, 0x20), 1)        # SM2 and SM3
    round_trip(5, ADDR, 0x0600, fmmu(0x00010000, 0x1100, 2) + fmmu(0x00010004, 0x1180, 1), 1)
    round_trip(5, ADDR, 0x0120, u16(0x0004), 1)                      # request Safe-Op
    round_trip(4, ADDR, 0x0130, bytes(2), 1, u16(0x0004))
    for _ in range(2):                                               # Safe-Op: takes outputs, not applied yet
        round_trip(12, 0, 0x0001, bytes(8), 3, bytes(4) + u32(0x00001237))
    round_trip(5, ADDR, 0x0120, u16(0x0008), 1)                      # request Op
    round_trip(4, ADDR, 0x0130, bytes(2), 1, u16(0x0008))
    for _ in range(2):                                               # Op: now it also applies the outputs
        round_trip(12, 0, 0x0001, bytes(8), 3, bytes(4) + u32(0x00001237))
    pc.write_pcap(sys.argv[1], packets)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main()
