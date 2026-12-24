# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# file: 17_read_esi.py - the first things to look at in an ESI, on one screen.
# Usage: python3 17_read_esi.py <esi-file.xml>
# It uses only the Python standard library (xml.etree), with nothing to install.
import sys
import xml.etree.ElementTree as ET


def hexa(txt):
    """The ESI writes hexadecimal numbers as #x1234; this turns them into 0x1234."""
    return txt.replace("#x", "0x") if txt else "-"


root = ET.parse(sys.argv[1]).getroot()                  # fails here if the XML is malformed
print("Vendor     :", hexa(root.findtext("Vendor/Id")), root.findtext("Vendor/Name"))
for dev in root.iter("Device"):                          # one ESI can describe several devices
    t = dev.find("Type")
    print("Device     :", t.text, "ProductCode", hexa(t.get("ProductCode")),
          "Revision", hexa(t.get("RevisionNo")))
    for i, sm in enumerate(dev.findall("Sm")):           # the order of the Sm elements is their number
        print("  SM%d %-8s start %s  control %s  size %s" % (
            i, sm.text, hexa(sm.get("StartAddress")), hexa(sm.get("ControlByte")),
            sm.get("DefaultSize", "(set by the mapping)")))
    for type_ in ("RxPdo", "TxPdo"):                     # Rx: the device receives; Tx: the device sends
        for pdo in dev.findall(type_):
            print("  %s %s -> SM%s%s" % (type_, hexa(pdo.findtext("Index")), pdo.get("Sm", "?"),
                                          "  (fixed)" if pdo.get("Fixed") == "1" else ""))
            for e in pdo.findall("Entry"):
                print("     %s:%s  %2s bits  %s" % (hexa(e.findtext("Index")), e.findtext("SubIndex"),
                                                   e.findtext("BitLen"), e.findtext("Name")))
    mb = dev.find("Mailbox")
    print("  Mailbox  :", " ".join(x.tag for x in mb) if mb is not None else "none")
    for op in dev.findall("Dc/OpMode"):                  # the synchronization modes it accepts
        print("  Mode     : %-12s AssignActivate %s"
              % (op.findtext("Name"), hexa(op.findtext("AssignActivate"))))
