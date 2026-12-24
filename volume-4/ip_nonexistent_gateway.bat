REM SPDX-License-Identifier: GPL-2.0-only
REM Copyright (C) 2026 M. Gabriel Castiglia
REM ip_nonexistent_gateway.bat - the PC with a default gateway that does not exist (192.0.2.2)
REM Replaces the IP of that card: when done, run ip_bench.bat
netsh interface ipv4 set address name="Ethernet 2" static 192.0.2.100 255.255.255.0 192.0.2.2
