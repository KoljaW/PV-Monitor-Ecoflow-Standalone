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

Auslesen, Berechnen und Anzeigen sind getrennt (Lastenheft 13). Alles in `lib/pvcore` kommt ohne
Arduino aus und wird mit `test/native/run_tests.sh` am PC geprüft.

## Aufgaben (FreeRTOS)

| Aufgabe | Prio | Takt | Inhalt |
|---|---|---|---|
| ui | 3 | 25 Hz / 1 Hz | (Stapel 7 KB) Taster, Helligkeit (10 Hz), Berechnung + LCD (1 Hz), Tageswerte, Überwachung der anderen und Gesundheitswächter (`healthTick`), Hardware-Watchdog 30 s |
| net | 2 | 100 Hz | (Stapel 7 KB) verwaiste Webverbindungen beenden (`tcp_care`), WLAN-Zustandsautomat, Hotspot + DNS (Captive Portal), mDNS, NTP; startet den Webserver |
| httpd | 2 | bei Anfrage | Webserver (`esp_http_server` aus dem ESP-IDF): (Stapel 8 KB) sendet gesammelt über `SendBuffer`, bis 4 Verbindungen gleichzeitig, Keep-Alive, älteste wird bei Bedarf geschlossen, Zeitlimits 5 s |
| webjob | 1 | bei Auftrag | entsteht nur für einen Auftrag und beendet sich danach; langsame Web-Aufträge (Shelly suchen/testen), damit keine Anfrage andere blockiert; die Seite fragt nach dem Ergebnis |
| ecoflow | 1 | ständig | (Stapel 8 KB) gewählte Quelle; darf bei TLS-Aufbau blockieren |
| shelly | 1 | 3 s | (Stapel 7 KB) Shelly-Abfrage mit 1,5 s Timeout |
| sim | 1 | 1 s | nur solange die Simulation läuft (4 KB Stapel): unabhängig von EcoFlow, Shelly, abgesichertem Modus |
| log | 1 | 1 s | (Stapel 6 KB) ausführliches Protokoll (`src/trace.cpp`), Tageskurve (5-min-Mittel) aufzeichnen, alle 30 min ins Archiv anhängen, Tagesabschluss ins Archiv, „Daten löschen“ im Archiv ausführen |

**Simulation** ([Simulation.md](Simulation.md)): `SimState` in `g` (nur Arbeitsspeicher). Ist sie an, ruht die echte
Quelle in `ecoflow`, und die eigene Aufgabe `sim` schreibt EcoFlow- **und** Shelly-Werte in den
`DataStore`, die Aufgabe `shelly` ruht. `ui` zählt dann in einem eigenen `EnergyCounter` (`simEnergy`), `log` in einer
eigenen Tageskurve (`simRec`) nach simulierter Uhrzeit – beides wird nie gespeichert und beim Beenden verworfen.

**Speichermangel**: Jede Aufgabe und jeder Web-Handler fängt `std::bad_alloc` ab (`try/catch` im Aufgaben-
Durchlauf bzw. im Makro `H()`), sodass nur der eine Vorgang scheitert. Der Webserver hält höchstens 4 Verbindungen.

**Absturzbericht und Speicher** (`src/diag.*`): Jede Aufgabe trägt mit `diag::mark()` ein, was sie gerade
tut (RTC-Speicher, übersteht einen Absturz). `ui` nimmt jede Sekunde eine Speicher-Stichprobe (`diag::sample`). Nach
einem Panic-/Watchdog-Neustart baut `diag::bootCheck()` daraus den Bericht (Protokoll, „Letzte Störung“,
`/api/status` → `system.crash`). Vor jedem TLS-Aufbau prüft `diag::tlsHeapOk()` den Speicher (40 KB frei, 17 KB am
Stück); währenddessen ist `g.efTlsBusy` gesetzt und `shelly` pausiert. Große Puffer (Protokoll-Ausgabe, Kurven,
Update, Simulationskurve) werden nur bei Bedarf belegt. Freier Stapel je Aufgabe: `diag::stacks()`. Die Arduino-Aufgabe `loopTask` (8 KB) wird gleich beim Start beendet (`loop()` löscht sich selbst), alle Arbeit läuft in den Aufgaben oben.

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

