# Volume 2: Real-Time Linux and Embedded C

From the Kernel to the Machine.

Programs from Volume 2 of the *From IT to OT* collection, with the same names as in the book.

## What you need

You need Linux with `gcc` and `make`; `test.sh` also needs two or more CPUs. The latencies you measure depend on your PC: they will only look like the ones in the book on a machine with the kernel and the tuning that the book describes.

- **On a test bench and with power removed.** Use anything that touches the bus network card, the interrupts, or the MainDevice (`10_rt_apply.sh`, `ecat_count`, `14_build_and_deploy.sh`, and everything in `system/`) only with the MainDevice stopped, the machine stopped, and the power to the drives removed. `system/maindevice.service` starts the bus on its own at every power-on.
- `loop`, `13_cyclic`, and `09_inversion` ask for real-time priority: do not run them on the PC of a running machine.
- `10_rt_apply.sh` changes the tuning of the machine and needs `sudo`. Read it before you run it. `10_rt_check.sh` and `11_show_nic.sh` only read.
- The files in `system/` are for a real-time machine. The path of each one is in its first comment or in the table. Replace `<user>`, the addresses, and the names of the network cards with your own.
- `12_asan.c`, `12_ub.c`, `12_analyzer.c`, and `13_race.c` contain errors on purpose: they are the topic of their section. With `-Wall -Wextra -O2`, `12_asan.c` gives two warnings, the same ones the book shows.

## How to test them

```bash
bash test.sh             # compiles everything and runs what changes nothing on the machine
```

## The files

The number at the start of some names is part of the name: it is not the chapter of this volume. The section is in the second column.

Each file has two license lines that the book does not print. If the book gives a line number in a program, add two to find that line in the file.

