#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# MainDevice launcher for systemd (it already runs as root: no sudo needed).
cd /opt/maindevice                          # the program looks for its configuration here
export LD_LIBRARY_PATH=.:$LD_LIBRARY_PATH   # its .so libraries are in the same directory
exec taskset -c 3 ./maindevice              # exec: the script is REPLACED by the program,
                                            # so systemd sends the signals straight to it;
                                            # taskset -c 3: the reserved CPU (section 2.13)
