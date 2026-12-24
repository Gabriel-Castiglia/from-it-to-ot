#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# test_eip.sh - compiles the EtherNet/IP programs (part I of this volume, chapters 1 to 3)
# and runs them on 127.0.0.1.
# Usage: bash test_eip.sh   (on Linux, with gcc and python3; it needs no privileges)
# The dumps for text2pcap (section 3.6) stay in the directory shown at the end.
cd "$(dirname "$0")" || exit 1
D=$(pwd)
B=$(mktemp -d)
F="-std=c11 -Wall -Wextra -Wpedantic -O2"
bad=0
for f in 24_epath 25_mcast 25_eip_target 25_eip_client; do
    if gcc $F $f.c -o "$B/$f"; then echo "compiles $f.c"; else echo "FAILED   $f.c"; bad=1; fi
done
cd "$B" || exit 1
echo "== 24_epath"
./24_epath read 0E 03 20 01 24 01 30 19
./24_epath read 0E 04 21 00 10 01 24 01 30 01
./24_epath read 0E 03 21 10 01 24 01 30 01
./24_epath read 8E 00 05 00
./24_epath read D4 00 01 01 27 01
./24_epath build 0x0E 0xF5 1 12
./24_epath build 0x0E 0x110 1 1
./24_epath build 0x0E 0x04 100 3
echo "== 25_mcast"
./25_mcast 192.0.2.10 255.255.255.0
./25_mcast 198.51.100.200 255.255.255.0
./25_mcast 172.16.0.1 255.255.0.0
./25_mcast 172.16.4.1 255.255.0.0
echo "== 25_eip: target and client on 127.0.0.1:44818"
./25_eip_target 127.0.0.1 44818 192.0.2.10 > target.log 2>&1 & P=$!
sleep 0.5
./25_eip_client 127.0.0.1 44818 "$B/eip" || bad=1
sleep 0.3; kill $P; cat target.log
echo "== 26_test_stack"
python3 "$D/26_test_stack.py" "$D/26_example.log" 1269 || bad=1
python3 "$D/26_test_stack.py" "$D/26_example.log" --errors || bad=1
echo "== dumps for text2pcap (section 3.6)"
ls -l "$B/eip_udp.txt" "$B/eip_tcp.txt" || bad=1
exit $bad
