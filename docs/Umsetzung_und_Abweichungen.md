# Umsetzung des Lastenhefts: Stand, Abweichungen, offene Punkte

Legende: **umgesetzt** = Code geschrieben und kompiliert · **PC-getestet** = automatische Tests am PC ·
**offen** = braucht echte Hardware/Anlage. **Nichts wurde bisher auf dem ESP32 oder an der Anlage getestet.**

## Wichtige Entscheidungen / Abweichungen

| Thema | Lastenheft | Umsetzung | Grund |
|---|---|---|---|
| EcoFlow-Zugang | App-Login (E-Mail/Passwort) | **Beides**: EcoFlow-Login (Standard) *und* optional die offizielle Open API, im Webinterface wählbar | Wunsch des Auftraggebers: EcoFlow-Login ist sofort nutzbar (kein Antrag). Die Open API bleibt als offizielle Alternative ohne Kontopasswort auf dem Gerät. Kein BLE. |
| Open API Abfrage | – | HTTPS-Abfrage alle 15 s (einstellbar) statt MQTT | einfacher, robuster; 15 s reicht für die Anzeige |
| Pegelwandler | „prüfen“ | **nötig** (BSS138-Modul) | PCF8574 bei 5 V braucht ≥ 3,5 V High; Adapter-Pull-ups legen 5 V an den nicht 5-V-festen ESP32-C3 |
| Verschlüsselte Ablage | SOLL | AES-256-GCM im NVS mit gerätespezifischem Zufallsschlüssel | ehrlich: schützt vor Mitlesen in Sicherung/Protokoll/Standardwerkzeugen, nicht vor gezieltem Chip-Auslesen. Voller Schutz nur mit Flash-Verschlüsselung (eFuses, irreversibel) – dokumentiert, nicht aktiviert |
| Kennzeichnung „alt“ | „als alt kennzeichnen“ | Sanduhr-Zeichen vor dem Wert | passt in 20 Spalten, in der Kurzanleitung erklärt |
| Taster 5 s / 15 s | wie Lastenheft | Ab 5 s Countdown sichtbar; Loslassen zwischen 5 und 15 s öffnet Hotspot, bei 15 s Werkseinstellungen | |
| Lux-Wert | „aktueller Lux-Wert“ | **ca.**-Lux aus LDR-Kennlinie | ein LDR misst keine echten Lux; Schwellen werden relativ eingestellt |
| Neustart als letzte Rettung (S6) | – | nur wenn WLAN da, aber 60 min kein Verbindungsaufbau **und** Heimnetz (Shelly) antwortet nicht; bzw. Aufgabe hängt | reiner Internetausfall löst keinen Neustart aus |
| Fehlstarts (S10) | 3 Fehlstarts → abgesicherter Modus | Zähler im RTC-Speicher (Panic/Watchdog), + Bootloader-Rollback. Ab 0.9.8: Erklärkarte im Webinterface, Absturzbericht (`diag::mark`), Knopf „Normal neu starten“ (`/api/safe/exit`), selbsttätiger Versuch nach 1 h (wachsend bis 24 h) | Stromausfälle zählen nicht als Fehlstart. Ein unbeaufsichtigtes Gerät soll sich nach vorübergehenden Fehlern selbst erholen |
| Arbeitsspeicher (0.9.11) | – | Messung am Gerät mit 0.9.10: frei 11–23 KB, min 4 KB, größter Block 7 KB; größte MQTT-Nachricht 1854 B; Neustart „Netz-Aufgabe hängt“ nach über 1 h. 0.9.11: Arduino-`loopTask` (8 KB) beendet, MQTT-Puffer 8→4 KB, Protobuf-Zwischenspeicher 8→4 KB, Stapel ui 8→7 KB, ecoflow 10→8 KB, httpd 8→7 KB (alle mit gemessenem Rest ≥ 1,5 KB), Protokoll-Ring 100 Zeilen, Puffer des ausführlichen Protokolls 4→2 KB; zusammen ca. 22 KB mehr frei. Hängt eine Aufgabe, nennt die Meldung jetzt den Arbeitsschritt | Ob es nach langer Laufzeit ein Speicherleck gibt, ist noch offen (stündliche Speicherwerte im Protokoll beobachten) |
| WLAN-Verbindung erkennen (0.9.21) | – | **Fehler gefunden (im Code belegt), der zum Hänger nach 21 h passt:** Trennt der Router mit Grund 2 („Anmeldung abgelaufen“), lässt Arduino 3.3 (`STA.cpp`, leerer Zweig `WIFI_REASON_AUTH_EXPIRE`) `WiFi.status()` auf „verbunden“. Die Firmware verband deshalb nie neu: Webinterface tot, E05, Anzeige lief weiter, Rettung erst nach 60 min. Nur die allererste Trennung nach dem Start fing die Bibliothek selbst ab. Jetzt `linkUp()` (Status + Verbindung + IP). Ob es bei jenem Hänger genau dieser Fall war, ist nicht bewiesen; das Protokoll nennt künftig den Grund. Außerdem: Wächter greift auch bei wegen Ausfall geöffnetem Hotspot, WLAN-Treiber-Neustart nach 10 min Ausfall, Neustartgrund „60 min keine Netzverbindung“ statt „auf Anforderung“, geänderte WLAN-Daten gelten sofort. Nicht auf dem Gerät erprobt | Durchsicht auf Wunsch des Auftraggebers |
| Gesundheitswächter (0.9.20) | – | Anlass: nach 21 h Laufzeit hing das Webinterface beim Start der Fernhilfe, Shelly nicht erreichbar (E05) und ein weiterer Fehlercode (gemeldet als „E15“, den es nicht gibt; vermutlich E14), Anzeige lief weiter. **Ursache nicht bewiesen** (Protokoll ging beim Neustart verloren); Vermutung: Speichermangel, bei dem WLAN-Puffer festhängen. Umgesetzt: `pv::HealthGuard` (control.h, 3 Tests), Webserver-Lebenszeichen über `httpd_queue_work`, WLAN-Treiber-Neustart, Bericht als „Letzte Störung“ schon nach 1 min. Der Hilfetext zu E14 versprach vorher einen Neustart, den es nicht gab. Webinterface: Anfragen strikt nacheinander (beim Wechsel auf Diagnose liefen seit 0.9.18 zwei gleichzeitig). Noch nicht auf dem Gerät erprobt | Störungsmeldung des Auftraggebers |
| Täglicher Neustart, Korrektur (0.9.19) | – | Sperre nach dem Start von 2 h auf 5 min verkürzt: Beim Test des Auftraggebers (Update am Abend, Neustart auf 23 Uhr) lief das Gerät noch keine 2 h, der Neustart fiel aus. 5 min genügen, damit er nicht in derselben Minute zweimal auslöst | Rückmeldung des Auftraggebers |
| Täglicher Neustart (0.9.18) | – | Diagnose → System, Stunde 0–23 oder aus (Standard aus, `system.restartHour`). Sichert vorher Tageswerte und Kurve, Neustartgrund über RTC-Merker „Täglicher Neustart (geplant)“, keine „Letzte Störung“. Bewertung: nicht nötig (Speicher ohne Abwärtstrend), nur Absicherung. Dazu: Verlauf-Legende zeigt den Akkustand gestrichelt (war schon so gezeichnet, Rückfrage des Auftraggebers); **Fehler behoben**: „Diagnose → System → Speichern“ ohne vorheriges Öffnen der Einstellungen schickte leere Zeitzone/Zeitserver (dann UTC, keine Uhrzeit) – Felder werden jetzt auch in der Diagnose geladen, leere Werte setzt die Firmware auf Standard | Vorschlag des Auftraggebers |
| Fehlerliste, Shelly-CoIoT (0.9.17) | – | Diagnose → Fehlercodes (Liste `ERRS` in `index.html`); CoIoT-Mithören geprüft und verworfen (Begründung `docs/Shelly.md`) | Fragen/Wunsch des Auftraggebers |
| Fehlerbehebung (0.9.16) | – | **Falsche „Netz-Aufgabe hängt“-Neustarts** (Ursache der Ausfälle nach über 1 h Laufzeit seit 0.9.x): Die Überwachung nahm „jetzt“ am Anfang ihres Durchlaufs; trug die Netz-Aufgabe danach ihr Lebenszeichen ein, ergab „jetzt − Lebenszeichen“ ohne Vorzeichen einen riesigen Wert → Neustart („wartet, seit 0 s“). Jetzt `pv::ageMs` (nie negativ), frische Zeit, 64-Bit-Werte doppelt gelesen. Gleiches Muster bei E01/E02-Prüfung, Simulations-Selbstabschaltung, Datenalter in Webinterface/Protokoll behoben. **Zeitzone beim Start** (vorher nur beim Speichern): bis zum NTP-Abgleich lief die Uhr nach jedem Neustart 1 h falsch (Protokoll, Tageskurve). **Fernhilfe-Protokoll**: `size()` einer im Anhängemodus geöffneten Datei lieferte Unsinn (762471795 B) → Aufzeichnung endete sofort; jetzt Größe über Lese-Öffnung. **EcoFlow**: frische Verbindung (z. B. nach der Simulation) wurde wegen alter Datenzeit sofort neu angemeldet | Gefunden in Protokollen des Auftraggebers (0.9.13/0.9.14) |
| Anmeldung (0.9.15) | Sitzung 12 h, nach Geräte-Neustart neu anmelden | zusätzlich „Angemeldet bleiben“ 30 Tage (Cookie `pvr`, Hash im NVS, höchstens 4 Geräte), „Überall abmelden“, Formular für Passwort-Manager | Wunsch des Auftraggebers; Restrisiko in `docs/Sicherheit.md` |
| Webinterface (0.9.14) | – | Tageskurve zoombar/verschiebbar mit Wertanzeige (nur Browser, keine Last am Gerät); Netz-Kachel farbig mit Richtung; „Speicher“ statt „Stream“ in allen sichtbaren Texten (Einstellungsnamen wie `invertStream` bleiben wegen der Sicherungen); Fernhilfe-Protokoll löschbar, Grenzmeldung mit Dateigröße; „Letzte Störung“ mit Datum und Version | Wünsche des Auftraggebers nach Test 0.9.13 |
| Seitenfolge (0.9.13) | Seiten einzeln zuschaltbar, feste Reihenfolge, „Standardseite“ immer an | freie Folge (Platz-Codes 0–4 und 16+Wert, `display.order`), erste = Startseite (frei wählbar, nie der Tipp), jeder Großwert als eigene Seite, Großwerte ohne Aussage werden übersprungen (außer Startseite), alte `pagesMask` wird übernommen | Wunsch des Auftraggebers; „Standardseite immer an“ war unlogisch |
| Live-Bild-Beschriftung, Abmelden (0.9.13) | – | Live-Bild nennt Nummer und Namen der Seite (`lcd.slot/pos/page/big` im Status); Abmelden mit Rückfrage; Verlauf kennzeichnet die simulierte Kurve | Wunsch des Auftraggebers |
| Display-Spiegel (0.9.12) | – | Farbe wählbar (Einstellung `display.lcdColor`, in der Sicherung) | Fehler in 0.9.11: Hintergrund wurde nicht gemalt, dunkle Fugen zwischen den Zeichen |
| Webinterface (0.9.11) | – | Display-Spiegel immer volle Helligkeit; Verbindungs-Lämpchen in der Titelleiste; Blättern von Hand pausiert 30 s–15 min oder hält an, „Weiter blättern“ in der Übersicht; Sprungleiste der Einstellungen ohne Adresswechsel; Einstellungen neu geordnet (Anzeige → Helligkeit → Status-LED) mit mehr Hilfetexten | Fehler: nach Blättern von Hand blätterte das Display nicht mehr selbst |
| Absturz-Ursache (0.9.10) | – | Absturzbericht von 0.9.8 am Gerät: nach 121 s, freier Speicher min 6 KB, größter Block min 2 KB, gerade `/api/status` in Arbeit. Bis 0.9.8 baute die Statusabfrage ihre Antwort (ca. 5 KB) als `std::string`; ohne Speicher wirft das `std::bad_alloc` → Panic. 0.9.9 sendet stückweise; 0.9.10 fängt Speichermangel in jeder Aufgabe und jedem Web-Handler ab (Anfrage bzw. Durchlauf scheitert, Gerät läuft weiter), Webserver 4 statt 6 Verbindungen (je bis 5,7 KB Sendepuffer), LCD-Spiegel als Hex-Text (ca. 2 KB weniger je Abfrage) | Langsames Webinterface und Hänger der Anzeige in 0.9.8: Statusabfrage hielt beim Senden die Zustandssperre (behoben in 0.9.9) |
| Speicher nach Messung (0.9.9) | – | Messung am Gerät mit 0.9.8: ui-Stapel nur 0,7 KB frei, Shelly 1,4 KB, freier Speicher min 12 KB (Block 8,7 KB) bei stehender MQTT-Verbindung. 0.9.9: ui 8 KB (+ Einstellungskopie aus dem Stapel), Shelly 7 KB, `webjob` nur bei Bedarf (−6 KB im Leerlauf), große JSON-Antworten stückweise, Statusabfrage sendet ohne Zustandssperre, 17-KB-TLS-Reserve, größte MQTT-Nachricht wird gemessen (danach ggf. 8-KB-Puffer verkleinern) | Ein Stapelüberlauf der Anzeige-Aufgabe ist eine mögliche Ursache der E10-Abstürze; **nicht am Gerät bestätigt** |
| Ausführliches Protokoll (0.9.9) | Protokoll als Datei | zusätzlich auf Knopfdruck 5/15/30 min alles (Debug), Datei im Datenbereich, gebündelt geschrieben, eigene Flash-Grenzen | Fernhilfe ohne USB-Kabel |
| Simulation (0.9.9) | – | eigene Aufgabe `sim`, geht auch bei EcoFlow-/Shelly-Fehlern und im abgesicherten Modus | Bis 0.9.8 blockiert durch hängenden TLS-Aufbau bzw. aus im abgesicherten Modus |
| Protokollzeit | – | Zeitzone wird sofort beim Start gesetzt | vorher 1 h Sprung im Protokoll nach USB-/Absturz-Neustart |
| EcoFlow-Fehlertexte | „nicht erreichbar“ | Ab 0.9.8 mit Ursache (DNS, keine Verbindung, Zertifikat, Speicher, Zeitüberschreitung, HTTP-Code) | Fernhilfe ohne Rätselraten |
| Arbeitsspeicher (0.9.8) | – | 0.9.5–0.9.7 hatten ca. 7,5 KB mehr feste Puffer und ca. 10 KB mehr Aufgabenstapel als 0.9.4; Verdacht: TLS-Aufbau scheitert an Speicher („EcoFlow-Server nicht erreichbar“), Abstürze (E10). 0.9.8: feste Puffer bei Bedarf (−23,5 KB statisch, jetzt 77,9 KB statt 101,5 KB, 0.9.4: 94,0 KB), Netz-Stapel 8 KB, Speicherprüfung vor TLS, Shelly pausiert während TLS-Aufbau | **Ursache nicht am Gerät bestätigt** – Absturzbericht und Diagnose zeigen es nach dem Update |
| Sicherung | ohne Passwörter | zusätzlich ohne E-Mail; WLAN wird beim Wiederherstellen nie geändert | Aussperren vermeiden |
| BOOT-Taste | – | dient nach dem Start als Ersatz-Taster | Bedienung auch bei defektem Taster |
| Nebengerät (echter Mitschnitt) | – | SN eines Nebengeräts: eigener Akkustand (242) statt System-0 %, Systemwerte als „--“, Vollbildhinweis E12 | Nebengeräte senden Systemwerte als 0,0 – sonst stünde „0 W“ da |
| Verbund mehrerer Streams | – | Hauptgerät im Verbund: „Stream ans Haus“ aus 992 (Summe) statt 616 (nur eigenes Gerät) | Vorzeichen von 992 am Verbund noch zu bestätigen |
| BMS-Herzschlag 32/50 | – | eigener Wert, nur letzter Ersatz für den Akkustand | weicht um ~1 % von 242 ab (echter Mitschnitt) |
| Tipp-Seite | Hinweis bei viel Sonne | Ist die Tipp-Seite eingeschaltet und das Weiterblättern aus (0 s), erscheint der Tipp bei Überschuss von selbst im 10-s-Wechsel mit der Standardseite | sonst sähe ihn niemand, der nicht auf die Taste drückt |
| Demo-Build ohne WLAN | – | Simulation startet bei jedem Einschalten; Hotspot-Daten in der ersten Minute (oder nach 5 s Halten), danach simulierte Werte | Phase 1 ohne WLAN-Einrichtung testbar |
| Rückfall-Test | „defektes Update einspielen“ | eigener Build `esp32c3_absturztest` (stürzt 10 s nach dem Start ab), nur per Webinterface | Abnahmetest T7 reproduzierbar |
| Speicheraufteilung (0.9.4) | – | Datenbereich `log` 256 KB (LittleFS), Firmware-Plätze je 1,81 MB, kein `coredump` | Archiv braucht Dateisystem mit Verschleißausgleich; Absturzabbild wurde nie ausgewertet. Einmal USB-Flash nötig |
| Datenarchiv (Version 2 aus §10) | Tageskurve, 7/30 Tage, CSV | zusätzlich Tage über Jahre, Monate, Jahre, Akku geladen/geliefert, Spitzen, Autarkie, Kurve 7–60 Tage | Wunsch des Auftraggebers; alles mit der vorhandenen Hardware |
| Flash-Langlebigkeit (S8, S14–S16) | „Flash schonen“ | Lebensdauer-Rechnung, Schreibbremse (NVS 30/h, Archiv 12/h), Startzähler erst nach 60 s, Größenprüfung in der CI | Ziel > 10 Jahre Dauerbetrieb, siehe Datenhaltung.md |
| Webserver (0.9.5) | – | `esp_http_server` (ESP-IDF) statt Arduino-`WebServer`; 6 Verbindungen, Keep-Alive, älteste wird geschlossen; langsame Aufträge in Hilfsaufgabe | Arduino-`WebServer` bedient nur eine Verbindung; eine stille Vorab-Verbindung des Browsers blockierte alle anderen bis 5 s; Shelly-Suche blockierte bis 6 s – Ursache der langen Wartezeiten |
| Expertenmodus (0.9.5) | – | Schalter auf Einstellungen/Diagnose, gilt je Browser; Laien sehen nur Grundeinstellungen; LED-Vorlagen statt Matrix | Wunsch des Auftraggebers; Übersicht bleibt einfach |
| Handy-Ansicht (0.9.5) | „fürs Handy gebaut“ | Navigation unten, Sprungleiste bleibt oben stehen, Knopf „nach oben“ | Wunsch: nicht ständig hochscrollen |
| Display-Spiegel blättern (0.9.5) | – | Pfeile/Wischen → Seite am Gerät wechselt live; optional mit Aufwecken und Vorschau ausgeschalteter Seiten | Wunsch des Auftraggebers |
| Lichtsensor im Dunkeln (0.9.5) | „aktueller Lux-Wert“ | zweite Messung mit internem Pull-Widerstand (ca. 45 kΩ) parallel zum LDR, selbstkalibrierend, automatisch abgeschaltet, wenn wirkungslos; 16-fach gemittelt | ADC des C3 sättigt bei ca. 2,9 V → unter ~1 Lux war nichts unterscheidbar; Hardware bleibt unverändert |
| Sicherheit (0.9.5) | – | Host-Prüfung (DNS-Rebinding), steigende Login-Sperre bis 15 min, zusätzliche Kopfzeilen, Begrenzung aller Werte beim Einspielen | Prüfung durch den Entwickler, siehe docs/Sicherheit.md |
| Sicherung (0.9.5) | ohne Passwörter | Rundlauftest über alle Einstellungen; Einspielen auch im Einrichtungsassistenten; zusätzlich Archivsicherung (mit Prüfsummen) | Prüfauftrag „Geht die Sicherung?“ |
| Schreibbremse (0.9.5) | – | zusätzlich Tagesgrenze (NVS 200, Archiv 100); Archiv hält 24 KB Reserve, räumt ab 60/75 % auf | 10 Jahre auch im schlimmsten Fall; Speicher nie voll |
| Simulation (0.9.6) | Demo-Modus | Demo-Modus ersetzt: Rechenmodell mit Wolken, Jahreszeit, Geräten, Akku und 11 Szenarien; nur im Arbeitsspeicher, nie gespeichert, nach Neustart aus, Selbstabschaltung; echte Quellen ruhen; simulierte Tageswerte/Kurve getrennt und beim Beenden verworfen; Einstellung `system.demo` entfällt (alte Sicherungen werden ohne Fehler eingespielt) | Wunsch: „freies Spiel“, ohne echte Daten zu verfälschen |
| Daten löschen (0.9.6) | – | Tageskurven, Archiv (Tage/Monate/Jahre), heutige Werte + 31 Tage oder alles; Bestätigung durch Eintippen | Wunsch des Auftraggebers; vorher nur über Werkseinstellungen möglich |
| Shelly (0.9.7) | 3EM lokal, 2–5 s | zusätzlich Shelly EM (Gen1) und Einzelkanal-Geräte (EM1); alle Messwerte je Phase, Zählerstände, Phasenauswahl; Adresse gemerkt, 1 Wiederholung bei Abbruch, Gen1 ≥ 2 s; Messfehler des Shelly → Wert verworfen; Plausibilitätswarnung Shelly/EcoFlow; Passwortfeld auch ohne Expertenmodus | Prüfauftrag „Shelly hängt ab und zu“, Vergleich mit Home Assistant/ioBroker (docs/Shelly.md). Kein CoIoT/MQTT-Push, weil das Einstellungen am Shelly ändern würde |
| Nachtlicht im Taster (0.9.6) | – | LED glimmt bei dunklem Display mit 3 % (einstellbar, 0 = früheres Verhalten „aus“), optional Muster schwach | Taster im Dunkeln finden |
| `boot_app0`-Adresse | – | `board_upload.arduino.boot_app0 = 0x19000` | PlatformIO schrieb sie sonst an 0xE000 mitten in den NVS-Bereich |
| Weiße Status-LED (GPIO0) | – | nachgerüstete LED mit Zuordnungs-Matrix: 15 Bedingungen × 10 Muster (an, schwach, Blinken langsam/schnell, Blitz, Doppelblitz, Pulsieren langsam/schnell, Herzschlag) mit Vorrang; Schwellen einstellbar; dimmt mit der Beleuchtung, bei Dunkelheit aus; Muster per Tipp testbar | Wunsch des Auftraggebers |
| Einstellbarkeit | – | im Webinterface zusätzlich einstellbar: Ein-/Ausschaltschwelle des Lichtsensors getrennt (Hysterese) mit eigenen Wartezeiten, „Jetzt-Wert übernehmen“, Aufweckdauer/-helligkeit, Glättung, Regelgeschwindigkeit, Sensor-Kennlinie; Meldungs-/Tipp-/Rückkehrzeiten der Seiten; LED-Schwellen; Abfrageintervalle Shelly und Open API | Wunsch des Auftraggebers („so viel wie möglich einstellbar“); Grenzen werden beim Speichern geprüft |
| Großanzeige | ein Wert | 13 Werte wählbar (u. a. Uhrzeit, Überschuss, Tageswerte, Autarkie), mehrere im Wechsel, Unwichtiges wird übersprungen; Zusatzinfos und Akkubalken rechts neben den Ziffern | Wunsch des Auftraggebers |
| Webinterface | – | überarbeitet: Energiefluss-Grafik, Live-Bild des LCD („Display am Gerät“, auch für Fernhilfe), Sprungmarken in den Einstellungen | |
| Version 2 (Tageskurve) | später | Summen 7/30 Tage + CSV schon da; **Tageskurve fehlt** noch | |

