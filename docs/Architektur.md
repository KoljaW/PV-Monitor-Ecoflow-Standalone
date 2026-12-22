# Architektur

## Schichten

```
 Datenquellen (src/)             Kernlogik (lib/pvcore, PC-getestet)          Ausgabe (src/)
 ┌───────────────────┐          ┌──────────────────────────────┐          ┌───────────────┐
 │ ecoflow_app.cpp   │─Protobuf→│ ecoflow_proto  (Decoder)     │          │ lcd_driver    │
 │ ecoflow_openapi   │─JSON────→│ api_parsers    (JSON, Digest)│          │ (HD44780/I²C) │
 │ sim_source ───────│─Werte───→│ simulator (Rechenmodell)     │          └───────▲───────┘
 │ shelly_client     │─JSON────→│ DataStore (Wert+Zeitstempel) │                  │
 └───────────────────┘          │        ↓                     │                  │
                                │ calc  (Vorzeichen, Auswahl,  │                  │
                                │        Glättung, alt/fehlt)  │→ Model → pages ──┘
                                │ energy (Tageswerte, Tipp)    │          LcdScreen
                                │ brightness, control (Taster, │
                                │   Backoff, Login-Sperre, S5) │
                                └──────────────────────────────┘
```

Auslesen, Berechnen und Anzeigen sind getrennt (Lastenheft 13.1). Alles in `lib/pvcore` kommt ohne
Arduino aus und wird mit `test/native/run_tests.sh` am PC geprüft.

## Aufgaben (FreeRTOS)

| Aufgabe | Prio | Takt | Inhalt |
|---|---|---|---|
| ui | 3 | 25 Hz / 1 Hz | (Stapel 7 KB, ab 0.9.11) Taster, Helligkeit (10 Hz), Berechnung + LCD (1 Hz), Tageswerte, Überwachung der anderen und Gesundheitswächter (`healthTick`, ab 0.9.20), Hardware-Watchdog 30 s |
| net | 2 | 100 Hz | (Stapel 7 KB) verwaiste Webverbindungen beenden (`tcp_care`), WLAN-Zustandsautomat, Hotspot + DNS (Captive Portal), mDNS, NTP; startet den Webserver |
| httpd | 2 | bei Anfrage | Webserver (`esp_http_server` aus dem ESP-IDF): (Stapel 8 KB) sendet gesammelt über `SendBuffer`, bis 4 Verbindungen gleichzeitig, Keep-Alive, älteste wird bei Bedarf geschlossen, Zeitlimits 5 s |
| webjob | 1 | bei Auftrag | entsteht nur für einen Auftrag und beendet sich danach (ab 0.9.9); langsame Web-Aufträge (Shelly suchen/testen), damit keine Anfrage andere blockiert; die Seite fragt nach dem Ergebnis |
| ecoflow | 1 | ständig | (Stapel 8 KB, ab 0.9.11) gewählte Quelle; darf bei TLS-Aufbau blockieren |
| shelly | 1 | 3 s | (Stapel 7 KB) Shelly-Abfrage mit 1,5 s Timeout |
| sim | 1 | 1 s | nur solange die Simulation läuft (ab 0.9.9, 4 KB Stapel): unabhängig von EcoFlow, Shelly, abgesichertem Modus |
| log | 1 | 1 s | (Stapel 6 KB) ausführliches Protokoll (`src/trace.cpp`), Tageskurve (5-min-Mittel) aufzeichnen, alle 30 min ins Archiv anhängen, Tagesabschluss ins Archiv, „Daten löschen“ im Archiv ausführen |

**Simulation** (ab 0.9.6, [Simulation.md](Simulation.md)): `SimState` in `g` (nur Arbeitsspeicher). Ist sie an, ruht die echte
Quelle in `ecoflow`, und die eigene Aufgabe `sim` (ab 0.9.9) schreibt EcoFlow- **und** Shelly-Werte in den
`DataStore`, die Aufgabe `shelly` ruht. `ui` zählt dann in einem eigenen `EnergyCounter` (`simEnergy`), `log` in einer
eigenen Tageskurve (`simRec`) nach simulierter Uhrzeit – beides wird nie gespeichert und beim Beenden verworfen.

