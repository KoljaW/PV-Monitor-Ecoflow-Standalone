# Projektregeln PV Monitor

Gilt für jede Weiterentwicklung, auch durch eine KI. Ausführlich: `docs/Lastenheft.md` (Abschnitt 13) und
`docs/Datenhaltung.md`.

## Zusammenarbeit
- Deutsch, den Auftraggeber mit „Sie“ ansprechen. Schritt-für-Schritt-Anleitungen statt Kurzformeln.
- **Nie behaupten, etwas sei getestet, wenn es nur geschrieben oder am PC geprüft wurde.** Immer sagen, was auf
  echter Hardware noch offen ist.
- Keine Protokolldetails erfinden. Bei Unklarheit am echten Gerät messen lassen (Phase 0 / Mitschnitte).
- Das Lastenheft ist die Richtung, nicht in Stein gemeißelt. Abweichungen in `docs/Umsetzung_und_Abweichungen.md`.

## Prioritäten bei Zielkonflikten
1. Sicherheit, 2. Stabilität und Langlebigkeit, 3. ehrliche Werte, 4. einfache Bedienung, 5. Funktionsumfang.

## Sicherheit (MUSS)
- **Kein BLE.** EcoFlow nur über die Cloud: App-Login (Standard) oder Open API (optional).
- Einzige Sendung an EcoFlow ist die Datenanforderung (`latestQuotas`/get). **Nie Stellbefehle**, auch nicht an den
  Shelly.
- TLS-Prüfung nie abschalten (kein `setInsecure`).
- Zugangsdaten nie in Protokollen, Sicherungen oder Webantworten. Geheimnisse verschlüsselt im NVS.
- Webinterface nur mit Passwort, keine Portfreigabe. Zustimmung der Person zur Passwortspeicherung.
- Fremden Code oder Protobuf-Definitionen nur nach Lizenzprüfung übernehmen (`NOTICE.md`). Bibliotheken auf feste
  Versionen.

## Hardware ist fertig
- **Keine Hardware-Änderungen mehr.** Neue Funktionen nur per Software.
- Pins (`src/pins.h`): SDA 6, SCL 7, Beleuchtung 4 (PWM), LDR 3 (ADC), Taster 10, BOOT 9 (Ersatz-Taster),
  weiße Status-LED 0 (PWM über NPN). GPIO8/9 nicht für I²C.

## Flash und Langlebigkeit (Ziel ≥ 10 Jahre, mindestens 5)
- Nie im festen Takt kürzer als 15 min schreiben. Werte im Arbeitsspeicher sammeln und gebündelt schreiben.
- Nur bei Änderung schreiben. Jeder automatische Schreibvorgang läuft über die Schreibbremse (`store::`, `dlog::`).
- Gespeicherte Strukturen (`DayTotals`, `CurveSample`, `PeriodTotals`, `DayHistory`) nur hinten erweitern. Alte
  Größen beim Laden übernehmen.
- Flash-Zugriffe, die dauern können, nie in der Anzeige-Aufgabe (`ui`). Dafür gibt es die Aufgabe `log`.
- Neue Speicherwünsche zuerst in `docs/Datenhaltung.md` durchrechnen.
- Firmware höchstens 90 % eines Firmware-Platzes (`python tools/check_size.py`, CI bricht ab 95 % ab).
- `partitions.csv`: `nvs` (0x9000) und `otadata` (0x19000) nie verschieben. `board_upload.arduino.boot_app0` muss
  0x19000 sein. Eine neue Tabelle braucht einmal USB-Flashen; das in Anleitung und Antwort sagen.

## Vor jedem Commit
```bash
./test/native/run_tests.sh
for e in esp32c3 esp32c3_demo esp32c3_absturztest; do pio run -e $e; done
python3 tools/check_size.py
# Webinterface-JavaScript prüfen (node --check auf den <script>-Teil von web/index.html)
```
- Version in `src/version.h` erhöhen, wenn sich die Firmware ändert.
- Betroffene Dokumente mitpflegen: Anleitungen (`docs/anleitung/`), Wartungsanleitung, Umsetzung/Abweichungen,
  README (Testanzahl), bei Hardware-Bezug Schaltplan/Stückliste.
- Commit-Nachrichten auf Deutsch. Auf `claude/erste-umsetzung` und `main` pushen, wenn der Auftraggeber das so
  freigegeben hat. CI muss grün sein.