## Anforderungen

| ID / Kapitel | Stand |
|---|---|
| 4.1 Login, MQTT-TLS, Protobuf, XOR, Teilmengen zusammenführen, Zeitstempel je Wert | umgesetzt, Parser PC-getestet (re-enkodierte Referenzdaten, Fuzzing), **offen: echtes Gerät** |
| 4.1 nur `get` senden | umgesetzt, PC-getestet (Anforderung enthält keine Nutzdaten) |
| 4.1 austauschbares Modul | umgesetzt (`EcoflowSource`: App, Open API, Simulation) |
| 4.2 Shelly lokal, Gen-Erkennung, Basic/Digest, mDNS-Suche, manuelle IP | umgesetzt, Parser/Digest PC-getestet, **offen: echter Shelly** |
| 4.3 Vorzeichen, Netzquelle auto/Shelly/EcoFlow, Hausverbrauch, Glättung, Plausibilität | umgesetzt, PC-getestet |
| 5.1–5.3 Seiten, Umlaute (A00/A02), nur Änderungen schreiben, Neu-Init, rechtsbündig, kW | umgesetzt, Seitenaufbau PC-getestet, **offen: echtes LCD** |
| 5.4 alt (90 s / 15 s), „-- seit hh:mm“ (5 min / 60 s), Meldungen | umgesetzt, PC-getestet |
| 6 Helligkeit, Hysterese, Dunkelabschaltung mit Wartezeit, Sensorausfall, Nachtzeit | umgesetzt, PC-getestet, **offen: Schaltung** |
| 6 Taster kurz / 5 s / 15 s | umgesetzt, PC-getestet |
| 7.1 Einrichtung mit Hotspot, Captive Portal, WLAN-Liste, Webpasswort, EcoFlow-Test, Shelly, Anzeige | umgesetzt, Oberfläche im Browser gegen Attrappe geprüft, **offen: am Gerät** |
| 7.2 Übersicht, Einstellungen, Diagnose, Update, Sichern/Wiederherstellen | umgesetzt |
| 7.3 endlos neu verbinden, Hotspot nach 5 min, schließen bei Rückkehr | umgesetzt |
| S1 30 Tage Dauerlauf | **offen** (Phase 5). Vorkehrungen: keine dynamischen Strings in Dauerschleifen wo vermeidbar, Speicher-Minimum in Diagnose/Protokoll stündlich |
| S2 selbst wieder betriebsbereit | umgesetzt (Backoff, Hotspot, Stufen) – **offen: Abnahmetest** |
| S3 Watchdog, nichts blockiert | getrennte Aufgaben; UI hat Hardware-Watchdog 30 s |
| S4 Backoff, 3 Login-Versuche | umgesetzt, PC-getestet |
| S5 60 s / 3 min / 10 min | umgesetzt, PC-getestet |
| S6 Neustart max. 1×/h, nie wegen Akku offline | umgesetzt, PC-getestet |
| S7 Client-ID speichern | umgesetzt |
| S8 Flash schonen | nur bei Änderung schreiben, Tageswerte alle 15 min |
| S9 Stromausfall beim Speichern | NVS schreibt atomar je Schlüssel – **offen: Abnahmetest** |
| S10 zwei Firmware-Plätze, Rückfall, abgesicherter Modus | umgesetzt (Bootloader mit Rollback im Core aktiv), Erklärung/Absturzbericht/Knopf ab 0.9.8 – **offen: Test mit defektem Update** |
| S19 Speicherreserve für TLS | umgesetzt 0.9.8 (`diag::tlsHeapOk`, Puffer bei Bedarf) – **offen: am Gerät messen (Diagnose → Freier Arbeitsspeicher, Stapel frei)** |
| S20 Fehlermeldungen mit Ursache | umgesetzt 0.9.8 (`diag::httpsFailText`) – **offen: am Gerät** |
| S11 TLS mit Zertifikatsbündel | umgesetzt (eingebautes Mozilla-Bündel), nie `setInsecure` |
| S12 NTP + Sommerzeit, kein 49-Tage-Überlauf | umgesetzt (64-Bit-Zeitbasis `esp_timer`) |
| S13 kaputte Daten verwerfen | umgesetzt, Fuzz-getestet (20 000 Zufallsnachrichten, ASan/UBSan) |
| 9 Datenschutz, Zustimmung | Zustimmungs-Haken beim App-Login Pflicht; nichts Geheimes in Protokoll/Sicherung (PC-getestet für Sicherung) |
| 10 Tageswerte, 15 min sichern, Mitternacht, Lücken, saldiert | umgesetzt, PC-getestet |

## Offene Punkte für Phase 0 (bitte am echten Gerät)

1. `ecoflow_probe.py` mit Open API **und** App-Zugang laufen lassen, mit der App vergleichen.
2. Vorzeichen `powGetBpCms`, `gridConnectionPower`, `powGetSysGrid` bestätigen.
3. Mit `--capture` echte, anonymisierte Nachrichten speichern und als Testdaten einchecken
   (ersetzen die re-enkodierte Testnachricht `test/native/fixtures/stream_fixture.h`).
4. Prüfen, ob die App und Home Assistant parallel ungestört laufen (eigene Client-ID → ja erwartet).
5. Prüfen, ob die `latestQuotas`-Anforderung beantwortet wird (sonst reicht der periodische Upload alle ~2 s ebenfalls).
