# PV Monitor – EcoFlow Stream Ultra auf einem 4×20-LCD

Kleines, eigenständiges Anzeigegerät (ESP32-C3 + 2004-LCD) für eine **EcoFlow Stream Ultra** – ohne
Smart-Home-Zentrale, ohne eigenen Server. Einstecken und ablesen; optional Dashboard im Browser
(`http://pvmonitor.local`). Daten kommen **über die EcoFlow-Cloud** (kein Bluetooth) und optional
lokal von einem **Shelly 3EM** am Hausanschluss. Das Gerät **liest nur** – es schaltet und verstellt nichts.

```
Sonne:         642 W
Haus:          310 W
Akku:   87 %    lädt
Netzbezug:       0 W
```

## Stand

| Teil | Stand |
|---|---|
| Kernlogik (Protobuf-Decoder, Berechnung, Anzeige, Helligkeit, Taster, Überwachung) | geschrieben, **75 PC-Tests grün**, davon 4 mit echten Mitschnitten (Haupt- und Nebengerät) (mit Address-/UB-Sanitizer, Fuzzing) |
| Firmware ESP32-C3 | **kompiliert** (`esp32c3`, `esp32c3_demo`, `esp32c3_absturztest`), **noch nicht auf Hardware getestet** |
| Webinterface | im Browser gegen eine Attrappe geprüft, noch nicht am Gerät |
| EcoFlow-Protokoll | aus HA-Integrationen + ioBroker; **EcoFlow-Login und Dekodierung am echten Gerät bestätigt** (Mitschnitte 2× Stream Ultra, Haupt- und Nebengerät, ohne PV); Vorzeichen unter Last noch offen |

Details und Abweichungen vom Lastenheft: [docs/Umsetzung_und_Abweichungen.md](docs/Umsetzung_und_Abweichungen.md)

## Schritt-für-Schritt-Anleitungen (hier anfangen)

Für jede Phase gibt es eine ausführliche Anleitung mit allen Klicks, erwarteten Ausgaben und Lösungen:
**[docs/anleitung/README.md](docs/anleitung/README.md)** – Vorbereitung am PC, Phase 0 bis 6, Protokollvorlage.

## Wichtigste Entscheidung: zwei EcoFlow-Zugänge, beide über die Cloud (kein Bluetooth)

1. **EcoFlow-Login (Standard):** E-Mail/Passwort wie in der EcoFlow-App → MQTT über TLS → Protobuf.
   Sofort nutzbar, kein Antrag nötig. Inoffiziell (wie die App selbst), kann sich bei EcoFlow ändern.
2. **Offizielle Open API (optional):** Access-/Secret-Key aus dem EcoFlow-Entwicklerportal. Kein Kontopasswort
   auf dem Gerät, offizielle Schnittstelle, JSON über HTTPS, Freischaltung dauert einige Tage.

Bluetooth (BLE) wird bewusst **nicht** unterstützt.

Beide stecken hinter derselben austauschbaren Schnittstelle (`src/ecoflow_source.h`), dazu eine **Simulation** zum Ausprobieren ohne echte Anlage ([docs/Simulation.md](docs/Simulation.md)).

## Schnellstart

```bash
./test/native/run_tests.sh                 # Tests am PC
./test/lwip/run.sh                         # Webverbindungen gegen das Original-lwIP (lädt es beim ersten Mal)
pio run -e esp32c3_demo -t upload          # Hardware mit Simulation testen (Phase 1)
pio run -e esp32c3 -t upload               # normale Firmware
```

Phase 0 (EcoFlow am PC prüfen):

```bash
pip install -r tools/phase0/requirements.txt
python tools/phase0/ecoflow_probe.py openapi --sn BK11Z... --shelly 192.168.178.50
python tools/phase0/ecoflow_probe.py app --sn BK11Z... --email ich@example.org --capture tools/phase0/captures
```

## Dokumentation

| Dokument | Inhalt |
|---|---|
| [docs/anleitung/](docs/anleitung/README.md) | **Schritt-für-Schritt-Anleitungen je Phase** und Protokollvorlage |
| [docs/Lastenheft.md](docs/Lastenheft.md) | Anforderungen (fortgeschrieben) |
| [docs/Schaltplan.md](docs/Schaltplan.md) | Verdrahtung, Pegelwandler, Dimmschaltung |
| [docs/Stueckliste.md](docs/Stueckliste.md) | Bauteile |
| [docs/Flashen.md](docs/Flashen.md) | Bauen, Flashen, Update, Tests |
| [docs/Installation.md](docs/Installation.md) | Einrichtung beim Nutzer, Shelly-Prüfung, Vorzeichen |
| [docs/Kurzanleitung.html](docs/Kurzanleitung.html) | eine Seite in großer Schrift für die Nutzer (ausdrucken) |
| [docs/Wartungsanleitung.md](docs/Wartungsanleitung.md) | Fehlercodes E01–E14, Fernhilfe, Selbstheilung |
| [docs/Protokoll.md](docs/Protokoll.md) | EcoFlow-/Shelly-Protokoll, Quellen, Herleitung der Vorzeichen |
| [docs/Shelly.md](docs/Shelly.md) | Shelly-Anbindung: Geräte, Werte, Robustheit, Zusammenspiel mit EcoFlow |
| [docs/Architektur.md](docs/Architektur.md) | Aufbau der Software |
| [docs/Datenhaltung.md](docs/Datenhaltung.md) | Speicheraufteilung, Datenarchiv, Flash-Lebensdauer (> 10 Jahre) |
| [docs/Sicherheit.md](docs/Sicherheit.md) | Sicherheit, Datenschutz, Restrisiken, Prüfliste |
| [docs/Hardware_Rev2_Ideen.md](docs/Hardware_Rev2_Ideen.md) | nur Information: bessere Lichtsensoren u. a. für einen späteren Neubau |
| [CLAUDE.md](CLAUDE.md) | verbindliche Projektregeln für die Weiterentwicklung |

## Aufbau

```
lib/pvcore/        plattformunabhängige Logik (am PC getestet)
src/               ESP32-spezifisch: Aufgaben, WLAN, Web, EcoFlow, Shelly, LCD, Speicher
web/index.html     Webinterface (wird beim Build gzip-komprimiert eingebettet)
test/native/       PC-Tests
test/lwip/         Versuch: abgebrochene Webverbindungen mit dem Netzwerkcode von Espressif
tools/phase0/      Python-Skript für Phase 0
tools/dauerlauf_monitor.py   Aufzeichnung für den 30-Tage-Dauerlauf (Phase 5)
tools/fixtures/    Erzeugung der Testnachricht
docs/              Dokumentation
```

Lizenz: MIT (siehe `LICENSE`), fremde Quellen siehe `NOTICE.md`.
