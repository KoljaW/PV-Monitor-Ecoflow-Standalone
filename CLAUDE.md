# Projektregeln PV Monitor

Gilt für jede Weiterentwicklung, auch durch eine KI. Ausführlich: `docs/Lastenheft.md` (Abschnitt 12 und 13),
`docs/Datenhaltung.md` (Flash) und `docs/Sicherheit.md` (Sicherheit, Prüfliste).

## Zusammenarbeit
- Deutsch, den Auftraggeber mit „Sie“ ansprechen. Schritt-für-Schritt-Anleitungen statt Kurzformeln.
- **Nie behaupten, etwas sei getestet, wenn es nur geschrieben oder am PC geprüft wurde.** Immer sagen, was auf
  echter Hardware noch offen ist.
- Keine Protokolldetails erfinden. Bei Unklarheit am echten Gerät messen lassen (Fernhilfe-Aufzeichnung).
- Das Lastenheft ist final (Stand je Anforderung in den Tabellen). Neue Wünsche dort einarbeiten, Entscheidungen mit Grund in
  `docs/Architektur.md`, jede Version in `CHANGELOG.md`.
- **Das Repository ist öffentlich:** keine Namen, Anlässe, Adressen, Seriennummern, MAC-Adressen oder Protokolle der Nutzer
  einchecken, auch nicht in Commit-Nachrichten.

## Prioritäten bei Zielkonflikten
1. Sicherheit, 2. Stabilität und Langlebigkeit, 3. ehrliche Werte, 4. einfache Bedienung, 5. Funktionsumfang.

## Sicherheit (MUSS)
- **Kein BLE.** EcoFlow nur über die Cloud: App-Login (Standard) oder Open API (optional).
- Einzige Sendung an EcoFlow ist die Datenanforderung (`latestQuotas`/get). **Nie Stellbefehle**, auch nicht an den
  Shelly.
- TLS-Prüfung nie abschalten (kein `setInsecure`).
- Zugangsdaten nie in Protokollen, Sicherungen oder Webantworten. Geheimnisse verschlüsselt im NVS.
- Webinterface nur mit Passwort, keine Portfreigabe. Zustimmung der Person zur Passwortspeicherung.
- „Angemeldet bleiben“ (ab 0.9.15): nie das Passwort speichern, nur zufälliger Schlüssel im Cookie `pvr`, im Gerät nur
  sein SHA-256, fester Ablauf 30 Tage. `isAuthed()` muss `pvr` auch ohne Sitzungs-Cookie `pvs` prüfen (es lebt nur 12 h). Passwortwechsel und „Überall abmelden“ löschen alle Einträge.
- EcoFlow-Server nur unter `ecoflow.com` (`clampAll`), damit Zugangsdaten nie an fremde Server gehen.
- Fremden Code oder Protobuf-Definitionen nur nach Lizenzprüfung übernehmen (`NOTICE.md`). Bibliotheken auf feste
  Versionen.
- Jede ändernde Web-Adresse mit `guard(true)` (Anmeldung, `X-PV`-Kopfzeile, Host-Prüfung). Texte vom Gerät im Browser
  nur über `esc()`/`textContent`. Prüfliste in `docs/Sicherheit.md` vor jeder Veröffentlichung abhaken.
- Sicherung: jede neue Einstellung in `settingsToJson`/`settingsFromJson` (ohne Geheimnisse) und im Rundlauftest
  `backup_roundtrip_keeps_every_setting`; Werte beim Einspielen immer begrenzen (`clampAll`).

## Hardware ist fertig
- **Es gibt genau eine Firmware** (Umgebung `esp32c3`). Keine Sonder-Builds; zum Ausprobieren dient die Simulation.
- **Keine Hardware-Änderungen mehr.** Neue Funktionen nur per Software. Ideen für einen späteren Neubau nur in
  `docs/Hardware_Rev2_Ideen.md` sammeln.
- Pins (`src/pins.h`): SDA 6, SCL 7, Beleuchtung 4 (PWM), LDR 3 (ADC), Taster 10, BOOT 9 (Ersatz-Taster),
  weiße Status-LED 0 (PWM über NPN; die LED sitzt im Taster). GPIO8/9 nicht für I²C.

