#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
cd /home/<user>/ethercat_maindevice                # the MainDevice looks for its .so files here
export LD_LIBRARY_PATH=.:$LD_LIBRARY_PATH          # ...and so does the dynamic linker
exec taskset -c 3 ./maindevice                     # CPU for the threads that it does not pin (section 5.3)
