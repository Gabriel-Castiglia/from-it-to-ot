#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""22_eni_to_blob.py - Converts an ENI (XML) into a flat binary block for an embedded MainDevice.
Chapter 7, section 7.4. The format is this book's own (it is not that of any product):

  header, 32 bytes, little-endian:
    'ENIP' | version u16 | flags u16 (bit 0 = DC active) | SubDevices u16 | commands u16 |
    cycle_us u32 | dc_ns u32 | payload_length u32 | payload_crc32 u32 | reserved u32
  payload: for each SubDevice, a 16-byte record
    station_addr u16 | vendor u32 | product u32 | output_bits u16 | input_bits u16 | n_cmd u16
  followed by its n_cmd commands, each one 8 bytes plus its data:
    type u8 (0 register, 1 SDO) | transition u8 | address u16 (register or index) |
    subindex u8 | padding u8 | length u16 | data
  In each SubDevice the register commands come first and then the SDOs. That is not the execution
  order: in each transition, the SDOs go before the write to 0x0120 (requesting the new state).

Usage: python3 22_eni_to_blob.py <eni.xml> <output> [--no-dc]
       Writes <output>.bin and <output>.h (a C array to compile into the firmware).
Before writing, it reads the block back with an independent reader and compares the facts
against the XML; if they do not match, it writes NOTHING.
"""
import struct, sys, zlib
import xml.etree.ElementTree as ET

TRANS = {"IP": 1, "PS": 2, "SO": 3, "SP": 4, "OP": 5, "PI": 6, "SI": 7, "OI": 8, "IB": 9, "BI": 10,
         "OS": 11}
REG_DC = {0x0980, 0x0990, 0x09A0}          # SYNC activation, SYNC0 start time and period


def read_eni(path, no_dc):
    """Returns (cycle_us, dc_ns, [SubDevices]) with what the MainDevice needs, nothing more."""
    cfg = ET.parse(path).getroot().find("Config")
    cycle = int(cfg.findtext("Cyclic/CycleTime"))
    subs, dc_ns = [], 0
    for s in cfg.findall("Slave"):
        info = s.find("Info")
        cmds = []
        for c in s.findall("InitCmds/InitCmd"):
            ado = int(c.findtext("Ado"))
            if no_dc and ado in REG_DC:
                continue                                   # the DC configuration is taken out
            for t in c.findall("Transition") or sys.exit("InitCmd without a Transition"):   # may be several
                cmds.append((0, TRANS[t.text], ado, 0, bytes.fromhex(c.findtext("Data"))))
        for c in s.findall("Mailbox/CoE/InitCmds/InitCmd"):
            for t in c.findall("Transition") or sys.exit("InitCmd without a Transition"):
                cmds.append((1, TRANS[t.text], int(c.findtext("Index")),
                             int(c.findtext("SubIndex")), bytes.fromhex(c.findtext("Data"))))
        if s.findtext("DC/CycleTime0") and not no_dc:
            dc_ns = int(s.findtext("DC/CycleTime0"))
        subs.append(dict(addr=int(info.findtext("PhysAddr")), vend=int(info.findtext("VendorId")),
                         prod=int(info.findtext("ProductCode")),
                         out=int(s.findtext("ProcessData/Send/BitLength")),
                         inp=int(s.findtext("ProcessData/Recv/BitLength")), cmds=cmds))
    return cycle, dc_ns, subs


def build(cycle, dc_ns, subs):
    payload = b""
    for s in subs:
        payload += struct.pack("<HIIHHH", s["addr"], s["vend"], s["prod"], s["out"], s["inp"], len(s["cmds"]))
        for type_, tr, address, sub, data in s["cmds"]:
            payload += struct.pack("<BBHBBH", type_, tr, address, sub, 0, len(data)) + data
    ncmd = sum(len(s["cmds"]) for s in subs)
    hdr = struct.pack("<4sHHHHIIIII", b"ENIP", 1, 1 if dc_ns else 0, len(subs), ncmd,
                      cycle, dc_ns, len(payload), zlib.crc32(payload), 0)
    return hdr + payload


def reread(blob):
    """Independent reader: it uses nothing from build(). Returns the facts stated by the block."""
    mag, ver, flags, nsub, ncmd, cycle, dc, length, crc, _ = struct.unpack_from("<4sHHHHIIIII", blob, 0)
    assert mag == b"ENIP" and length == len(blob) - 32 and zlib.crc32(blob[32:]) == crc
    facts = {"subdevices": nsub, "commands": ncmd, "cycle_us": cycle, "dc_ns": dc, "dc_active": flags & 1}
    p = 32
    for k in range(nsub):
        d, f, pr, sa, en, n = struct.unpack_from("<HIIHHH", blob, p); p += 16
        facts["sub%d" % k] = (d, f, pr, sa, en, n)
        for _ in range(n):
            ln = struct.unpack_from("<H", blob, p + 6)[0]; p += 8 + ln
    assert p == len(blob), "extra or missing bytes"
    return facts


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    no_dc = "--no-dc" in sys.argv
    cycle, dc_ns, subs = read_eni(sys.argv[1], no_dc)
    blob = build(cycle, dc_ns, subs)
    expected = {"subdevices": len(subs), "commands": sum(len(s["cmds"]) for s in subs),
                "cycle_us": cycle, "dc_ns": dc_ns, "dc_active": 1 if dc_ns else 0}
    for k, s in enumerate(subs):
        expected["sub%d" % k] = (s["addr"], s["vend"], s["prod"], s["out"], s["inp"], len(s["cmds"]))
    found = reread(blob)
    bad_ones = [k for k in expected if expected[k] != found.get(k)]
    print("facts compared: %d, different: %d" % (len(expected), len(bad_ones)))
    if bad_ones:
        sys.exit("NOT WRITTEN: the block does not say the same as the XML in %s" % bad_ones)
    open(sys.argv[2] + ".bin", "wb").write(blob)
    with open(sys.argv[2] + ".h", "w") as h:
        h.write("/* generated by 22_eni_to_blob.py from %s; do not edit */\n" % sys.argv[1])
        h.write("static const unsigned char eni_blob[%d] = {\n" % len(blob))
        for i in range(0, len(blob), 16):
            h.write("  " + ", ".join("0x%02x" % b for b in blob[i:i + 16]) + ",\n")
        h.write("};\n")
    print("%s.bin: %d bytes (header 32 + payload %d), cycle %d us, DC %s" %
          (sys.argv[2], len(blob), len(blob) - 32, cycle, "%d ns" % dc_ns if dc_ns else "off"))


if __name__ == "__main__":
    main()