## Flash und Langlebigkeit (MUSS: 10 Jahre Dauerbetrieb, auch im schlimmsten Fall)
- Nie in einem festen Takt schreiben, der kürzer als 15 min ist. Werte im Arbeitsspeicher sammeln und gebündelt
  schreiben.
- Nur bei Änderung schreiben. Jeder automatische Schreibvorgang läuft über die Schreibbremse (`store::`, `dlog::`).
  Sie hat eine Stunden- und eine Tagesgrenze.
- **Speicher wird nie voll, das Gerät läuft immer:** feste Reserve, Aufräumregeln, Freiraum vor jedem Schreiben
  prüfen. Ein Archivfehler darf Anzeige, Messung und Webinterface nie aufhalten.
- Gespeicherte Strukturen (`DayTotals`, `CurveSample`, `PeriodTotals`, `DayHistory`) nur hinten erweitern. Alte
  Größen beim Laden übernehmen.
- Flash-Zugriffe, die dauern können, nie in der Anzeige-Aufgabe (`ui`). Dafür gibt es die Aufgabe `log`.
- Neue Speicherwünsche zuerst in `docs/Datenhaltung.md` durchrechnen.
- Firmware höchstens 90 % eines Firmware-Platzes (`python tools/check_size.py`, CI bricht ab 95 % ab).
- `partitions.csv`: `nvs` (0x9000) und `otadata` (0x19000) nie verschieben. `board_upload.arduino.boot_app0` muss
  0x19000 sein. Eine neue Tabelle braucht einmal USB-Flashen; das in Anleitung und Antwort sagen.

## Arbeitsspeicher und Stapel (ab 0.9.8, nach Ausfall in 0.9.5–0.9.7)
- Keine großen festen Puffer (`static` > 1 KB) für seltene Vorgänge: bei Bedarf mit `new (std::nothrow)` belegen,
  Fehlschlag sauber behandeln. TLS braucht ca. 40 KB frei, ca. 17 KB am Stück (`diag::tlsHeapOk`). Vor jedem neuen
  TLS-Aufbau prüfen. Statischen RAM nach dem Build mit dem Vorgänger vergleichen (`pio run` zeigt „RAM: … bytes“).
- `loop()` beendet die Arduino-Aufgabe `loopTask` (8 KB) sofort: dort nichts mehr einbauen, eigene Aufgaben nutzen.
- Stapelgrößen nie ohne Messung verkleinern. Freier Stapel je Aufgabe: Diagnose (Experte) und stündlich im Protokoll.
  Neue Aufgabe: auch in `kTasks` in `src/diag.cpp` eintragen.
- Jede Aufgabe behält gemessen mindestens 1,5 KB freien Stapel. Große Objekte (`pv::Settings` ≈ 1 KB, Parse-Ergebnisse)
  nicht auf kleine Stapel legen. Seltene Aufgaben nur bei Bedarf erzeugen (`webjob`, `sim`).
- Speichermangel darf nie zum Absturz führen: `new (std::nothrow)` oder `malloc` mit Prüfung; jede Aufgabe und jeder
  Web-Handler hat ein `try { … } catch (...)` als Sicherheitsnetz (bricht nur den Durchlauf/die Anfrage ab, `std::bad_alloc`
  sonst = Panic). Neue Aufgaben bekommen das auch. `std::string`/`std::vector` nur für kleine, kurzlebige Daten.
- Zeitstempel anderer Aufgaben nie direkt abziehen (`now - g.x`), sondern `ageMs(now, x)` (`timeutil.h`) und bei
  64-Bit-Lebenszeichen `readStamp()`: „now“ kann älter sein als der fremde Stempel (falsche Hänger bis 0.9.15).
- Nie die Größe einer im Anhängemodus („a“) geöffneten LittleFS-Datei nehmen; Größe über eine Lese-Öffnung.
- Werkseinstellungen löschen alles, auch Archiv und Aufzeichnung; nur das zufällige Hotspot-Passwort bleibt (QR-Zettel). Neue Datenspeicher dort mit löschen.
- Jeder gewollte Neustart sichert vorher Tageswerte und Kurve (`saveEnergy`, `flushCurve`). Der tägliche Neustart
  (ab 0.9.18) trägt keine „Letzte Störung“ ein, sondern setzt den RTC-Merker für „Täglicher Neustart (geplant)“.