**Speichermangel** (ab 0.9.10): Jede Aufgabe und jeder Web-Handler fängt `std::bad_alloc` ab (`try/catch` im Aufgaben-
Durchlauf bzw. im Makro `H()`), sodass nur der eine Vorgang scheitert. Der Webserver hält höchstens 4 Verbindungen.

**Absturzbericht und Speicher** (ab 0.9.8, `src/diag.*`): Jede Aufgabe trägt mit `diag::mark()` ein, was sie gerade
tut (RTC-Speicher, übersteht einen Absturz). `ui` nimmt jede Sekunde eine Speicher-Stichprobe (`diag::sample`). Nach
einem Panic-/Watchdog-Neustart baut `diag::bootCheck()` daraus den Bericht (Protokoll, „Letzte Störung“,
`/api/status` → `system.crash`). Vor jedem TLS-Aufbau prüft `diag::tlsHeapOk()` den Speicher (40 KB frei, 17 KB am
Stück); währenddessen ist `g.efTlsBusy` gesetzt und `shelly` pausiert. Große Puffer (Protokoll-Ausgabe, Kurven,
Update, Simulationskurve) werden nur bei Bedarf belegt. Freier Stapel je Aufgabe: `diag::stacks()`. Die Arduino-Aufgabe `loopTask` (8 KB) wird ab 0.9.11 gleich beim Start beendet (`loop()` löscht sich selbst), alle Arbeit läuft in den Aufgaben oben.

Gemeinsamer Zustand `AppState g` wird nur mit `StateLock` (rekursiver Mutex) gelesen/geschrieben.
Einstellungsänderungen erhöhen `g.cfgGen`; jede Aufgabe lädt dann ihre Kopie neu. Die EcoFlow-Quelle wird nur neu
aufgebaut, wenn sich EcoFlow-relevante Einstellungen ändern (Client-ID-Limit, Login-Zähler).

## Speicher

* Einstellungen: NVS, Schlüssel `cfg` (JSON ohne Geheimnisse) + je Geheimnis ein AES-256-GCM-Blob.
* Tageswerte: `today` (alle 15 min), `hist` (31 Tage, bei Tageswechsel), MQTT-Client-ID `mqcid`.
* Fehlstartzähler, Runden des abgesicherten Modus und Absturzspuren: RTC-Speicher (übersteht Absturz, nicht Stromausfall). Startzähler im NVS, erst nach 60 s stabilem Lauf gespeichert.
* Archiv: LittleFS im Bereich `log` (`src/datalog_store.*`): `/d/JJJJ.bin` Tageswerte, `/m.bin` Monatssummen,
  `/c/JJJJMMTT.bin` Tageskurven. Formate und Rechenlogik in `lib/pvcore/src/datalog.*` (PC-getestet).
* Jeder automatische Schreibvorgang läuft über eine Schreibbremse (`WriteBudget`, Stunden- und Tagesgrenze). Das Archiv hält 24 KB Reserve frei und räumt selbst auf.
* Archivsicherung: `dlog::exportAll` / `dlog::Importer` (Datei mit CRC32 je Datei, nur gültige Pfade). Regeln und Lebensdauer-Rechnung:
  [Datenhaltung.md](Datenhaltung.md).

## Zeit

Monotone Zeit immer 64 Bit (`esp_timer_get_time`) → kein Überlauf nach 49 Tagen. Uhrzeit per NTP mit
POSIX-Zeitzone `CET-1CEST,M3.5.0,M10.5.0/3` (Sommerzeit automatisch).

## Webinterface

* Eine Seite `web/index.html`, beim Bauen gzip-komprimiert eingebettet (`tools/embed_web.py`).
* Abfragen nacheinander mit Zeitlimit (keine Anfrage-Staus), Pause bei verdecktem Tab, Hinweis „Verbindung
  unterbrochen“ im Kopf.
* Expertenmodus: Elemente mit Klasse `x` nur bei `body.expert`. Der Schalter wird im Browser gespeichert
  (`localStorage`), nicht im Gerät.
* Blättern am Display-Spiegel: `POST /api/page {dir}` → `g.webPageCmd` → `PageRotator::step` in der Aufgabe `ui`.
* Lichtsensor: `LdrEstimator` (pvcore) rechnet beide Messungen (ohne/mit internem Pull-Widerstand) in Lux um.
