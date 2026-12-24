#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# test.sh - compiles the programs of Volume 1 and runs on 127.0.0.1 the ones that need no privileges.
# Usage: bash test.sh        (Linux with gcc and python3)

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

for f in *.c; do c "$f" gcc -Wall -Wextra -O2 -o "$B/${f%.c}" "$f"; done
cd "$B" || exit 1

t "endian, crc32, ipsum, and subnet"
./endian || bad endian; ./crc32 || bad crc32; ./ipsum || bad ipsum
./subnet 192.0.2.77/26 || bad subnet

t "tcp_server with tcp_client and portable_client"
stdbuf -oL ./tcp_server 5000 > tcp.log & wait_for 5000
./tcp_client 127.0.0.1 5000 "hello, server" || bad tcp_client
./portable_client 127.0.0.1 5000 || bad portable_client
./tcp_client 127.0.0.1 5999 "nobody" && bad "tcp_client: port 5999 should have refused the connection"

t "messages"
./messages server 5002 & P=$!
sleep 0.5; ./messages client 127.0.0.1 5002 || bad messages
wait $P

t "udp_server and udp_ping"
./udp_server 5001 > /dev/null & sleep 0.3
timeout 20 ./udp_ping 127.0.0.1 5001 200 || bad udp_ping

t "mc_receive: one datagram to the group 239.192.1.10 through the local interface"
stdbuf -oL ./mc_receive 239.192.1.10 5003 127.0.0.1 > mc.log & sleep 0.3
python3 -c 'import socket
s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton("127.0.0.1"))
s.sendto(b"ping\n", ("239.192.1.10", 5003))'
sleep 0.3; cat mc.log; grep -q "5 bytes" mc.log || bad mc_receive

t "poll_server with two clients at once"
stdbuf -oL ./poll_server 5004 > poll.log & wait_for 5004
python3 -c 'import socket
a, b = [socket.create_connection(("127.0.0.1", 5004)) for _ in range(2)]
a.sendall(b"one"); b.sendall(b"two")
print("echo:", a.recv(10), b.recv(10))' || bad poll_server
sleep 0.2; cat poll.log

t "34_scan_ports against 127.0.0.1"
python3 "$D/34_scan_ports.py" 127.0.0.1 4998-5004 || bad 34_scan_ports.py
echo
echo "raw_send, raw_capture, and ecat_count are tested with test_raw.sh (it needs root)."

echo
if [ $FAILS -eq 0 ]; then echo "All good."; else echo "Failures: $FAILS"; exit 1; fi