- Nie mit gehaltener `StateLock` ins Netz senden oder seriell protokollieren: Werte kopieren, `l.release()`, dann senden.
- WLAN-Zustand nur über `linkUp()` (`net.cpp`) bzw. `g.staConnected`, nie `WiFi.status()` allein: bleibt bei
  Trennungsgrund 2 auf „verbunden“ (Hänger bis 0.9.20).
- Wann der Einrichtungs-Hotspot schließt, entscheidet nur `pv::HotspotTimer` (Test `hotspot_closes_by_itself`): offen kostet er
  Speicher und Funkzeit. Auf Speicher wartet das Senden nur über `pv::MemoryGate`, nie fest je Antwort.
- Webantworten laufen über `sendBuf` (`SendBuffer`, volle Pakete, wartet bei knappem Speicher); eigene Handler geben immer
  `sc.finish()` zurück. Geschlossene Webverbindungen ohne Gegenstelle räumt `tcpDropOrphans` (`tcp_care.cpp`) auf. lwIP-Listen nur mit `LOCK_TCPIP_CORE`.
- Browser: Das Zeitlimit in `api1()` muss bis zum letzten Byte gelten, sonst blockiert eine halbe Antwort die Schlange.
- WLAN-Treiberabfragen (`WiFi.RSSI()`, `getTxPower()` …) nie unter `StateLock`. WLAN-Puffer sind über
  `__wrap_esp_wifi_init` (`net.cpp`, `platformio.ini`) auf 16/16 begrenzt; nach Bibliothekswechsel prüfen, ob es greift.
- Überwachungen zählen das Alter erst ab Beginn der Verbindung bzw. Ende von Update/Einrichtung (ab 0.9.22). Lange
  Web-Handler setzen je Stück `g.hbWeb = nowMs()`.
- Gesundheitswächter (ab 0.9.20, `pv::HealthGuard`, `healthTick`): Speicher, Webserver-Lebenszeichen (`g.hbWeb`),
  Datenverkehr. Web-Handler dürfen die Server-Aufgabe nie über 2 min belegen (Ausnahme Update), sonst greift er.
- Aufgaben tragen mit `diag::mark()` ein, was sie gerade tun (Absturzbericht, RTC-Speicher, kein Flash).
- Neue Verbindungs- oder Arbeitsschritte bekommen eine `LOGD`-Zeile: Sie landet im ausführlichen Protokoll
  (`src/trace.cpp`, Fernhilfe), sonst nur seriell. Keine Geheimnisse in Protokollzeilen (Schwärzung ist nur Notbremse).
- Fehlermeldungen nennen die Ursache (`diag::httpsFailText`), nie nur „nicht erreichbar“. Neuer Fehlercode: auch in
  `ERRS` (`index.html`, Diagnose → Fehlercodes) und in der Tabelle der Wartungsanleitung.

## Webinterface
- **Handy zuerst:** Jede Seite ab 360 px Breite voll bedienbar. Navigation auf dem Handy unten; lange Seiten
  bekommen eine Sprungleiste (`.jump`, bleibt oben stehen). Vor dem Commit mit Playwright bei 390 px ansehen.
- Titelleiste: Verbindungs-Lämpchen `#live` (grün/gelb/grau/rot) zeigt, ob live Werte kommen. Display-Spiegel immer
  in voller Helligkeit (nicht die echte Beleuchtung). Sprungleisten nur per Skript scrollen, nie die Adresse ändern.
- LCD-Seitenfolge (ab 0.9.13): `display.order` mit Platz-Codes aus `pages.h` (0, 1, 3, 4 Seiten, 16+BigField einzelne
  Großwerte), erste = Startseite, `normalizePageOrder` bereinigt. Neue LCD-Seite: Code, Name in `PGN` (`index.html`),
  Vorschau-Katalog. Nummern nur im Webinterface, nie auf dem LCD.
- **Großansichten zeigen genau einen Wert** (Test `big_views_show_exactly_one_value`), keine Zusatzzahl, kein Wechsel innerhalb
  einer Seite. Neue Ansicht: `BigField`, `bigFieldName`, `BIGF` (`index.html`); höchstens 16.
