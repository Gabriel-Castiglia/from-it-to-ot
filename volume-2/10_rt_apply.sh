#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 10_rt_apply.sh - applies the real-time tuning that does not survive a reboot
# CAUTION: it moves every interrupt and touches the bus network card. By hand, only with both
# the MainDevice and the machine stopped.
# rt-tuning.service calls it at every boot. It reads which CPU does what from /etc/rt-tuning.conf:
#   CPU_GENERAL=0        the CPU that takes the interrupts and the system's own work
#   NIC_KERNEL=""        bus port handled by a kernel driver (empty if it goes through DPDK)
#   CPU_NIC=2            CPU for the interrupts of that port (never the MainDevice's
#                        or its SMT sibling)
#   TURBO=off            off only if the base frequency is reasonable (measure before and after)
#   CPU_RT=3             the MainDevice's CPU: no fair server reservation (empty = leave it alone)
set -u                                               # an undefined variable is an error
. /etc/rt-tuning.conf                                # loads the variables above

# 1. Frequency: performance governor on every CPU that has cpufreq
for g in /sys/devices/system/cpu/cpu*/cpufreq/scaling_governor; do
    [ -w "$g" ] && echo performance > "$g"
done

# 2. Turbo: according to the configuration (on some CPUs the file does not exist)
T=/sys/devices/system/cpu/intel_pstate/no_turbo
[ -w $T ] && { [ "$TURBO" = off ] && echo 1 > $T || echo 0 > $T; }

MASK=$(printf '%x' $((1 << CPU_GENERAL)))            # CPU 0 -> 1, CPU 1 -> 2, CPU 2 -> 4

# 3. Interrupts: all of them to the general CPU. The kernel does not let some (0, 2) be moved.
for f in /proc/irq/[0-9]*/smp_affinity_list; do
    echo "$CPU_GENERAL" > "$f" 2>/dev/null
done
echo "$MASK" > /proc/irq/default_smp_affinity        # those created later

# 4. Deferred kernel work (writing to disk) off the reserved CPUs
echo "$MASK" > /sys/bus/workqueue/devices/writeback/cpumask 2>/dev/null

# 5. The bus port under the kernel: one queue, no coalescing, and its IRQs on CPU_NIC
if [ -n "$NIC_KERNEL" ]; then
    ethtool -L "$NIC_KERNEL" combined 1 2>/dev/null  # FIRST: the driver re-creates its IRQs
    ethtool -C "$NIC_KERNEL" rx-usecs 0 2>/dev/null  # no coalescing (chapter 6)
    ethtool -C "$NIC_KERNEL" tx-usecs 0 2>/dev/null  # some drivers reject it on its own
    for i in $(grep -w "$NIC_KERNEL" /proc/interrupts | cut -d: -f1); do
        echo "$CPU_NIC" > /proc/irq/$i/smp_affinity_list   # AFTERWARD: the IRQs are now final
    done
fi

# 6. Since 6.12: no fair server reservation on the real-time CPU (CPU_RT empty = leave it alone).
#    It is the same risk as sched_rt_runtime_us = -1 on earlier kernels.
FS=/sys/kernel/debug/sched/fair_server/cpu${CPU_RT:-x}/runtime
[ -n "${CPU_RT:-}" ] && [ -w "$FS" ] && echo 0 > "$FS"    # goes back to 50 ms at every boot
exit 0                                               # the check script says whether it worked
