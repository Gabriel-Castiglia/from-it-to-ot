#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""31_opcua_client.py - OPC UA client with asyncua: endpoints, browsing, reading, writing,
calling a method, and subscribing to changes (section 8.2).

Usage:  python3 31_opcua_client.py [url]   (default: opc.tcp://127.0.0.1:4840/production/)
It WRITES Setpoint and calls Reset: only against the practice server or a test bench device.
"""
import asyncio
import sys

from asyncua import Client, ua

URL = sys.argv[1] if len(sys.argv) > 1 else "opc.tcp://127.0.0.1:4840/production/"


class Notifications:
    """The server calls this (through the library) every time a value changes."""
    def datachange_notification(self, node, val, data):
        print("  change: %s = %s" % (node.nodeid.to_string(), val))


async def main():
    client = Client(URL, timeout=4)
    client.session_timeout = 600000         # 10 min, in ms: what this server accepts

    # 1. What the server offers: each endpoint is a combination of security policy and mode
    for ep in await client.connect_and_get_server_endpoints():
        print("endpoint:", ep.EndpointUrl, ep.SecurityPolicyUri.split("#")[-1], ep.SecurityMode.name)

    async with client:                      # opens the secure channel and the session; closes them on exit
        # 2. The namespace index is looked up by its URI: never write "ns=2" blindly
        ns = await client.get_namespace_index("urn:example:production:line")
        print("line namespace:", ns)

        # 3. Browse: the children of Line1, with their node class
        line = client.get_node(ua.NodeId("Line1", ns))
        for child in await line.get_children():
            name = (await child.read_browse_name()).Name
            cls = (await child.read_node_class()).name
            print("  %-12s %-9s %s" % (name, cls, child.nodeid.to_string()))

        # 4. Read and write. The Variant type has to be the type of the node (Double)
        temp = client.get_node(ua.NodeId("Line1.Temperature", ns))
        setpoint = client.get_node(ua.NodeId("Line1.Setpoint", ns))
        dv = await temp.read_data_value()
        print("Temperature =", dv.Value.Value, "quality:", dv.StatusCode.name)
        await setpoint.write_value(ua.DataValue(ua.Variant(27.5, ua.VariantType.Double)))
        print("Setpoint =", await setpoint.read_value())
        try:                                # write to a read-only node
            await temp.write_value(ua.DataValue(ua.Variant(99.0, ua.VariantType.Double)))
        except ua.UaStatusCodeError as e:
            print("write Temperature:", type(e).__name__)

        # 5. Call a method: it is called on the object that contains it
        r = await line.call_method(ua.NodeId("Line1.Reset", ns))
        print("Reset returned", r)

        # 6. Subscription: the server reports the changes; the client does not ask
        sub = await client.create_subscription(500, Notifications())   # publishing interval, ms
        await sub.subscribe_data_change(temp)
        await asyncio.sleep(1.6)
        await sub.delete()


if __name__ == "__main__":
    asyncio.run(main())
