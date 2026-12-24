#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""28_startup_pcap.py - Builds the capture (.pcap) of a PROFINET IO-Device starting up.
Chapter 5, section 5.1. It imitates what a PC sees on the device's mirror port: the name
(DCP), the connection (Connect, Write, PrmEnd, ApplicationReady), the cyclic I/O, one LLDP, and
a diagnosis alarm with its acknowledgment.

It is a capture for learning to read and filter, not one from a real device:
  - the Connect carries only the AR block (a real one also brings the IO CRs, the Alarm CR,
    and the list of expected submodules, section 4.5);
  - the MACs are from the documentation block (00:00:5E:00:53:xx), the IPs from 192.0.2.0/24,
    the VendorID is 0x0000, and the DeviceID is 0x0001;
  - the I/O goes every 1 ms, and only a few frames of each stretch are written.

Usage: python3 28_startup_pcap.py startup.pcap
"""
import struct, sys, uuid

MAC_PLC = bytes.fromhex("00005e005301")      # controller
MAC_DEV = bytes.fromhex("00005e005310")      # IO-Device (interface port)
MAC_P1 = bytes.fromhex("00005e005311")       # IO-Device, port 1 (LLDP goes out with the port MAC)
IP_PLC, IP_DEV = bytes([192, 0, 2, 1]), bytes([192, 0, 2, 10])
NAME = b"io-lft-01"
AR_UUID = uuid.UUID("6a2c6f00-0000-4000-8000-000000000001")
ACTIVITY = uuid.UUID("6a2c6f00-0000-4000-8000-0000000000a1")
IF_DEVICE = uuid.UUID("dea00001-6c97-11d1-8271-00a02442df7d")     # RPC interface of the IO-Device
IF_CONTROLLER = uuid.UUID("dea00002-6c97-11d1-8271-00a02442df7d")  # RPC interface of the controller
OBJ_DEVICE = uuid.UUID("dea00000-6c97-11d1-8271-000100010000")    # instance 1, DeviceID 1, VendorID 0
OBJ_PLC = uuid.UUID("dea00000-6c97-11d1-8271-000100020000")
PLC_PORT = 0xC001                                                 # ephemeral UDP port of the controller


def eth(dst, src, type_, body, vlan=False, prio=6):
    """Ethernet frame; with vlan=True it adds the 802.1Q tag with priority 6, or prio (section 4.1)."""
    hdr = dst + src + (struct.pack(">HH", 0x8100, prio << 13) if vlan else b"") + struct.pack(">H", type_)
    t = hdr + body
    return t + b"\x00" * max(0, 60 - len(t))                       # padding up to the Ethernet minimum


def ipv4_udp(src, dst, sport, dport, payload):
    udp = struct.pack(">HHHH", sport, dport, 8 + len(payload), 0) + payload   # UDP checksum 0 = none
    hdr = struct.pack(">BBHHHBBH4s4s", 0x45, 0, 20 + len(udp), 1, 0, 64, 17, 0, src, dst)
    s = sum(struct.unpack(">10H", hdr))
    s = (s & 0xFFFF) + (s >> 16); s = (s & 0xFFFF) + (s >> 16)
    return hdr[:10] + struct.pack(">H", ~s & 0xFFFF) + hdr[12:] + udp


def block(type_, content):
    """PNIO block: type, length (counted from the version), and version 1.0. Big endian."""
    return struct.pack(">HHBB", type_, len(content) + 2, 1, 0) + content


def rpc(ptype, iface, obj, opnum, seq, body):
    """Connectionless DCE/RPC header (80 bytes), with little endian representation."""
    return (struct.pack("<BBBB3sB", 4, ptype, 0x20, 0, b"\x10\x00\x00", 0)
            + obj.bytes_le + iface.bytes_le + ACTIVITY.bytes_le
            + struct.pack("<IIIHHHHHBB", 0, 1, seq, opnum, 0xFFFF, 0xFFFF, len(body), 0, 0, 0)
            + body)


def ndr_request(payload):
    """NDR arguments of a request: ArgsMaximum, ArgsLength, and the byte array."""
    return struct.pack("<IIIII", 1024, len(payload), 1024, 0, len(payload)) + payload


def ndr_response(payload):
    """Response: PNIOStatus (0 = good), ArgsLength, and the array."""
    return b"\x00\x00\x00\x00" + struct.pack("<IIII", len(payload), 1024, 0, len(payload)) + payload


def request(opnum, seq, payload, from_device=False):
    """RPC request. The controller's go to the device interface; ApplicationReady, the other way."""
    if from_device:
        r = rpc(0, IF_CONTROLLER, OBJ_PLC, opnum, seq, ndr_request(payload))
        return eth(MAC_PLC, MAC_DEV, 0x0800, ipv4_udp(IP_DEV, IP_PLC, 0xC002, 34964, r))
    r = rpc(0, IF_DEVICE, OBJ_DEVICE, opnum, seq, ndr_request(payload))
    return eth(MAC_DEV, MAC_PLC, 0x0800, ipv4_udp(IP_PLC, IP_DEV, PLC_PORT, 34964, r))


