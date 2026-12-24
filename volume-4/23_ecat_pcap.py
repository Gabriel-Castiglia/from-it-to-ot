#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""23_ecat_pcap.py - Makes an EtherCAT capture (.pcap) to practice filters without a real network.
Section 8.2 of Volume 3. It imitates what you capture on the network card of a MainDevice: each
frame appears twice, when it leaves (WKC at 0) and when it returns (WKC added up by the SubDevices).

Imaginary network: 3 SubDevices; two with inputs and outputs and one with inputs only, so the
cyclic LRW returns with WKC = 3 + 3 + 1 = 7 and the BRD of the AL status with WKC = 3. In a BRD each
SubDevice also adds 1 to the ADP: it leaves with 0 and returns with 3.
In cycle 6 one of the devices with inputs and outputs drops to Safe-Op with an error: it keeps providing
inputs but disables its output SyncManager (adds 1 instead of 3), so the LRW returns with WKC 5 and the
BRD with 0x001C (the OR of 0x0008 and 0x0014). There is also an SDO read of 0x6041 through the mailbox.

Usage: python3 23_ecat_pcap.py output.pcap
"""
import struct, sys

MAC_MD = bytes.fromhex("00005e005301")         # MAC of the MainDevice: documentation range, U/L bit at 0
BCAST = b"\xff" * 6                            # EtherCAT usually sends to broadcast


def datagram(cmd, idx, adp, ado, payload, wkc, has_more=False):
    """10-byte header + data + 2-byte WKC (section 1.2 of Volume 3)."""
    length = len(payload) | (0x8000 if has_more else 0)   # bit 15 = "another datagram follows"
    return struct.pack("<BBHHHH", cmd, idx, adp, ado, length, 0) + payload + struct.pack("<H", wkc)


def frame(datagrams, returning):
    """Ethernet frame with EtherType 0x88A4. On the way back, the first SubDevice has already set to 1
    the U/L bit (0x02 of the first byte) of the source MAC: that tells it apart from the outbound one."""
    body = b"".join(datagrams)
    ecat_hdr = struct.pack("<H", len(body) | (1 << 12))    # 11 bits of length, type 1 = commands
    source = bytes([MAC_MD[0] | 0x02]) + MAC_MD[1:] if returning else MAC_MD
    t = BCAST + source + b"\x88\xa4" + ecat_hdr + body
    return t + b"\x00" * max(0, 60 - len(t))                 # padding up to the Ethernet minimum


def write_pcap(name, packets):
    """packets: list of (seconds since the start, bytes of the frame)."""
    with open(name, "wb") as f:
        f.write(struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))   # pcap header, Ethernet
        for ts, p in packets:
            secs = int(ts); us = int(round((ts - secs) * 1e6))
            f.write(struct.pack("<IIII", 1_700_000_000 + secs, us, len(p), len(p)) + p)
    print("%s: %d frames" % (name, len(packets)))


def lrw_brd(idx, outputs, inputs, wkc_lrw, al, wkc_brd, returning):
    lrw = datagram(12, idx, 0x0000, 0x0001, outputs + inputs, wkc_lrw, True)  # logical address 0x00010000
    adp = 3 if returning else 0                            # each SubDevice added 1 to the ADP
    brd = datagram(7, idx + 1, adp, 0x0130, struct.pack("<H", al), wkc_brd)
    return frame([lrw, brd], returning)


def sdo_read(idx, adp, returning):
    """FPWR to the output mailbox (SM0 at 0x1000): read request (upload) for 0x6041:00."""
    mbx = struct.pack("<HHBB", 10, 0, 0, 0x13)            # length 10, priority 0, type 3 = CoE, counter 1
    coe = struct.pack("<H", 2 << 12)                      # service 2 = SDO request
    sdo = struct.pack("<BHB", 0x40, 0x6041, 0) + b"\x00" * 4   # 0x40 = initiate upload
    payload = (mbx + coe + sdo).ljust(32, b"\x00")
    return frame([datagram(5, idx, adp, 0x1000, payload, 1 if returning else 0)], returning)


def main():
    packets, t = [], 0.0
    out = bytes(4)
    for cycle in range(10):
        inp = struct.pack("<HH", 0x1237, cycle * 10)       # a statusword and a position
        error = (cycle == 6)
        packets.append((t, lrw_brd(2 * cycle, out, bytes(8), 0, 0, 0, False)))           # leaves
        packets.append((t + 18e-6, lrw_brd(2 * cycle, out, inp + bytes(4),
                                           5 if error else 7, 0x001C if error else 0x0008, 3,
                                           True)))                                          # returns
        if cycle == 3:                                    # one SDO between two cycles
            packets.append((t + 400e-6, sdo_read(0x40, 0x03E9, False)))
            packets.append((t + 420e-6, sdo_read(0x40, 0x03E9, True)))
        t += 0.001
    write_pcap(sys.argv[1], packets)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main()
