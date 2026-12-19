#!/usr/bin/env python3
"""Erzeugt test/native/fixtures/real_bk11.h aus echten, anonymisierten Mitschnitten.

Quelle: test/native/fixtures/captures_bk11/*.hex, aufgenommen mit
  ecoflow_probe.py app --capture ...   (Seriennummern dort bereits durch X ersetzt)
Gerät: Stream Ultra (BK11), Nebengerät in einem Verbund aus 2 Geräten, ohne PV, Akku ca. 26 %.
"""
import glob, os, re, sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.normpath(os.path.join(here, "..", ".."))
src = os.path.join(root, "test", "native", "fixtures", "captures_bk11")
out = os.path.join(root, "test", "native", "fixtures", "real_bk11.h")

lines = ["// Automatisch erzeugt von tools/fixtures/make_real_fixture.py - nicht von Hand ändern.",
         "// ECHTE Mitschnitte (anonymisiert): Stream Ultra BK11, Nebengerät, 2 Geräte im Verbund, ohne PV.",
         "#pragma once", "#include <cstddef>", "#include <cstdint>", ""]
names = []
for fn in sorted(glob.glob(os.path.join(src, "*.hex"))):
    data = bytes.fromhex(open(fn).read().strip())
    if re.search(rb"(BK|HW|R3|P2)[0-9A-Z]{10,}", data):
        sys.exit(f"{fn}: enthält offenbar eine Seriennummer - abgebrochen")
    name = "kBk11_" + os.path.splitext(os.path.basename(fn))[0].split("_")[-1]
    names.append((name, len(data)))
    body = ", ".join(f"0x{b:02x}" for b in data)
    lines.append(f"static const uint8_t {name}[] = {{{body}}};")
lines.append("")
lines.append("struct RealCapture { const uint8_t* data; size_t len; };")
lines.append("static const RealCapture kBk11Captures[] = {" + ", ".join(f"{{{n}, {l}}}" for n, l in names) + "};")
open(out, "w").write("\n".join(lines) + "\n")
print("geschrieben:", out, len(names), "Mitschnitte")
