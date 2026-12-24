# Volume 3: EtherCAT in Practice

From Your First SubDevice to the MainDevice.

Programs from Volume 3 of the *From IT to OT* collection, with the same names as in the book.

## What you need

You need Linux with `gcc` and Python 3, with no extra libraries. If `tshark` is installed, `test.sh` also reads the captures that the programs make.

- `16_counters.c` and `20_soem_maindevice.c` talk to a real EtherCAT network, and you run them with `sudo`. The others simulate the network or the servo.
- `20_soem_maindevice.c` uses the SOEM 2.x library, which you download and compile separately (section 5.2).
- The files in `system/` are for the machine that runs the MainDevice. Replace `<user>` and the paths with your own.

## Before you run them on a real device

These programs are for a test bench, not for a machine in service.

- `16_counters.c` and `20_soem_maindevice.c` talk to all the SubDevices on the network. Run them with no other MainDevice on the bus, with nothing connected to the outputs, and with motor power removed from the drives. `20_soem_maindevice.c` takes the network to Op and writes outputs.
- The `21_*` programs move a simulated servo and give the enable and move commands on their own, so that the simulation can run. On a real device, a person gives them: `21_pp_1axis.c` marks the place with `operator_command()`. Before you test with a motor, read section 6.5.
- `system/maindevice.service` starts the MainDevice on its own, even after a power outage or a crash. It has to end up in Op, with the axes not enabled (section 5.5).
- `system/dpdk-bind.sh` takes the network card away from Linux. Do not put in it the address of the card you use for SSH.
- None of them is a safety function. The emergency stop and the STO have their own circuit.

## How to test them

```bash
bash test.sh                                           # everything except SOEM
SOEM=~/SOEM SOEM_BUILD=~/build bash test.sh            # also compiles 20_soem_maindevice.c
```

## The files

The number at the start of some names is part of the name: it is not the chapter of this volume. The section is in the second column.

Each file has two license lines that the book does not print. If the book gives a line number in a program, add two to find that line in the file.