## Wichtige Entscheidungen

| Thema | Entscheidung | Grund |
|---|---|---|
| EcoFlow-Zugang | App-Login als Standard, Open API optional, kein BLE | sofort nutzbar ohne Antrag; die offizielle Schnittstelle bleibt als Ausweg |
| Nur lesen | einzige Sendung an EcoFlow ist die Datenanforderung, am Shelly nur HTTP GET | nichts an fremden Geräten ändern; deshalb auch kein CoIoT-/MQTT-Push vom Shelly |
| Zugangsdaten | AES-256-GCM im NVS, Schlüssel im selben Flash | schützt vor zufälligem Mitlesen; volle Flash-Verschlüsselung ist nicht umkehrbar ([Sicherheit.md](Sicherheit.md)) |
| Webserver | `esp_http_server`, gesammeltes Senden, verwaiste Verbindungen beenden (`tcp_care`) | der Arduino-Webserver bedient nur eine Verbindung; lwIP hält Daten abgebrochener Verbindungen sonst bis zu 38 min |
| WLAN-Zustand | `linkUp()` prüft Status, Verbindung und IP | die Arduino-Bibliothek meldet nach manchen Trennungen weiter „verbunden“ |
| WLAN-Puffer | je 16 statt 32 Pakete (`__wrap_esp_wifi_init`) | 32 könnten mehr belegen, als frei ist |
| Neustart als letzte Rettung | nur wenn WLAN da ist, aber 60 min weder EcoFlow noch Shelly antworten, oder eine Aufgabe hängt | reiner Internetausfall oder ein ausgeschalteter Speicher ist kein Grund |
| Nebengerät eingetragen | eigener Akkustand, Systemwerte „--“, Hinweis E12 | Nebengeräte senden Systemwerte als 0 |
| Verbund mehrerer Geräte | Lieferung ans Haus aus der Summe (Feld 992) | Feld 616 kennt nur das eigene Gerät |
| Alte Werte | Sanduhr vor dem Wert, dann „--“ mit Uhrzeit | nie Altes als aktuell zeigen |
| Lichtsensor | zweite Messung mit dem internen Pull-Widerstand | der Messeingang ist unter etwa 1 Lux am Anschlag, die Hardware bleibt unverändert |
| Lichtsensor im Dunkeln | dunkelster bekannter Zustand als zweiter Bezugspunkt, gespeichert | der interne Widerstand steigt mit der Spannung (31 kΩ bei Dämmerlicht gemessen); ein einziger Wert ergab im Dunkeln glatt 0 Lux |
| QR-Code | als druckbarer Zettel aus dem Webinterface, eigener Erzeuger (Version 3-M) im Browser | auf dem LCD gehen nur 8 frei gezeichnete Zeichen zugleich, nötig wären mindestens 24 |
| Großansichten | genau ein Wert je Seite, kein Wechsel innerhalb einer Seite | zwei Zahlen oder Einheiten auf einer Seite irritieren |
| Keine echte App (PWA) | nur Symbol auf dem Startbildschirm | Android installiert nur Seiten mit HTTPS und gültigem Zertifikat; das gibt es für ein Gerät im Heimnetz nicht ohne fremde Server oder unsichere Ausnahmen |
| Doppelklick | Fenster 350 ms, Wecken schon beim ersten Drücken | der einfache Druck darf sich nicht träge anfühlen |
| BOOT-Taste | dient nach dem Start als Ersatz-Taster | Bedienung auch bei defektem Taster |
| `boot_app0` | Adresse 0x19000 | PlatformIO schriebe sie sonst mitten in den Einstellungsbereich |
| Wiederherstellen | WLAN wird aus einer Sicherung nie geändert | Aussperren vermeiden |
