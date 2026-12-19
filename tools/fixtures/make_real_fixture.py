#!/usr/bin/env python3
"""Erzeugt test/native/fixtures/real_bk11.h aus echten, anonymisierten Mitschnitten.

Quellen (aufgenommen mit `ecoflow_probe.py app --capture ...`, Seriennummern dort bereits durch X ersetzt):
  test/native/fixtures/captures_bk11/       Stream Ultra (BK11), NEBENgerät im Verbund aus 2 Geräten
  test/native/fixtures/captures_bk11_main/  Stream Ultra (BK11), HAUPTgerät desselben Verbunds
Beide ohne PV, Akku ca. 26 %, keine Last.
"""
import glob, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.normpath(os.path.join(here, "..", ".."))
fix = os.path.join(root, "test", "native", "fixtures")
out = os.path.join(fix, "real_bk11.h")
sets = [("captures_bk11", "kBk11Slave"), ("captures_bk11_main", "kBk11Main")]

lines = ["// Automatisch erzeugt von tools/fixtures/make_real_fixture.py - nicht von Hand ändern.",
         "// ECHTE Mitschnitte (anonymisiert): 2x Stream Ultra BK11 im Verbund (Neben-/Hauptgerät), ohne PV.",
         "#pragma once", "#include <cstddef>", "#include <cstdint>", "",
         "struct RealCapture { const uint8_t* data; size_t len; };", ""]
for folder, prefix in sets:
    names = []
    for fn in sorted(glob.glob(os.path.join(fix, folder, "*.hex"))):
        data = bytes.fromhex(open(fn).read().strip())
        if re.search(rb"(BK|HW|R3|P2)[0-9A-Z]{10,}", data):
            sys.exit(f"{fn}: enthält offenbar eine Seriennummer - abgebrochen")
        name = prefix + "_" + os.path.splitext(os.path.basename(fn))[0].replace("app_", "")
        names.append((name, len(data)))
        lines.append(f"static const uint8_t {name}[] = {{{', '.join(f'0x{b:02x}' for b in data)}}};")
    lines.append(f"static const RealCapture {prefix}Captures[] = {{" +
                 ", ".join(f"{{{n}, {l}}}" for n, l in names) + "};")
    lines.append("")
open(out, "w").write("\n".join(lines))
print("geschrieben:", out)
