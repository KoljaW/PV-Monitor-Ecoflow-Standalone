# PlatformIO-Vorab-Skript: packt web/index.html (gzip) als C-Array nach
# src/generated/web_index.h, dazu web/icon.png (Symbol für den Startbildschirm). Läuft vor jedem Build, schreibt nur bei Änderung.
import gzip, hashlib, os
try:
    Import("env")  # noqa: F821 (nur in PlatformIO vorhanden)
    root = env["PROJECT_DIR"]  # noqa: F821
except NameError:
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

src = os.path.join(root, "web", "index.html")
dst_dir = os.path.join(root, "src", "generated")
dst = os.path.join(dst_dir, "web_index.h")
with open(src, "rb") as f:
    raw = f.read()
data = gzip.compress(raw, compresslevel=9, mtime=0)
body = ",".join(str(b) for b in data)
with open(os.path.join(root, "web", "icon.png"), "rb") as f:
    icon = ",".join(str(b) for b in f.read())
text = ("// Automatisch erzeugt aus web/index.html - nicht von Hand ändern\n#pragma once\n#include <cstdint>\n"
        f"static const uint8_t kWebIndexGz[] = {{{body}}};\n"
        f"static const uint8_t kWebIconPng[] = {{{icon}}};\n"
        # Kennung des Inhalts: Browser fragt beim Neuladen nur nach, ob sich etwas geändert hat (304)
        f"static const char kWebIndexEtag[] = \"\\\"{hashlib.sha256(data).hexdigest()[:16]}\\\"\";\n")
os.makedirs(dst_dir, exist_ok=True)
old = open(dst).read() if os.path.exists(dst) else ""
if old != text:
    with open(dst, "w") as f:
        f.write(text)
    print(f"web_index.h: {len(raw)} -> {len(data)} Bytes (gzip)")
