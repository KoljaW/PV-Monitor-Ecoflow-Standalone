#!/usr/bin/env python3
"""Prüft, ob die Firmware in einen Firmware-Platz (app0/app1) passt.

Regel (docs/Datenhaltung.md, CLAUDE.md): ab 90 % Warnung, ab 95 % Fehler.
Ohne Reserve kann ein späteres Update nicht mehr eingespielt werden.
Aufruf: python tools/check_size.py [Umgebung ...]   (Standard: alle gebauten)
"""
import csv
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
WARN, FAIL = 0.90, 0.95


def app_size():
    with open(os.path.join(ROOT, "partitions.csv"), encoding="utf-8") as f:
        rows = [r for r in csv.reader(f) if r and not r[0].strip().startswith("#")]
    for r in rows:
        if r[0].strip() == "app0":
            return int(r[4].strip(), 0)
    raise SystemExit("app0 nicht in partitions.csv")


def main():
    limit = app_size()
    build = os.path.join(ROOT, ".pio", "build")
    envs = sys.argv[1:] or sorted(d for d in os.listdir(build) if os.path.isfile(os.path.join(build, d, "firmware.bin")))
    worst = 0
    for env in envs:
        p = os.path.join(build, env, "firmware.bin")
        n = os.path.getsize(p)
        r = n / limit
        tag = "FEHLER" if r >= FAIL else "WARNUNG" if r >= WARN else "ok"
        print(f"{env:22s} {n/1024:8.1f} KB von {limit/1024:.0f} KB = {r*100:5.1f} %  {tag}")
        worst = max(worst, r)
    if worst >= FAIL:
        sys.exit("Firmware zu groß für den Firmware-Platz (Grenze 95 %)")


if __name__ == "__main__":
    main()
