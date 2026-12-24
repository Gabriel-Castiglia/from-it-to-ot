REM SPDX-License-Identifier: GPL-2.0-only
REM Copyright (C) 2026 M. Gabriel Castiglia
REM ip_bench.bat - sets the static IP address of the test PC. ASCII only (chapter 9 of Volume 2).
REM "Ethernet 2" is the name of the network card on the test network: check with  netsh interface show interface
REM Replaces the IP of that card. If it was automatic, go back with:
REM   netsh interface ipv4 set address name="Ethernet 2" source=dhcp
netsh interface ipv4 set address name="Ethernet 2" static 192.0.2.1 255.255.255.0
REM check: the IP now appears on the right network card, and the DUT responds
netsh interface ipv4 show addresses name="Ethernet 2"
ping -n 2 192.0.2.10