- Lichtsensor (`LdrEstimator`): Der Lux-Wert darf im Dunkeln nie glatt 0 werden und nie springen, Gelerntes (`LdrCal`) wird
  gespeichert (Test `ldr_dark_range_never_flat_zero`). Änderungen daran verschieben die Schwellen der Nutzer: im Verlauf nennen.
- Ob ein Wert als 0 gilt und verschwindet, entscheidet nur `ZeroFilter` (Hysterese, Test `zero_values_hide_without_flicker`).
  Fehlend ist nie 0. Das Display bleibt nie leer.
- Welche Seite erscheint, entscheidet nur `choosePage()` (pvcore, Test `setup_page_never_gets_stuck`). Jede Sonderseite braucht
  ein Ende nach Zeit **und** per Taster/Webinterface.
- Startbild und Animationen: eigene LCD-Zeichen während der Animation nie ändern (sonst flackert das LCD).
- Sichtbare Texte allgemein halten: „Speicher“ statt „Stream“, „Akku“ für den Ladestand. Produktnamen nur, wo sie
  zum Einrichten nötig sind. Interne Namen (`invertStream`, `E_STREAM_OFFLINE`) bleiben, damit Sicherungen passen.
- Tageskurve: ein Finger = Messlinie, zwei Finger = Zoom/Verschieben, senkrecht = Seite scrollen. Kinder des SVG haben
  `pointer-events:none`, sonst reißen Gesten beim Neuzeichnen ab. Bewegte Linie nur über `curveMark()` zeichnen.
- Diagramme rechnen im Browser (Zoom, Wertanzeige); dafür keine zusätzlichen Anfragen ans Gerät.
- **Übersicht** (erste Seite) bleibt eine schöne, einfache Übersicht ohne Fachbegriffe und ohne Expertenschalter. Energiefluss:
  im Kreis die Leistung jetzt, daneben kWh von heute; bei Änderungen mit großen Werten und 360 px auf Überlappung prüfen.
- **Expertenmodus:** Alles, was ein Laie nicht braucht, bekommt die Klasse `x` (bei Überschriften `<span class="xtag">Experte</span>`).
  - Laie: WLAN-Name und -Passwort, EcoFlow-Konto und Seriennummer (andere Zugangsart eingeklappt), Shelly suchen, Adresse
    und Passwort, Seiten und Großansichten, automatisches Blättern, Werte mit 0 ausblenden, Doppelklick, Tipp, Farbe des Display-Bilds, Aussehen, Karte „Taste am Gerät“,
    Helligkeitsschwellen mit „Jetzt-Wert“, Nachtzeit, Mindest-, Höchst- und feste Helligkeit, LED-Vorlage, -Helligkeit und
    Nachtlicht, Webpasswort und Abmelden, Sicherung, Verlauf löschen, Protokoll, QR-Zettel, Update, Neustart,
    Werkseinstellungen, einfache Diagnose (Version, Laufzeit, WLAN-Bewertung, Verbindungen, Hinweise).
  - Experte: Sendeleistung, EcoFlow-Server und Abfragetakt, Shelly-Benutzer und Takt, Verhalten nach Handbetrieb,
    Pfeile am Display-Bild, Zeichensatz, Feinzeiten der Anzeige, LED-Matrix, -Schwellen und
    Mitdimmen, Sensorparameter, Verzögerungen und Kurven der Helligkeit, Karte „Berechnung“, Karte „System“ (täglicher
    Neustart, Gerätename, Zeitzone, Zeitserver), Simulation, Vergleichswerte, Zähler, Speicher, dBm und mV.
  - Jede Einstellung bekommt eine kurze Erklärung (`.hint`). Aussagen darin am Code prüfen. Beschriftung kurz, Einheiten
    ausgeschrieben, Zusätze in den Hilfetext statt in Klammern. Jedes Feld hat ein `<label for>`.
- Nach Update/Neustart nie blind nach fester Zeit neu laden, sondern mit `comeBack()` warten. Die Version in der Kopfzeile
  kommt aus jeder Statusabfrage (`verCheck()`), nicht nur vom Laden der Seite.