| File | Section | What it does | How to compile it |
|---|---|---|---|
| `16_datagrams.c` | 1.2 | An EtherCAT frame travels through three simulated SubDevices | `gcc -std=c11 -Wall -Wextra -O2 16_datagrams.c -o 16_datagrams` |
| `16_counters.c` | 1.5 | Reads the error counters of all the SubDevices with one frame | `gcc -std=c11 -Wall -Wextra -O2 16_counters.c -o 16_counters` |
| `17_pdo_mapping.c` | 2.2 | Reads a PDO mapping list the way a MainDevice does | `gcc -std=c11 -Wall -Wextra -O2 17_pdo_mapping.c -o 17_pdo_mapping` |
| `17_esi_example.xml` | 2.3 | Minimal ESI, from an invented vendor and device | data for `17_read_esi.py` |
| `17_read_esi.py` | 2.3 | Shows on one screen the first things to look at in an ESI | not compiled |
| `18_dc_delays.c` | 3.3 | The three calculations of Distributed Clocks | `gcc -std=c11 -Wall -Wextra -O2 18_dc_delays.c -o 18_dc_delays` |
| `19_sii.c` | 4.2 | Reads the contents of the EEPROM (SII) of a SubDevice | `gcc -std=c11 -Wall -Wextra -O2 19_sii.c -o 19_sii` |
| `19_subdevice_events.c` | 4.4 | Skeleton of a SubDevice application, with a simulated stack | `gcc -std=c11 -Wall -Wextra -O2 19_subdevice_events.c -o 19_subdevice_events -pthread` |
| `19_frame_budget.c` | 4.6 | How many frames per cycle a process image needs | `gcc -std=c11 -Wall -Wextra -O2 19_frame_budget.c -o 19_frame_budget` |
| `20_soem_maindevice.c` | 5.2 | Complete MainDevice with SOEM | `gcc -Wall -Wextra -O2` with the SOEM paths and `-lsoem -lpthread -lrt`; the whole command is in `test.sh` |
| `20_maindevice_sim.c` | 5.4 | The contract between a MainDevice and its application, without a network | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 -rdynamic -DVERSION_MD=2 20_maindevice_sim.c -o md_v2 -ldl`; the old version, with `-DVERSION_MD=1` |
| `20_app_old.c` | 5.4 | Application that works in the thread of the MainDevice | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 -shared -fPIC 20_app_old.c -o libapp_old.so` |
| `20_app_new.c` | 5.4 | The same logic in its own thread | `gcc -std=c11 -Wall -Wextra -Wpedantic -O2 -shared -fPIC -pthread 20_app_new.c -o libapp_new.so` |
| `system/run-service.sh` | 5.5 | MainDevice launcher | copy it to the MainDevice directory |
| `system/maindevice.service` | 5.5 | systemd service for the MainDevice | install it in `/etc/systemd/system/` |
| `system/dpdk-bind.sh` | 5.5 | Hands a network card over to the driver that DPDK uses | install it in the path given in the file |
| `system/dpdk-bind.service` | 5.5 | Runs `dpdk-bind.sh` at every boot | install it in the path given in the file |
| `13_cyclic.c` | 5.6 | Real-time cyclic thread; the program is explained in Volume 2 | `gcc -std=c11 -Wall -Wextra -O2 13_cyclic.c -o 13_cyclic -pthread` |
| `20_verify_app.sh` | 5.7 | Checks, without starting either one, whether an application matches a MainDevice | not compiled |
| `20_monitor.sh` | 5.8 | Logs the state of a process to a CSV file, for long runs | not compiled |
| `21_cia402.h` | 6.2 | CiA 402 constants and statusword decoding | the `21_*` programs include it |
| `21_states.c` | 6.2 | Decodes statuswords from a drive and tells you what to send | `gcc -std=c11 -Wall -Wextra -O2 21_states.c -o 21_states` |
| `21_units.c` | 6.4 | User units of a servo, and what happens if you mix them up | `gcc -std=c11 -Wall -Wextra -O2 21_units.c -o 21_units` |
| `21_drive_sim.h` | 6.5 | Simulated CiA 402 servo | the `21_*` applications include it |
| `21_app_common.h` | 6.5 | What the three axis applications share | the `21_*` applications include it |
| `21_pp_1axis.c` | 6.5 | Profile Position (PP) for one axis | `gcc -std=c11 -Wall -Wextra -O2 21_pp_1axis.c -o 21_pp_1axis -lm` |
| `21_csp_1axis.c` | 6.6 | Cyclic Synchronous Position (CSP) for one axis | `gcc -std=c11 -Wall -Wextra -O2 21_csp_1axis.c -o 21_csp_1axis -lm` |
| `21_pp_2axes.c` | 6.7 | Homing and Profile Position with two axes | `gcc -std=c11 -Wall -Wextra -O2 21_pp_2axes.c -o 21_pp_2axes -lm` |
| `22_grid.c` | 7.3 | Why a periodic loop must not restart its time reference | `gcc -std=c11 -Wall -Wextra -O2 22_grid.c -o 22_grid` |
| `22_eni_example.xml` | 7.4 | Trimmed ENI, with the shape of a real one | data for `22_eni_to_blob.py` |
| `22_eni_to_blob.py` | 7.4 | Converts an ENI into a flat binary blob | not compiled |
| `22_read_blob.c` | 7.4 | Goes through that blob without allocating memory and verifies it | `gcc -std=c11 -Wall -Wextra -O2 22_read_blob.c -o 22_read_blob` |
| `23_ecat_pcap.py` | 8.2 | Makes an EtherCAT capture for practicing with filters | not compiled |
| `23_ecat_startup.py` | 8.2 | Makes the capture of a startup, from Init to Op | not compiled |
| `35_accumulator.c` | 9.5 | The wait correction that overflows | `gcc -std=c11 -Wall -Wextra -O2 35_accumulator.c -o 35_accumulator` |
| `test.sh` | — | Compiles and tests the programs in this folder | not compiled |

License: GPL-2.0-only. The text is in [LICENSE](../LICENSE).
