#!/usr/bin/env python3
"""Dauerlauf-Überwachung (Phase 5, Anforderung S1).

Fragt den PV Monitor alle 60 s über das Webinterface ab und schreibt eine CSV-Datei:
Laufzeit, freier Speicher, Neustartgrund, Verbindungszustände, Werte.
Am Ende (Strg+C) oder jederzeit mit --auswerten: Zusammenfassung (Neustarts, Speichertrend).

  python tools/dauerlauf_monitor.py --host pvmonitor.local
  python tools/dauerlauf_monitor.py --auswerten dauerlauf.csv
"""
import argparse, csv, getpass, os, sys, time
import requests

FIELDS = ["zeit", "uptime_s", "free_heap", "min_free_heap", "max_block", "reset_reason", "boots",
          "wifi_rssi", "ecoflow", "ecoflow_age_s", "ecoflow_bad", "shelly", "shelly_age_s",
          "sonne_w", "haus_w", "netz_w", "soc", "fehler"]


def login(s, base, pw):
    r = s.post(base + "/api/login", json={"password": pw}, headers={"X-PV": "1"}, timeout=10)
    if r.status_code != 200:
        sys.exit("Anmeldung fehlgeschlagen: " + r.text)


def auswerten(fn):
    rows = list(csv.DictReader(open(fn, encoding="utf-8"), delimiter=";"))
    if not rows:
        sys.exit("Keine Daten")
    restarts, prev = [], None
    for r in rows:
        if r["uptime_s"] and prev is not None and int(r["uptime_s"]) < prev:
            restarts.append((r["zeit"], r["reset_reason"]))
        if r["uptime_s"]:
            prev = int(r["uptime_s"])
    ok = [r for r in rows if r["free_heap"]]
    tage = (time.mktime(time.strptime(rows[-1]["zeit"], "%Y-%m-%d %H:%M:%S")) -
            time.mktime(time.strptime(rows[0]["zeit"], "%Y-%m-%d %H:%M:%S"))) / 86400
    print(f"Zeitraum: {rows[0]['zeit']} bis {rows[-1]['zeit']} ({tage:.1f} Tage), {len(rows)} Messungen")
    print(f"Nicht erreichbar: {len(rows) - len(ok)} Messungen")
    print(f"Neustarts: {len(restarts)}")
    for z, g in restarts:
        print(f"   {z}: {g}")
    if len(ok) > 10:
        n = len(ok) // 10
        a = sum(int(r["min_free_heap"]) for r in ok[:n]) / n
        b = sum(int(r["min_free_heap"]) for r in ok[-n:]) / n
        print(f"Kleinster freier Speicher: Anfang Ø {a:.0f} B, Ende Ø {b:.0f} B, Differenz {b - a:+.0f} B")
        print("  -> " + ("kein Abwärtstrend erkennbar" if b >= a - 2048 else "ACHTUNG: Speicher nimmt ab (Leck?)"))


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--host", default="pvmonitor.local")
    p.add_argument("--datei", default="dauerlauf.csv")
    p.add_argument("--intervall", type=int, default=60)
    p.add_argument("--auswerten")
    a = p.parse_args()
    if a.auswerten:
        return auswerten(a.auswerten)
    base = "http://" + a.host
    pw = os.environ.get("PV_WEBPASSWORT") or getpass.getpass("Webpasswort des PV Monitors: ")
    s = requests.Session()
    login(s, base, pw)
    neu = not os.path.exists(a.datei)
    with open(a.datei, "a", newline="", encoding="utf-8") as f:
        w = csv.DictWriter(f, FIELDS, delimiter=";")
        if neu:
            w.writeheader()
        print("Schreibe nach", a.datei, "- beenden mit Strg+C")
        try:
            while True:
                row = {"zeit": time.strftime("%Y-%m-%d %H:%M:%S")}
                try:
                    r = s.get(base + "/api/status", timeout=10)
                    if r.status_code == 401:
                        login(s, base, pw)
                        r = s.get(base + "/api/status", timeout=10)
                    st = r.json()
                    y, v = st["system"], st["values"]
                    row.update(uptime_s=y["uptimeS"], free_heap=y["freeHeap"], min_free_heap=y["minFreeHeap"],
                               max_block=y["maxBlock"], reset_reason=y["resetReason"], boots=y["boots"],
                               wifi_rssi=st["wifi"]["rssi"], ecoflow=st["ecoflow"]["state"],
                               ecoflow_age_s=st["ecoflow"]["ageS"], ecoflow_bad=st["ecoflow"]["bad"],
                               shelly=st["shelly"]["state"], shelly_age_s=st["shelly"]["ageS"],
                               sonne_w=v["sun"]["w"], haus_w=v["house"]["w"], netz_w=v["grid"]["w"], soc=v["soc"]["w"],
                               fehler=" ".join(e["code"] for e in st["errors"]))
                    print(row["zeit"], "Laufzeit", y["uptimeS"], "s, Speicher", y["freeHeap"], "B, EcoFlow", row["ecoflow"])
                except Exception as e:  # noqa: BLE001
                    row["fehler"] = "nicht erreichbar: " + type(e).__name__
                    print(row["zeit"], row["fehler"])
                w.writerow(row)
                f.flush()
                time.sleep(a.intervall)
        except KeyboardInterrupt:
            pass
    auswerten(a.datei)


if __name__ == "__main__":
    main()
