# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# read_tag.py: reads and writes tags of a Logix PLC (install with: pip install pycomm3)
# It WRITES to the PLC: only with a test bench PLC, never with the PLC of a machine in service.
from pycomm3 import LogixDriver

with LogixDriver("192.0.2.10/0") as plc:   # documentation IP; /0 = processor in slot 0
    print(plc.read("Level"))               # Read_Tag (0x4C)
    plc.write("Setpoint", 500)             # Write_Tag (0x4D); it takes the type from the PLC tag list

# Output (example, not measured):
# Tag(tag='Level', value=1234, type='DINT', error=None)
