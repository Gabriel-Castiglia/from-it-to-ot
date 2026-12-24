# Volume 1: Industrial Networking from Scratch

From Bits to Industrial Ethernet.

Programs from Volume 1 of the *From IT to OT* collection, with the same names as in the book.

## What you need

You need Linux with `gcc`. The port scanner uses Python 3, with no extra libraries. `raw_send`, `raw_capture`, and `ecat_count` open raw sockets: run them with `sudo`. They send or read frames on the network card you specify.

## Before you test them

Run them only on a test bench, with your own devices and nothing connected to their outputs, never against a running machine: one extra frame, scan, or DHCP server can hang a device, take down its network, or make the machine move. Do not use `raw_send`, `ecat_count`, or `34_scan_ports.py` on the office network or on a machine's network. `system/machine.conf` hands out addresses on the card named in `interface`: change it to the one on your bench before you install the file.

## How to test them

```bash
bash test.sh             # compiles everything and runs on 127.0.0.1 what needs no privileges
sudo bash test_raw.sh    # the three raw socket programs, between two virtual network cards
```

`test_raw.sh` creates the two virtual cards in a separate network namespace, which disappears at the end: it does not touch the network cards in your PC.

## The files

The number at the start of some names is part of the name: it is not the chapter of this volume. The section is in the second column.

Each file has two license lines that the book does not print. If the book gives a line number in a program, add two to find that line in the file.

| File | Section | What it does | How to compile it |
|---|---|---|---|
| `endian.c` | 1.5 | Reads and writes 16-bit and 32-bit values without depending on the byte order of the CPU | `gcc -Wall -Wextra -O2 -o endian endian.c` |
| `crc32.c` | 3.9 | Calculates and verifies the FCS of an Ethernet frame | `gcc -Wall -Wextra -O2 -o crc32 crc32.c` |
| `subnet.c` | 4.3 | Calculates the network, broadcast, and host range of an address with a prefix | `gcc -Wall -Wextra -O2 -o subnet subnet.c` |
| `ipsum.c` | 4.5 | Checksum of the IPv4 header | `gcc -Wall -Wextra -O2 -o ipsum ipsum.c` |
| `system/machine.conf` | 4.8 | dnsmasq configuration for a bench network | install it in the path given in the file |
| `tcp_server.c` | 5.3 | TCP echo server | `gcc -Wall -Wextra -O2 -o tcp_server tcp_server.c` |
| `tcp_client.c` | 5.4 | TCP client: sends a text and shows the response | `gcc -Wall -Wextra -O2 -o tcp_client tcp_client.c` |
| `messages.c` | 5.5 | Length-prefixed messages over TCP, server and client | `gcc -Wall -Wextra -O2 -o messages messages.c` |
| `udp_server.c` | 5.6 | Returns each datagram to its sender | `gcc -Wall -Wextra -O2 -o udp_server udp_server.c` |
| `udp_ping.c` | 5.6 | Measures the round trip of UDP datagrams: minimum, average, and maximum | `gcc -Wall -Wextra -O2 -o udp_ping udp_ping.c` |
| `mc_receive.c` | 5.6 | Joins a multicast group and shows what arrives | `gcc -Wall -Wextra -O2 -o mc_receive mc_receive.c` |
| `poll_server.c` | 5.7 | Echo server that handles many clients with a single thread | `gcc -Wall -Wextra -O2 -o poll_server poll_server.c` |
| `portable_client.c` | 5.10 | The same TCP client for Linux and for Windows | `gcc -Wall -Wextra -O2 -o portable_client portable_client.c`; on Windows, `gcc -Wall -Wextra -O2 -o portable_client.exe portable_client.c -lws2_32` |
| `raw_send.c` | 5.11 | Builds a whole Ethernet frame and sends it | `gcc -Wall -Wextra -O2 -o raw_send raw_send.c` |
| `raw_capture.c` | 5.11 | Minimal capture program: shows the frames on a network card | `gcc -Wall -Wextra -O2 -o raw_capture raw_capture.c` |
| `ecat_count.c` | 5.12 | Counts the EtherCAT SubDevices with one read addressed to all of them | `gcc -Wall -Wextra -O2 -o ecat_count ecat_count.c` |
| `34_scan_ports.py` | 7.4 | Minimal TCP port scanner | not compiled |
| `test.sh` | — | Compiles and tests the programs in this folder | not compiled |
| `test_raw.sh` | — | Tests the three raw socket programs | not compiled |

License: GPL-2.0-only. The text is in [LICENSE](../LICENSE).
