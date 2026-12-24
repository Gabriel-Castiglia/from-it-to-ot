#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""31_opcua_server.py - practice OPC UA server with asyncua (open-source library, LGPL).

It publishes a Line1 object with three nodes: Temperature (changes on its own), Setpoint
(writable), and the Reset method. No security: ONLY for practice on 127.0.0.1 (section 8.4).

Usage:  python3 31_opcua_server.py [port]        (default: 4840)
"""
import asyncio
import math
import sys

from asyncua import Server, ua
from asyncua.common.methods import uamethod

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 4840


async def main():
    server = Server()
    await server.init()
    server.set_endpoint("opc.tcp://127.0.0.1:%d/production/" % PORT)
    server.set_server_name("Practice server")
    server.set_security_policy([ua.SecurityPolicyType.NoSecurity])   # only for the lab

    # Our own namespace: the URI is a unique name; the server assigns the index
    ns = await server.register_namespace("urn:example:production:line")

    line = await server.nodes.objects.add_object(ua.NodeId("Line1", ns), "Line1")
    temp = await line.add_variable(ua.NodeId("Line1.Temperature", ns), "Temperature", 20.0)
    setpoint = await line.add_variable(ua.NodeId("Line1.Setpoint", ns), "Setpoint", 25.0)
    await setpoint.set_writable()           # without this, the server rejects the writes

    @uamethod
    def reset(parent):
        print("Reset method called")
        return True

    await line.add_method(ua.NodeId("Line1.Reset", ns), "Reset", reset,
                          [], [ua.VariantType.Boolean])

    print("namespace %d; listening on opc.tcp://127.0.0.1:%d/production/" % (ns, PORT), flush=True)
    async with server:
        t = 0.0
        while True:                         # the "measurement": a slow sine wave around 20
            await asyncio.sleep(0.2)
            t += 0.2
            await temp.write_value(round(20.0 + 2.0 * math.sin(t), 2))


if __name__ == "__main__":
    asyncio.run(main())
