#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# test_raw.sh - tests raw_send, raw_capture, and ecat_count between two virtual cards.
# Usage: sudo bash test_raw.sh
# The two cards live in their own network namespace (unshare --net): the machine's network is
# not touched, and they disappear at the end.
if [ "$1" != inside ]; then exec unshare --net bash "$0" inside; fi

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

for f in raw_send raw_capture ecat_count; do c "$f.c" gcc -Wall -Wextra -O2 -o "$B/$f" "$f.c"; done
cd "$B" || exit 1
ip link add v0 type veth peer name v1 && ip link set v0 up && ip link set v1 up || { bad "cannot create the veth pair"; exit 1; }
sleep 0.5
t "raw_send over v0, raw_capture on v1"
timeout 3 stdbuf -oL ./raw_capture v1 88b5 > cap.log & sleep 0.5
./raw_send v0 || bad raw_send
sleep 0.5; cat cap.log; grep -q "0x88b5" cap.log || bad raw_capture
t "ecat_count without SubDevices"
./ecat_count v0

echo
if [ $FAILS -eq 0 ]; then echo "All good."; else echo "Failures: $FAILS"; exit 1; fi