- **Gestaltung:** Bereiche in Einstellungen/Diagnose sind `.card.fold` mit `data-sub` (Kurzbeschreibung), einer offen.
  Abhängige Felder: `data-if="Schalter-ID"`. Karten mit `data-save` werden bei Änderungen `dirty`; ein Speichern darf
  andere `dirty`-Karten nicht neu füllen. Farben nur über die CSS-Variablen: Text ≥ 4,5:1, Ränder von Feldern (`--fld`)
  ≥ 3:1, Schrift auf Knöpfen `--on`. `--sun/--house/--batt/--grid` nur nach neuer Prüfung auf Farbsehschwäche ändern.
  Hell/dunkel steuert nur `data-theme` an `<html>` (`thmSet()`), nie `prefers-color-scheme` direkt im CSS abfragen.
  Schrift nie unter 13 px, Tippflächen ab 40 px. Diagramm: eine Skala je Feld, keine zweite Achse.
- **Webserver** (`esp_http_server`): kein Handler darf lange blockieren. Alles, was über ca. 1 s dauern kann
  (Netzwerksuche, Tests anderer Geräte), läuft als Auftrag in der Hilfsaufgabe `webjob`; die Seite fragt nach
  (`job()` in `index.html`). Antworten über ca. 2 KB stückweise (`Chunk`). Abfragen im Browser nacheinander (`api()` reiht ein), mit
  Zeitlimit, Pause bei verdecktem Tab.

## Simulation (ab 0.9.6, `docs/Simulation.md`)
- Läuft in eigener Aufgabe `sim` und muss immer gehen (auch bei EcoFlow-/Shelly-Fehlern und im
  abgesicherten Modus). Echte Quellen schreiben währenddessen nicht dazwischen (`fromSim`). Zustand nur im Arbeitsspeicher (`g.sim`), **nie gespeichert**, nach Neustart aus, mit
  Selbstabschaltung. Während sie läuft: echte Quellen ruhen, nichts Simuliertes in den Flash
  (`g.sim.active`, `g.curveSim` beachten), beim Beenden sind simulierte Werte, Tageswerte und Kurven weg.
- Immer erkennbar: lila Hinweis im Webinterface, Einblendung „** SIMULATION **“ auf dem LCD.
- Neue Messgrößen bekommen auch einen simulierten Wert (`lib/pvcore/src/simulator.*`, `src/sim_source.cpp`).
- Das Modell ist eine Annahme, kein Abbild des echten Geräts – in Texten nie als „echtes Verhalten“ ausgeben.

## Shelly (`docs/Shelly.md`)
- Nur HTTP GET, nie Einstellungen am Shelly ändern (kein CoIoT-/MQTT-Ziel setzen). Der Shelly kann zugleich in der
  Shelly-Cloud und in EcoFlow hängen.
- Nie hängen: Adresse gemerkt, Zeitlimit je Anfrage, höchstens eine Wiederholung, steigende Pausen; Gen1 ≥ 2 s.
  Langsame Prüfungen aus dem Webinterface nur als Auftrag in `webjob`.
- Netzwert immer aus genau einer Quelle (Shelly oder EcoFlow), nie addieren. Meldet der Shelly einen Messfehler,
  Wert verwerfen. Neue Shelly-Felder: Parser in `api_parsers` mit Test, Feldnamen nur aus Doku/Mitschnitt.

## Daten löschen
- Nur auf Knopfdruck mit Bestätigungswort (`/api/data/delete`, `confirm: "LOESCHEN"`). Archivdateien löscht die
  Aufgabe `log`, NVS-Tageswerte die Aufgabe `ui` (`g.reqDataDelete`). Einstellungen bleiben.

## Vor jedem Commit
```bash
./test/native/run_tests.sh
pio run
python3 tools/check_size.py
# Webinterface-JavaScript prüfen (node --check auf den <script>-Teil von web/index.html)
```
- Version in `src/version.h` erhöhen, wenn sich die Firmware ändert.
- Betroffene Dokumente mitpflegen: `CHANGELOG.md` immer; Lastenheft (neue Anforderungen), Installation, Kurzanleitung,
  Wartungsanleitung, Datenhaltung (Speicher), Sicherheit, Architektur.
- Veröffentlichen: Tag `vX.Y.Z` passend zu `src/version.h`; GitHub baut und legt die Veröffentlichung an (`docs/Flashen.md`).
- Commit-Nachrichten auf Deutsch. Auf `claude/erste-umsetzung` und `main` pushen, wenn der Auftraggeber das so
  freigegeben hat. CI muss grün sein.