| File | Section | What it does | How to compile it |
|---|---|---|---|
| `ecat_count.c` | The Essentials for This Volume | Counts the EtherCAT SubDevices with one read addressed to all of them | `gcc -Wall -Wextra -O2 -o ecat_count ecat_count.c` |
| `hello.c` | 1.4 | Reads a file and shows it with direct system calls | `gcc -Wall -Wextra -O2 -o hello hello.c` |
| `costs.c` | 1.4 | Measures how much it costs to cross into the kernel and to touch new memory | `gcc -Wall -Wextra -O2 -o costs costs.c` |
| `system/run-service.sh` | 2.8 | MainDevice launcher for systemd | copy it to `/opt/maindevice/` |
| `system/maindevice.service` | 2.8 | systemd service for the MainDevice | install it in `/etc/systemd/system/` |
| `system/99-bench.yaml` | 2.9 | Static addresses with netplan | install it in the path given in the file |
| `system/99-bus.conf` | 2.9 | Network cards that NetworkManager does not manage | install it in the path given in the file |
| `system/nftables.conf` | 2.9 | Minimal firewall for a bench machine | install it in the path given in the file |
| `loop.c` | 3.6 | Periodic loop that measures how late the kernel wakes it up | `gcc -Wall -Wextra -O2 -o loop loop.c` |
| `09_inversion.c` | 4.3 and 4.7 | Priority inversion with three threads on one CPU | `gcc -Wall -Wextra -O2 -pthread -o 09_inversion 09_inversion.c` |
| `09_queue.c` | 4.7 | Message queue that copies the data, and the pitfall of passing pointers | `gcc -Wall -Wextra -O2 -pthread -o 09_queue 09_queue.c` |
| `10_rt_apply.sh` | 5.6 | Applies the real-time tuning that is lost on reboot | not compiled |
| `10_rt_check.sh` | 5.6 | Checks the real-time tuning without changing anything | not compiled |
| `10_hold_latency.c` | 5.6 | Keeps `/dev/cpu_dma_latency` open | `gcc -Wall -Wextra -O2 -o 10_hold_latency 10_hold_latency.c` |
| `system/rt-tuning.conf` | 5.6 | Which CPU does what; `10_rt_apply.sh` and `rt-tuning.service` read it | install it in the path given in the file |
| `system/rt-tuning.service` | 5.6 | Applies the tuning at every boot | install it in the path given in the file |
| `system/rt-cpu-dma-latency.service` | 5.6 | Runs `10_hold_latency` as a service | install it in the path given in the file |
| `system/sysctl.d/90-rt.conf` | 5.6 | Kernel parameters for real time | install it in the path given in the file |
| `system/limits.d/90-rt.conf` | 5.6 | Limits for priority and locked memory | install it in the path given in the file |
| `11_pagemap.c` | 6.2 | Shows the physical frames behind a buffer | `gcc -Wall -Wextra -O2 -o 11_pagemap 11_pagemap.c` |
| `11_show_nic.sh` | 6.3 | Goes through the BIOS, the DMAR, the groups, and the driver of each network card | not compiled |
| `system/nic-no-coalescing@.service` | 6.4 | Turns off interrupt coalescing on an interface | install it in the path given in the file |
| `system/dpdk-bind.sh` | 6.5 | Hands a network card over to the driver that DPDK uses | install it in the path given in the file |
| `system/dpdk-bind.service` | 6.5 | Runs `dpdk-bind.sh` at every boot | install it in the path given in the file |
| `12_frame.c` | 7.3 | Reads the header of an EtherCAT datagram in three ways | `gcc -std=c11 -Wall -Wextra -O2 -o frame 12_frame.c` |
| `12_registers.c` | 7.3 | Maps the registers of a peripheral with a `struct` | `gcc -std=c11 -Wall -Wextra -O2 -o reg 12_registers.c` |
| `12_wait.c` | 7.4 | A flag that another thread changes, with and without `volatile` | `gcc -O2 -pthread 12_wait.c -o wait`; with `volatile`, add `-DWITH_VOLATILE` |
| `12_ub.c` | 7.5 | An overflow check that the optimizer can delete | `gcc -O0 -Wall -Wextra 12_ub.c -o ub`; with the detector, `gcc -O1 -g -fsanitize=undefined 12_ub.c -o ub_san` |
| `12_modules/main.c` | 7.6 | Program that uses the `sensor` module | `make`, inside `12_modules` |
| `12_modules/sensor.c` | 7.6 | Implementation of the module | `make` compiles it |
| `12_modules/sensor.h` | 7.6 | What the rest of the program sees of the module | `main.c` and `sensor.c` include it |
| `12_modules/Makefile` | 7.6 | Compiles only what changed | `make` |
| `12_asan.c` | 7.7 | A memory error with no symptoms, until you measure it | `gcc -std=c11 -g -O1 -fsanitize=address -fno-omit-frame-pointer 12_asan.c -o asan` |
| `12_plugin/plugin.c` | 7.8 | Application that another program loads while it runs | `gcc -O2 -fPIC -fvisibility=hidden -shared plugin.c -o libplugin.so` |
| `12_plugin/host.c` | 7.8 | Loads the plugin with `dlopen` and looks up its functions by name | `gcc -O2 host.c -o host -ldl` |
| `app_api.h` | 7.8 | Entry points that the stack looks up by name | include it from an application |
| `12_analyzer.c` | 7.9 | Two errors that `-Wall -Wextra -O0` lets through | `gcc -std=c11 -Wall -Wextra -O0 -fanalyzer -c 12_analyzer.c` |
| `13_race.c` | 8.1 | Two threads add to the same counter: unprotected, with a mutex, and with an atomic | `gcc -std=c11 -Wall -Wextra -O2 13_race.c -o 13_race -pthread` |
| `13_cyclic.c` | 8.1 | Real-time cyclic thread that measures how late it wakes up | `gcc -std=c11 -Wall -Wextra -O2 13_cyclic.c -o 13_cyclic -pthread` |
| `13_double_buffer.c` | 8.4 | Passes the process image between two threads in three ways | `gcc -std=c11 -Wall -Wextra -O2 13_double_buffer.c -o 13_double_buffer -pthread` |
| `14_memory.c` | 9.1 | Which memory section each variable goes to | `gcc -O2 14_memory.c -o app -Wl,-Map=app.map` |
| `14_old_c.c` | 9.2 | C from before C23 | `gcc -std=gnu17 -Wall -c 14_old_c.c` |
| `14_build_and_deploy.sh` | 9.3 | Compiles in WSL and copies the `.so` to the target machine. Change the destination address first | not compiled |
| `build.bat` | 9.3 | Starts the build in WSL from Eclipse, on Windows | not compiled |
| `system/debug.socket` | 9.3 | Waits for the debugger to connect | install it in the path given in the file |
| `system/debug@.service` | 9.3 | Starts `gdbserver` on each connection | install it in the path given in the file |
| `14_date.c` | 9.7 | A binary that changes with every compilation | `gcc -O2 14_date.c -o date14` |
| `35_macro_extern.c` | 10.5 | The function that the stack stopped exporting | `gcc -std=c11 -Wall -Wextra -O2 35_macro_extern.c -o 35_macro_extern`. With `-DBAD` it does not compile, on purpose |
| `test.sh` | — | Compiles and tests the programs in this folder | not compiled |

License: GPL-2.0-only. The text is in [LICENSE](../LICENSE).
