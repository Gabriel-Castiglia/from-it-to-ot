#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 11_show_nic.sh - follows the path BIOS -> DMAR -> groups -> driver for each network card
# Usage: sudo ./11_show_nic.sh      (read-only; it changes nothing)

echo "== 1. Did the firmware publish the DMAR table? Did the kernel turn on the IOMMU?"
ls /sys/firmware/acpi/tables/DMAR >/dev/null 2>&1 && echo "DMAR: present" ||
    echo "DMAR: ABSENT (on AMD the table is IVRS)"
echo "remapping units: $(ls /sys/class/iommu/ 2>/dev/null | tr '\n' ' ')"
echo "IOMMU groups: $(ls /sys/kernel/iommu_groups/ 2>/dev/null | wc -l)"
grep -o 'intel_iommu=[^ ]*\|amd_iommu=[^ ]*\|iommu=[^ ]*' /proc/cmdline | tr '\n' ' '; echo

echo "== 2. Each PCI network card: address, driver, IOMMU group, and group neighbors"
for d in /sys/bus/pci/devices/*; do
    [ "$(cat $d/class)" = "0x020000" ] || continue          # 0x020000 = Ethernet controller
    pci=$(basename $d)
    drv=$(basename "$(readlink $d/driver 2>/dev/null)" 2>/dev/null)
    grp=$(basename "$(readlink $d/iommu_group 2>/dev/null)" 2>/dev/null)
    nbr=$(ls $d/iommu_group/devices 2>/dev/null | grep -v "^$pci$" | tr '\n' ' ')
    nic=$(ls $d/net 2>/dev/null)                            # empty if the kernel does not drive it
    printf '%s  driver=%-9s group=%-3s iface=%-8s neighbors=[%s]\n' \
           "$pci" "${drv:-none}" "${grp:--}" "${nic:--}" "$nbr"
done

echo "== 3. VFIO with a real IOMMU or in unsafe mode?"
ls /dev/vfio/ 2>/dev/null | tr '\n' ' '; echo
MODE=/sys/module/vfio/parameters/enable_unsafe_noiommu_mode
echo "enable_unsafe_noiommu_mode=$(cat $MODE 2>/dev/null || echo 'vfio not loaded, or option not in kernel')"

echo "== 4. Hugepages"
grep -E '^HugePages_(Total|Free)|^Hugepagesize' /proc/meminfo
