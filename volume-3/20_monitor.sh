#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 20_monitor.sh - periodic snapshot of a process (the MainDevice) in CSV, for
# long runs (section 5.8). It only reads /proc: it does not touch the process or the network.
# Usage: sudo ./20_monitor.sh <pid> [period_s] [samples]   (samples 0 = until the process ends)
# Run it as root: no other user can read /proc/<pid>/fd of a process that belongs to root,
# and then the fds column prints "?" (not 0, which would look like real data).
P=${1:?"the pid is missing"}; T=${2:-5}; N=${3:-0}
[ -d /proc/$P ] || { echo "process $P does not exist" >&2; exit 1; }
echo "time,rss_kb,vmsize_kb,threads,rt_threads,fds,cpu_pct,huge_free"
i=0
while [ -d /proc/$P ]; do
  rss=$(awk '/^VmRSS/ {print $2}' /proc/$P/status)        # resident memory: a real leak grows here
  vms=$(awk '/^VmSize/ {print $2}' /proc/$P/status)       # accumulated mappings
  thr=$(awk '/^Threads/ {print $2}' /proc/$P/status)      # threads of the process
  rt=$(ps -L -o cls= -p "$P" | grep -cE 'FF|RR|DLN')      # threads with a real-time policy
  if fd=$(ls /proc/$P/fd 2>/dev/null | wc -l) && [ -r /proc/$P/fd ]; then :; else fd="?"; fi
  cpu=$(ps -o pcpu= -p "$P" | tr -d ' ')                  # average CPU % since the process started
  hug=$(awk '/^HugePages_Free/ {print $2}' /proc/meminfo) # free hugepages (DPDK)
  echo "$(date +%T),$rss,$vms,$thr,$rt,$fd,$cpu,$hug"
  i=$((i + 1)); [ "$N" -gt 0 ] && [ $i -ge "$N" ] && break
  sleep "$T"
done
