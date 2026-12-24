#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
"""31_opcua_load.py - load test for an OPC UA server, in three modes (section 8.3).

  connections N S      opens N sessions at once and holds them for S seconds
  readings    N S      N clients read the same node without pausing for S seconds
  items       N S      one subscription with N monitored items of the same node, S seconds

Usage:  python3 31_opcua_load.py <url> <nodeid> <mode> <N> <S>
        e.g.: python3 31_opcua_load.py opc.tcp://127.0.0.1:4840/production/ \
                  "ns=2;s=Line1.Temperature" readings 10 5
Only on a test bench and with no machine connected; if the device is not yours, with written permission:
a load test can take the controller of a machine out of service.
"""
import asyncio
import sys
import time

from asyncua import Client as _Client


def Client(url, timeout):
    """A client with a 10-minute session (what the practice server accepts)."""
    c = _Client(url, timeout=timeout)
    c.session_timeout = 600000
    return c


async def connections(url, nodeid, n, secs):
    sessions = []
    for i in range(n):
        c = Client(url, timeout=4)
        try:
            await c.connect()
            sessions.append(c)
        except Exception as e:              # the server limit shows up here
            print("connection %d failed: %s" % (i + 1, type(e).__name__))
            break
    print("open sessions: %d; holding for %d s" % (len(sessions), secs))
    await asyncio.sleep(secs)
    for c in sessions:
        await c.disconnect()


async def readings(url, nodeid, n, secs):
    tally = [0] * n

    async def reader(i):
        async with Client(url, timeout=4) as c:
            target = c.get_node(nodeid)
            end = time.monotonic() + secs
            while time.monotonic() < end:
                await target.read_value()
                tally[i] += 1

    await asyncio.gather(*(reader(i) for i in range(n)))
    total = sum(tally)
    print("%d clients, %d readings in %d s: %.0f readings/s (min. %d, max. %d per client)"
          % (n, total, secs, total / secs, min(tally), max(tally)))


async def items(url, nodeid, n, secs):
    class Notifications:
        received = 0

        def datachange_notification(self, node, val, data):
            Notifications.received += 1

    async with Client(url, timeout=4) as c:
        sub = await c.create_subscription(100, Notifications())     # publish every 100 ms
        target = c.get_node(nodeid)
        await sub.subscribe_data_change([target] * n)               # N items of the same node
        await asyncio.sleep(secs)
        print("%d items, %d notifications in %d s (%.0f per second)"
              % (n, Notifications.received, secs, Notifications.received / secs))
        await sub.delete()


if __name__ == "__main__":
    if len(sys.argv) != 6:
        sys.exit(__doc__)
    url, nodeid, mode, n, secs = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
    asyncio.run({"connections": connections, "readings": readings, "items": items}[mode](url, nodeid, n, secs))
