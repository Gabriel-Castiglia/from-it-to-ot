#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# test.sh - compiles the programs of Volume 3 and runs the ones that do not need an EtherCAT network.
# Usage: bash test.sh        (Linux with gcc and python3; with tshark installed it also reads the captures)
# To compile 20_soem_maindevice.c you need SOEM 2.x:  SOEM=~/SOEM SOEM_BUILD=~/build bash test.sh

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

S="-std=c11 -Wall -Wextra -O2"; F="-std=c11 -Wall -Wextra -Wpedantic -O2"
for f in 16_datagrams 16_counters 17_pdo_mapping 18_dc_delays 19_sii 19_frame_budget \
         21_states 21_units 22_grid 22_read_blob 35_accumulator; do c "$f.c" gcc $S $f.c -o "$B/$f"; done
for f in 19_subdevice_events 13_cyclic; do c "$f.c" gcc $S -pthread $f.c -o "$B/$f"; done
for f in 21_pp_1axis 21_csp_1axis 21_pp_2axes; do c "$f.c" gcc $S $f.c -o "$B/$f" -lm; done
for v in 1 2; do c "20_maindevice_sim.c (version $v)" gcc $F -rdynamic -DVERSION_MD=$v 20_maindevice_sim.c -o "$B/md_v$v" -ldl; done
c 20_app_old.c gcc $F -shared -fPIC 20_app_old.c -o "$B/libapp_old.so"
c 20_app_new.c gcc $F -shared -fPIC -pthread 20_app_new.c -o "$B/libapp_new.so"
if [ -n "${SOEM:-}" ]; then
    b=${SOEM_BUILD:-$SOEM/build}
    c 20_soem_maindevice.c gcc -Wall -Wextra -O2 -I"$b/include" -I"$SOEM/include" -I"$SOEM/osal" -I"$SOEM/osal/linux" \
        -I"$SOEM/oshw/linux" 20_soem_maindevice.c -o "$B/md_soem" -L"$b" -lsoem -lpthread -lrt
else echo "skipped  20_soem_maindevice.c (the SOEM variable is not set)"; fi
for f in *.sh system/*.sh; do bash -n "$f" && echo "syntax   $f" || bad "$f"; done

for p in 16_datagrams 17_pdo_mapping 18_dc_delays 19_sii 19_subdevice_events "19_subdevice_events -l" \
         "19_frame_budget 9:23 4:728" "19_frame_budget 9:23 4:728 4:728" "19_frame_budget 9:23 4:704 4:704" \
         21_states 21_units 21_pp_1axis "21_pp_1axis naive" "21_pp_1axis no-arrival" "21_pp_1axis no-data" 21_csp_1axis "21_csp_1axis jump" "21_csp_1axis no-copy" \
         21_pp_2axes "21_pp_2axes different-profile" 22_grid "22_grid 500 240000 30 700" 35_accumulator; do
    t "$p"; timeout 20 "$B"/$p; r=$?; [ $r -eq 0 ] || echo "(exit code $r)"; [ $r -lt 124 ] || bad "$p"
done
for v in fault fault-6 no-data; do             # axis 2 faults or stops reporting: axis 1 brakes with its ramp and the program exits with 1
    t "21_pp_2axes $v"
    timeout 20 "$B/21_pp_2axes" $v > "$B/pp2.txt"; [ $? -eq 1 ] || bad "21_pp_2axes $v did not exit with 1"
    cat "$B/pp2.txt"
    if [ $v = no-data ]; then e2="axis 2: no data, it may still be moving"; else e2="axis 2: torque off, pos -1893"; fi
    for r in "axis 1: torque off, pos -1484" "$e2"; do       # the final position shows that axis 1 braked with torque
        grep -qF -- "$r" "$B/pp2.txt" || bad "21_pp_2axes $v: the line “$r” is missing"
    done
done
t "19_sii with a damaged dump"                 # a category that declares more words than there are
{ head -c 128 /dev/zero; printf '\x29\x00\xff\xff'; } > "$B/damaged.bin"
"$B/19_sii" "$B/damaged.bin" | tail -2; [ ${PIPESTATUS[0]} -lt 124 ] || bad "19_sii with a damaged dump"
t "13_cyclic"; taskset -c 0-1 "$B/13_cyclic" 1000 1000 1 0 || bad 13_cyclic
t "17_read_esi.py"; python3 17_read_esi.py 17_esi_example.xml || bad 17_read_esi.py

t "20: the four combinations of MainDevice and application"
for m in md_v1 md_v2; do for a in old new; do "$B/$m" "$B/libapp_$a.so" 1000 || bad "$m with $a"; done; done
t "20_verify_app.sh"
bash 20_verify_app.sh "$B/md_v2" "$B/libapp_new.so" || bad "20_verify_app.sh with md_v2"
bash 20_verify_app.sh "$B/md_v1" "$B/libapp_new.so" && bad "20_verify_app.sh should have warned with md_v1"
t "20_monitor.sh"
"$B/md_v2" "$B/libapp_new.so" 3000 > /dev/null & P=$!
bash 20_monitor.sh $P 1 2 || bad 20_monitor.sh
wait $P

t "22_eni_to_blob.py and 22_read_blob"
python3 22_eni_to_blob.py 22_eni_example.xml "$B/eni" && "$B/22_read_blob" "$B/eni.bin" || bad "22_read_blob"
python3 22_eni_to_blob.py 22_eni_example.xml "$B/eni_no_dc" --no-dc && "$B/22_read_blob" "$B/eni_no_dc.bin"
head -c 60 "$B/eni.bin" > "$B/short.bin"
"$B/22_read_blob" "$B/short.bin" && bad "22_read_blob should have rejected the truncated file"

t "23_ecat_pcap.py and 23_ecat_startup.py"
python3 -B 23_ecat_pcap.py "$B/ecat.pcap" || bad 23_ecat_pcap.py
python3 -B 23_ecat_startup.py "$B/startup.pcap" || bad 23_ecat_startup.py
if command -v tshark > /dev/null; then
    tshark -r "$B/ecat.pcap" | head -4
    tshark -r "$B/ecat.pcap" -Y 'ecat.cmd == 12 && ecat.cnt != 0 && ecat.cnt != 7'
fi
echo
echo "16_counters and md_soem need raw socket privileges and an EtherCAT network: here they are only compiled."

echo
if [ $FAILS -eq 0 ]; then echo "All good."; else echo "Failures: $FAILS"; exit 1; fi
