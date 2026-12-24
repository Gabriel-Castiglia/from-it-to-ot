#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# test.sh - compiles the programs of Volume 4 and runs them on 127.0.0.1. It needs no privileges.
# Usage: bash test.sh        (Linux with gcc and python3)
# The OPC UA ones need the asyncua 2.1.0 library (pip install asyncua==2.1.0, in a virtual environment);
# without it they are skipped. With asyncua 3.0.0 the server does not start. test_eip.sh, called from here, tests the EtherNet/IP ones.

cd "$(dirname "$0")" || exit 1
D=$(pwd)                                       # the directory of the programs
B=$(mktemp -d)                                 # everything generated goes to a temporary directory
trap 'kill $(jobs -p) 2>/dev/null; rm -rf "$B"' EXIT
FAILS=0
bad() { echo "FAILED   $1"; FAILS=$((FAILS+1)); }
c() {                                          # c <program> <command...>: compile and report
    local n=$1; shift
    if "$@"; then echo "compiles $n"; else bad "$n"; fi
}
t() { echo "== $1"; }
wait_for() {                                   # wait_for <port> [s]: up to 5 s for a listener on 127.0.0.1
    local i
    for i in $(seq $((${2:-5} * 10))); do (exec 3<>"/dev/tcp/127.0.0.1/$1") 2>/dev/null && return 0; sleep 0.1; done
    bad "nobody is listening on port $1"
}

S="-std=c11 -Wall -Wextra -Wpedantic -O2"
for f in 27_dcp 29_classify 30_modbus_rtu 30_modbus_server 32_ptp_math 33_scan; do c "$f.c" gcc $S $f.c -o "$B/$f"; done
t "test_eip.sh"; bash test_eip.sh || bad test_eip.sh

t 27_dcp
"$B/27_dcp" identify || bad 27_dcp
"$B/27_dcp" identify io-lft-01 | head -2
"$B/27_dcp" set-ip 192.0.2.10 255.255.255.0 0.0.0.0 | head -2
"$B/27_dcp" set-name io-lft-01 | head -2
"$B/27_dcp" response io-lft-01 192.0.2.10 255.255.255.0 192.0.2.1 | head -2
for n in io-lft-01 IO-Lft-01 valve_1 -pump 192.0.2.10 port-001; do "$B/27_dcp" validate "$n"; done
t "23_ecat_pcap.py and 28_startup_pcap.py"
python3 23_ecat_pcap.py "$B/ecat.pcap" || bad 23_ecat_pcap.py
python3 28_startup_pcap.py "$B/startup.pcap" || bad 28_startup_pcap.py
command -v tshark > /dev/null && tshark -r "$B/startup.pcap" -o pn_io.pnio_ps_selection:FALSE | head -5
t 29_classify
"$B/29_classify" demo || bad 29_classify
"$B/29_classify" 02 00 00 00 00 10 02 00 00 00 00 01 81 00 a0 05 88 92
t 29_slmp_read.py;  python3 29_slmp_read.py demo || bad 29_slmp_read.py
t 30_modbus_rtu
"$B/30_modbus_rtu" build 0x11 03 00 6B 00 03 || bad 30_modbus_rtu
"$B/30_modbus_rtu" verify 01 03 00 00 00 0A C5 CD
"$B/30_modbus_rtu" timing
t "30_modbus_server and 30_modbus_client.py on 127.0.0.1:1502"
"$B/30_modbus_server" 1502 > "$B/srv.log" & wait_for 1502
python3 30_modbus_client.py 127.0.0.1 1502 "$B/mb.txt" || bad 30_modbus_client.py
t 32_ptp_math;      "$B/32_ptp_math" || bad 32_ptp_math
t 33_scan;          "$B/33_scan" || bad 33_scan
if python3 -c "import asyncua" 2>/dev/null; then
    echo "asyncua $(python3 -c 'from importlib.metadata import version; print(version("asyncua"))')"
    t "31_opcua: server on 127.0.0.1:4841, client, and load"
    U=opc.tcp://127.0.0.1:4841/production/; N="ns=2;s=Line1.Temperature"
    python3 31_opcua_server.py 4841 > "$B/ua.log" 2>&1 & wait_for 4841 40    # the first start can be slow
    python3 31_opcua_client.py $U 2> "$B/ua_cli.log" || { bad 31_opcua_client.py; tail -5 "$B/ua_cli.log"; }
    for m in "connections 20 2" "readings 1 2" "readings 10 2" "items 100 3"; do
        python3 31_opcua_load.py $U "$N" $m 2> "$B/ua_load.log" || { bad "31_opcua_load.py $m"; tail -5 "$B/ua_load.log"; }
    done
else
    echo "skipped  31_opcua_*.py (asyncua is not installed)"
fi
python3 -c 'import ast,sys; ast.parse(open("read_tag.py",encoding="utf-8").read())' && echo "syntax   read_tag.py (needs pycomm3 and a PLC)" || bad read_tag.py

echo
if [ $FAILS -eq 0 ]; then echo "All good."; else echo "Failures: $FAILS"; exit 1; fi