def response(opnum, seq, payload, from_device=False):
    if from_device:
        r = rpc(2, IF_CONTROLLER, OBJ_PLC, opnum, seq, ndr_response(payload))
        return eth(MAC_DEV, MAC_PLC, 0x0800, ipv4_udp(IP_PLC, IP_DEV, 34964, 0xC002, r))
    r = rpc(2, IF_DEVICE, OBJ_DEVICE, opnum, seq, ndr_response(payload))
    return eth(MAC_PLC, MAC_DEV, 0x0800, ipv4_udp(IP_DEV, IP_PLC, 34964, PLC_PORT, r))


def dcp_identify_name():
    name_block = struct.pack(">BBH", 2, 2, len(NAME)) + NAME + b"\x00"          # option 2/2 + padding
    body = struct.pack(">HBBIHH", 0xFEFE, 5, 0, 0x1001, 1, len(name_block)) + name_block
    return eth(bytes.fromhex("010ecf000000"), MAC_PLC, 0x8892, body)


def dcp_identify_ok():
    b_name = struct.pack(">BBHH", 2, 2, 2 + len(NAME), 0) + NAME + b"\x00"
    b_ip = struct.pack(">BBHH", 1, 2, 14, 1) + IP_DEV + bytes([255, 255, 255, 0]) + IP_PLC
    b_id = struct.pack(">BBHHHH", 2, 3, 6, 0, 0x0000, 0x0001)
    b_role = struct.pack(">BBHHBB", 2, 4, 4, 0, 0x01, 0)
    blocks = b_name + b_ip + b_id + b_role
    body = struct.pack(">HBBIHH", 0xFEFF, 5, 1, 0x1001, 0, len(blocks)) + blocks
    return eth(MAC_PLC, MAC_DEV, 0x8892, body)


def ar_req():
    plc_name = b"plc-line-01"
    c = (struct.pack(">H", 0x0001) + AR_UUID.bytes + struct.pack(">H", 1) + MAC_PLC + OBJ_PLC.bytes
         + struct.pack(">IHHH", 0x00000011, 600, 0x8892, len(plc_name)) + plc_name)
    return block(0x0101, c)


def ar_res():
    return block(0x8101, struct.pack(">H", 0x0001) + AR_UUID.bytes + struct.pack(">H", 1) + MAC_DEV
                 + struct.pack(">H", 0x8892))


def write_req(index, payload):
    c = (struct.pack(">H", 1) + AR_UUID.bytes + struct.pack(">IHHHHI", 0, 1, 1, 0, index, len(payload))
         + b"\x00" * 24)
    return block(0x0008, c) + payload


def write_res(index, length):
    c = (struct.pack(">H", 1) + AR_UUID.bytes + struct.pack(">IHHHHIHH", 0, 1, 1, 0, index, length, 0, 0)
         + b"\x00\x00\x00\x00" + b"\x00" * 16)
    return block(0x8008, c)


def control(type_, command):
    """IODControlReq/Res (PrmEnd) and IOXControlReq/Res (ApplicationReady)."""
    return block(type_, struct.pack(">H", 0) + AR_UUID.bytes + struct.pack(">HHHH", 1, 0, command, 0))


def cyclic(frame_id, src, dst, counter, data_status, value=0x00):
    """RT frame: FrameID, 1 data byte + IOPS (0x80 = good) + IOCS, padding to 40 bytes, APDU status."""
    payload = bytes([value, 0x80, 0x80]).ljust(40, b"\x00")
    return eth(dst, src, 0x8892, struct.pack(">H", frame_id) + payload
               + struct.pack(">HBB", counter & 0xFFFF, data_status, 0), vlan=True)


def alarm(src, dst, pdu, send_seq, ack, var=b""):
    """Low-priority alarm frame (FrameID 0xFE01): RTA header and, if there is one, the block."""
    flags = 0x01 if pdu == 0x13 else 0x11     # window 1; TACK (ask for an ACK) only in data
    body = struct.pack(">HHHBBHHH", 0xFE01, 1, 1, pdu, flags, send_seq, ack, len(var)) + var
    return eth(dst, src, 0x8892, body, vlan=True, prio=5)        # low alarm: priority 5


