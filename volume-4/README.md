# Volume 4: Industrial Protocols in Practice

EtherNet/IP, PROFINET, CC-Link IE TSN, Modbus, and OPC UA.

Programs from Volume 4 of the *From IT to OT* collection, with the same names as in the book.

## What you need

You need Linux with `gcc` and Python 3. Only two groups of programs need libraries:

- The OPC UA programs use `asyncua`. Install this exact version, in a virtual environment: `pip install asyncua==2.1.0`. With 3.0.0, the server in this volume does not start. It is a server without security: use it only on 127.0.0.1.
- `read_tag.py` uses `pycomm3` and needs a Logix PLC. It also writes a tag: use it only with a bench PLC, never with the PLC of a machine in service.

Other programs also write to the device you point them at: `30_modbus_client.py` (three registers and one coil), `31_opcua_client.py` (a setpoint and a method), and `25_eip_client.c` (an attribute that a normal device rejects). `31_opcua_load.py` loads the server to its limit. Run them against the servers in this folder or on a bench, with your own devices and nothing connected to the outputs.

`30_modbus_server.c` listens on all the network cards of the PC and asks for no password: run it on a test network.

The `.bat` files replace the IP address of a Windows network card, and the PC loses the connection it had through that card: write down the current address first. Also replace the name of the card and the addresses with your own.

## How to test them

```bash
python3 -m venv .venv && . .venv/bin/activate
pip install asyncua==2.1.0
bash test.sh             # compiles everything and runs the programs on 127.0.0.1
```

Without `asyncua`, `test.sh` skips the OPC UA programs and tests the rest.

## The files

The number at the start of some names is part of the name: it is not the chapter of this volume. The section is in the second column.

Each file has two license lines that the book does not print. If the book gives a line number in a program, add two to find that line in the file.

| File | Section | What it does | How to compile it |
|---|---|---|---|
| `24_epath.c` | 1.4 and 1.8 | Builds and takes apart explicit CIP messages | `gcc -std=c11 -Wall -Wextra -O2 24_epath.c -o 24_epath` |
| `read_tag.py` | 1.8 | Reads and writes tags of a Logix PLC | not compiled |
| `25_eip_target.c` | 2.1 | Minimal EtherNet/IP target, for testing clients | `gcc -std=c11 -Wall -Wextra -O2 25_eip_target.c -o 25_eip_target` |
| `25_eip_client.c` | 2.1 | Minimal EtherNet/IP originator: identity and explicit messaging | `gcc -std=c11 -Wall -Wextra -O2 25_eip_client.c -o 25_eip_client` |
| `25_mcast.c` | 2.2 | Which multicast addresses an EtherNet/IP device uses by default | `gcc -std=c11 -Wall -Wextra -O2 25_mcast.c -o 25_mcast` |
| `system/field.conf` | 2.3 | dnsmasq configuration that gives a device its first IP address | install it in the path given in the file |
| `ip_bench.bat` | 3.2 | Sets the static IP address of the test PC | not compiled |
| `ip_nonexistent_gateway.bat` | 3.2 | Sets a default gateway that does not exist | not compiled |
| `26_test_stack.py` | 3.4 | Tells you which test the conformance tool was running at a given line of the log | not compiled |
| `26_example.log` | 3.4 | Example log, invented | data for `26_test_stack.py` |
| `test_eip.sh` | 3.6 | Tests the EtherNet/IP programs and leaves the dumps for `text2pcap` | not compiled |
| `27_dcp.c` | 4.3 | Builds PROFINET DCP frames and validates station names | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 27_dcp.c -o 27_dcp` |
| `28_startup_pcap.py` | 5.1 | Makes the capture of the startup of a PROFINET IO-Device | not compiled |
| `23_ecat_pcap.py` | 5.1 | Makes an EtherCAT capture; it is explained in Volume 3 | not compiled |
| `29_classify.c` | 6.4 | Sorts frames between the industrial stack and the IP stack | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 29_classify.c -o 29_classify` |
| `29_slmp_read.py` | 6.5 | Reads words from a device with SLMP; includes a toy server | not compiled |
| `30_modbus_rtu.c` | 7.2 | Builds and verifies Modbus RTU and ASCII frames, without a serial port | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 30_modbus_rtu.c -o 30_modbus_rtu` |
| `30_modbus_server.c` | 7.4 | Minimal Modbus TCP server | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 30_modbus_server.c -o 30_modbus_server` |
| `30_modbus_client.py` | 7.4 | Minimal Modbus TCP client | not compiled |
| `31_opcua_server.py` | 8.2 | OPC UA server for practice | not compiled |
| `31_opcua_client.py` | 8.2 | OPC UA client: browses, reads, writes, calls, and subscribes | not compiled |
| `31_opcua_load.py` | 8.3 | Load test for an OPC UA server | not compiled |
| `32_ptp_math.c` | 9.2 | The arithmetic of PTP and of a TSN window | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 32_ptp_math.c -o 32_ptp_math` |
| `33_scan.c` | 10.4 | A PLC scan cycle written in C | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 33_scan.c -o 33_scan` |
| `test.sh` | — | Compiles and tests the programs in this folder | not compiled |

License: GPL-2.0-only. The text is in [LICENSE](../LICENSE).
