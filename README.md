# From IT to OT: the programs from the books

Here are the complete programs of the *From IT to OT* collection, by M. Gabriel Castiglia: four books about industrial communications for people who come from IT and are starting to program for industry.

Each file has the same name as in the book. Where the book prints a whole program, the code and the comments are the same; two license lines are added at the beginning.

## The folders

| Folder | Volume | Topic |
|---|---|---|
| [`volume-1`](volume-1/) | 1. Industrial Networking from Scratch | From Bits to Industrial Ethernet |
| [`volume-2`](volume-2/) | 2. Real-Time Linux and Embedded C | From the Kernel to the Machine |
| [`volume-3`](volume-3/) | 3. EtherCAT in Practice | From Your First SubDevice to the MainDevice |
| [`volume-4`](volume-4/) | 4. Industrial Protocols in Practice | EtherNet/IP, PROFINET, CC-Link IE TSN, Modbus, and OPC UA |

The `README.md` in each folder tells you which section of the book each file belongs to, what it does, and how to compile it. If two volumes use the same program, it is in both folders.

## What you need

- Linux with `gcc`, `make`, and Python 3. WSL on Windows works too. The programs were tested on Ubuntu 24.04 with gcc 13.3 and Python 3.12.
- For some of the examples, a separate library: SOEM 2.x in Volume 3, and `asyncua` 2.1.0 and `pycomm3` in Volume 4.
- To read the captures, Wireshark or `tshark`. This is optional.

## How to compile and test them

Go into the folder of your volume and run its test script:

```bash
cd volume-1
bash test.sh
```

The script compiles the programs in a temporary directory, runs the ones that work without devices, and tells you if something fails. It does not change the configuration of your PC. To compile a single program, use the command in the table for its volume.

## Before you use them with devices

These programs are for learning, not for controlling a machine. Test the ones that send frames or change outputs on a test bench, with nothing that can move. The `192.0.2.x` addresses are reserved for documentation: replace them with your own.

## License

GPL-2.0-only: version 2 of the GNU General Public License, without the option of using later versions. The full text is in [LICENSE](LICENSE).

Copyright (C) 2026 M. Gabriel Castiglia