def diagnosis_alarm():
    """Diagnosis (type 0x0001) from slot 1, subslot 1: channel 3, short circuit (0x0001), appears."""
    c = (struct.pack(">HIHHIIH", 0x0001, 0, 1, 1, 0x00000020, 0x00000001, 0xA801)
         + struct.pack(">HHHH", 0x8000, 0x0003, 0x2800, 0x0001))
    return block(0x0002, c)


def alarm_ack():
    return block(0x8002, struct.pack(">HIHHH", 0x0001, 0, 1, 1, 0xA801) + b"\x00\x00\x00\x00")


def lldp():
    def tlv(t, v):
        return struct.pack(">H", (t << 9) | len(v)) + v
    pn = b"\x00\x0e\xcf"                       # PROFINET OUI
    return eth(bytes.fromhex("0180c200000e"), MAC_P1, 0x88CC,
               tlv(1, b"\x07" + NAME)                                      # Chassis ID: the name
               + tlv(2, b"\x07port-001")                                   # Port ID
               + tlv(3, struct.pack(">H", 20))                             # TTL in seconds
               + tlv(127, pn + b"\x02" + struct.pack(">HH", 0, 0))         # port status (RT classes 2/3)
               + tlv(127, pn + b"\x05" + MAC_DEV)                          # interface MAC
               + tlv(127, b"\x00\x12\x0f\x01" + struct.pack(">BHH", 0x03, 0x6C00, 0x0010))  # 100BASE-TX FD
               + tlv(0, b""))


def write_pcap(name, packets):
    """packets: a list of (seconds from the start, frame bytes)."""
    with open(name, "wb") as f:
        f.write(struct.pack("<IHHiIII", 0xA1B2C3D4, 2, 4, 0, 0, 65535, 1))   # pcap header, Ethernet
        for ts, p in packets:
            secs = int(ts); us = int(round((ts - secs) * 1e6))
            f.write(struct.pack("<IIII", 1_700_000_000 + secs, us, len(p), len(p)) + p)
    print("%s: %d frames" % (name, len(packets)))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    p = []
    # CycleCounter: units of 31.25 µs since the Connect (0.031 s); with a 1 ms cycle it advances by 32
    cc = lambda t: int(round((t - 0.031) / 31.25e-6)) & 0xFFFF
    p.append((0.000, dcp_identify_name()))                       # 1. who is called io-lft-01?
    p.append((0.004, dcp_identify_ok()))
    p.append((0.020, request(0, 0, ar_req())))                   # 2. Connect
    p.append((0.031, response(0, 0, ar_res())))
    for k in range(2):                                           # I/O since the Connect, with DataValid at 0
        t = 0.032 + k * 0.001
        p.append((t, cyclic(0x8001, MAC_PLC, MAC_DEV, cc(t), 0x31)))
        p.append((t + 0.0002, cyclic(0x8000, MAC_DEV, MAC_PLC, cc(t), 0x31)))
    p.append((0.035, request(3, 1, write_req(0x0010, b"\x00\x00\x00\x0a"))))  # 3. Write of a parameter
    p.append((0.038, response(3, 1, write_res(0x0010, 4))))
    p.append((0.040, request(4, 2, control(0x0110, 0x0001))))    # 4. PrmEnd
    p.append((0.042, response(4, 2, control(0x8110, 0x0008))))
    p.append((0.060, request(4, 0, control(0x0112, 0x0002), from_device=True)))  # 5. ApplicationReady
    p.append((0.062, response(4, 0, control(0x8112, 0x0008), from_device=True)))
    for k in range(3):                                           # 6. valid I/O: DataStatus 0x35
        t = 0.063 + k * 0.001
        p.append((t, cyclic(0x8001, MAC_PLC, MAC_DEV, cc(t), 0x35)))
        p.append((t + 0.0002, cyclic(0x8000, MAC_DEV, MAC_PLC, cc(t), 0x35, 0x01)))
    p.append((0.500, lldp()))                                    # LLDP from port 1, every 5 s
    p.append((1.200, alarm(MAC_DEV, MAC_PLC, 0x11, 0, 0xFFFF, diagnosis_alarm())))  # 7. alarm
    p.append((1.201, alarm(MAC_PLC, MAC_DEV, 0x13, 0xFFFF, 0)))                     # transport ACK
    p.append((1.203, alarm(MAC_PLC, MAC_DEV, 0x11, 0, 0, alarm_ack())))             # AlarmAck
    p.append((1.204, alarm(MAC_DEV, MAC_PLC, 0x13, 0, 0)))
    p.append((1.205, cyclic(0x8000, MAC_DEV, MAC_PLC, cc(1.205), 0x15, 0x01)))  # bit 5 at 0: diagnosis present
    write_pcap(sys.argv[1], p)


if __name__ == "__main__":
    main()
