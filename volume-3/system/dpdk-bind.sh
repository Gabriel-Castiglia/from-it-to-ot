#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# /usr/local/sbin/dpdk-bind.sh  (the #! has to be the first line of the file)
# WARNING: takes the bus ports away from the kernel. By hand, only with the MainDevice stopped.
set -e                                          # any error stops it, so that it shows
PORTS="0000:01:00.0"                             # by ADDRESS, separated by spaces
modprobe vfio-pci
for P in $PORTS; do /usr/local/bin/dpdk-devbind.py -b vfio-pci "$P"; done
