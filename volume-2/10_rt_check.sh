#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 10_rt_check.sh - checks a machine's real-time tuning WITHOUT CHANGING ANYTHING
# Usage: sudo ./10_rt_check.sh <real-time-cpu>         (e.g.: sudo ./10_rt_check.sh 3)
# Each line: what is checked | what is expected | what was measured | OK or CHECK

CPU=${1:?missing the CPU for real time}          # the argument is required
FAILS=0

row() {                                           # row "what" "expected" "measured"
    local res=OK
    [[ "$3" == $2 ]] || { res=CHECK; FAILS=$((FAILS+1)); }       # $2 can be a pattern
    printf '%-30s %-22s %-28s %s\n' "$1" "$2" "$3" "$res"
}

printf '%-30s %-22s %-28s %s\n' "WHAT" "EXPECTED" "MEASURED" ""
# 1. The kernel: the preemption model in use and the config it booted with
row "preemption model" "*PREEMPT_RT*" "$(uname -v | grep -o 'PREEMPT[_A-Z]*' | head -1)"
row "CONFIG_PREEMPT_RT" "y" "$(grep -s '^CONFIG_PREEMPT_RT=' /boot/config-$(uname -r) | cut -d= -f2)"

# 2. The kernel command line: is the CPU isolated, tickless, and free of RCU callbacks?
list_has() {                                      # does the list "2-3,5" include $CPU?
    local IFS=, p
    for p in $1; do                                # split at the commas
        [[ $p =~ ^([0-9]+)(-([0-9]+))?$ ]] || continue          # "N" or "N-M"; skips "domain"
        local a=${BASH_REMATCH[1]} b=${BASH_REMATCH[3]:-${BASH_REMATCH[1]}}
        (( CPU >= a && CPU <= b )) && { echo included; return; }
    done
    echo missing
}
row "CPU $CPU in isolated"  "included" "$(list_has "$(cat /sys/devices/system/cpu/isolated)")"
NOHZ=$(cat /sys/devices/system/cpu/nohz_full 2>/dev/null)
row "CPU $CPU in nohz_full" "included" "$(list_has "$NOHZ")"
RCU=$(grep -o 'rcu_nocbs=[^ ]*' /proc/cmdline | cut -d= -f2)
row "CPU $CPU in rcu_nocbs" "included" "$(list_has "${RCU:-none}")"

# 3. Frequency and idle
row "governor of CPU $CPU" "performance" \
    "$(cat /sys/devices/system/cpu/cpu$CPU/cpufreq/scaling_governor 2>/dev/null || echo no-cpufreq)"
HOLD=$(ls -l /proc/[0-9]*/fd 2>/dev/null | grep -c cpu_dma_latency)
row "processes with cpu_dma_latency" "[1-9]*" "$HOLD"

# 4. The SMT sibling of the real-time CPU
row "siblings of CPU $CPU" "$CPU" "$(cat /sys/devices/system/cpu/cpu$CPU/topology/thread_siblings_list)"

# 5. Device interrupts that land on the CPU: counted for 5 s
tally() { awk -v c=$((CPU+2)) '$1 ~ /^[0-9]+:$/ { s += $c } END { print s+0 }' /proc/interrupts; }
A=$(tally); sleep 5; B=$(tally)
row "device IRQs in 5 s" "0" "$((B-A))"

# 6. Scheduler and memory limits
row "sched_rt_runtime_us" "-1" "$(cat /proc/sys/kernel/sched_rt_runtime_us)"    # before 6.12
FS=/sys/kernel/debug/sched/fair_server/cpu$CPU/runtime                     # since 6.12
[ -r "$FS" ] && row "fair server of CPU $CPU" "0" "$(cat "$FS")"
row "vm.swappiness" "0" "$(cat /proc/sys/vm/swappiness)"
row "irqbalance" "inactive" "$(systemctl is-active irqbalance 2>/dev/null)"

echo "lines to check: $FAILS"
exit $FAILS                                        # 0 = everything as expected
