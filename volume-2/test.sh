#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# test.sh - compiles the programs of Volume 2 and runs the ones that change nothing on the machine.
# Usage: bash test.sh        (Linux with gcc and make; 2 or more CPUs)
# As root, it also runs 09_inversion, which uses real-time priorities, and 11_pagemap sees the physical frames.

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

cp -r ./* "$B" && cd "$B" || exit 1
W="-Wall -Wextra -O2"; S="-std=c11 -Wall -Wextra -O2"
c hello.c                gcc $W -o hello hello.c
c "hello.c (-static)"    gcc $W -static -o hello_static hello.c
for f in costs loop 10_hold_latency 11_pagemap ecat_count; do c "$f.c" gcc $W -o $f $f.c; done
for f in 09_queue 09_inversion; do c "$f.c" gcc $W -pthread -o $f $f.c; done
c 12_frame.c             gcc $S -o frame 12_frame.c
c 12_registers.c         gcc $S -o reg 12_registers.c
c "12_ub.c (-O0)"        gcc -O0 -Wall -Wextra 12_ub.c -o ub0
c "12_ub.c (UBSan)"      gcc -O1 -g -fsanitize=undefined 12_ub.c -o ubs
c "12_asan.c (with two warnings, the ones in the book)" gcc $S 12_asan.c -o asan0
c "12_asan.c (ASan)"     gcc -std=c11 -g -O1 -fsanitize=address -fno-omit-frame-pointer 12_asan.c -o asan1
c "12_wait.c (-O0)"      gcc -O0 -pthread 12_wait.c -o e00
c "12_wait.c (-O2)"      gcc -O2 -pthread 12_wait.c -o e02
c "12_wait.c (volatile)" gcc -O2 -DWITH_VOLATILE -pthread 12_wait.c -o e02v
c 12_analyzer.c          gcc -std=c11 -Wall -Wextra -O0 -c 12_analyzer.c
for f in 13_race 13_cyclic 13_double_buffer; do c "$f.c" gcc $S -pthread $f.c -o $f; done
c "13_race.c (TSan)"     gcc -g -O1 -fsanitize=thread -pthread 13_race.c -o tsan
c 14_memory.c            gcc -O2 14_memory.c -o app14 -Wl,-Map=app14.map
c "14_old_c.c (gnu17)"   gcc -std=gnu17 -Wall -c 14_old_c.c
c 14_date.c              gcc -O2 14_date.c -o date14
c 35_macro_extern.c      gcc $S 35_macro_extern.c -o macro
if gcc $S -DBAD 35_macro_extern.c -o macro_bad 2> bad.log; then bad "35_macro_extern.c with -DBAD should have failed"
else echo "does not compile, as the book says: 35_macro_extern.c with -DBAD"; fi
if command -v make > /dev/null; then c "12_modules (make)" make -s -C 12_modules
else c "12_modules (no make on this machine)" gcc -std=c11 -Wall -Wextra -Wpedantic -Wconversion 12_modules/main.c 12_modules/sensor.c -o 12_modules/app; fi
c 12_plugin/plugin.c     gcc -O2 -fPIC -fvisibility=hidden -shared 12_plugin/plugin.c -o 12_plugin/libplugin.so
c 12_plugin/host.c       gcc -O2 12_plugin/host.c -o 12_plugin/host -ldl
c app_api.h              gcc -std=c11 -Wall -Wextra -fsyntax-only -x c app_api.h
for f in *.sh system/*.sh; do bash -n "$f" && echo "syntax   $f" || bad "$f"; done

t hello;             echo "hello kernel" > greeting.txt; ./hello || bad hello
t costs;             taskset -c 1 ./costs || bad costs
t "loop: 2000 cycles of 1 ms, normal policy"; taskset -c 1 ./loop 1000 2000 0 | head -2
t 09_queue;          ./09_queue copy || bad 09_queue; ./09_queue reference
t 12_frame;          ./frame || bad frame
t 12_registers;      ./reg || bad reg
t 12_ub;             ./ub0; ./ubs
t 12_asan;           ./asan0; ./asan1 2>&1 | grep SUMMARY || bad "ASan did not see the error in 12_asan.c"
t 12_wait;           timeout 4 ./e00 || bad "12_wait -O0"; timeout 4 ./e02v || bad "12_wait with volatile"
timeout 2 ./e02; [ $? -eq 124 ] && echo "without volatile and with -O2 it never ends, as the book says"
t 12_modules;        12_modules/app || bad 12_modules
t 12_plugin;         (cd 12_plugin && ./host) || bad 12_plugin
t 13_race;           ./13_race; ./13_race mutex || bad mutex; ./13_race atomic || bad atomic
t 13_cyclic;         taskset -c 0-1 ./13_cyclic 1000 1000 1 0 || bad 13_cyclic
t 13_double_buffer;  for m in nolock shortlock longlock; do taskset -c 0-1 ./13_double_buffer $m 0 1 1000 200 || bad "$m"; done
t 14_memory;         size app14
t 14_date;           ./date14 || bad date14
t 35_macro_extern;   ./macro || bad macro
t 11_pagemap;        ./11_pagemap | tail -1
t 11_show_nic;       bash 11_show_nic.sh || bad 11_show_nic.sh
if [ "$(id -u)" = 0 ]; then
    t "09_inversion (root)"; ./09_inversion none 1 | tail -1; ./09_inversion inherit 1 | tail -1
fi
echo
echo "Not run here: 10_rt_apply.sh and the files in system/ (they change the machine), 10_rt_check.sh"
echo "(it takes 5 s and needs the real-time CPU), 10_hold_latency (it stays waiting), and 14_build_and_deploy.sh"
echo "(it needs a target machine)."

echo
if [ $FAILS -eq 0 ]; then echo "All good."; else echo "Failures: $FAILS"; exit 1; fi
