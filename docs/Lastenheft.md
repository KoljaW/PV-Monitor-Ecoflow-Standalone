# Lastenheft PV Monitor

> Fassung des Auftraggebers, fortgeschrieben (zuletzt Dezember 2026: Hardware eingefroren, 10 Jahre Lebensdauer, Datenarchiv, Expertenmodus, Webserver, Sicherheit). Abweichungen und Umsetzungsstand: [Umsetzung_und_Abweichungen.md](Umsetzung_und_Abweichungen.md).
> Ergänzende Vorgabe: **kein BLE, Daten über die Cloud.** Das Lastenheft ist Richtung, nicht in Stein gemeißelt.

## 1. Ziel und Prioritäten

Der PV Monitor ist ein kleines, eigenständiges Gerät, das die Werte einer EcoFlow Stream Ultra auf einem 4x20-LCD zeigt. Er braucht keine Smart-Home-Zentrale und keinen eigenen Server. Er soll auch von älteren Menschen ohne Technikkenntnisse benutzt werden können: einstecken und ablesen + optional Werte auf einem Dashboard in jedem Browser im Heimnetzwerk einsehen.

Bei Zielkonflikten gilt diese Reihenfolge:

1. Sicherheit der Integration (Benutzerdaten, API, Logins usw.)
2. Stabilität
3. Richtige und ehrliche Werte (nie Altes als aktuell zeigen)
4. Einfache Bedienung
5. Funktionsumfang

## 2. Einsatz und Rahmenbedingungen

- Einsatzort ist ein fremder Haushalt mit WLAN (nur 2,4 GHz nutzbar), einer EcoFlow Stream Ultra mit aktuell noch 3 PV-Modulen und später 4 und einem vorhandenen Shelly 3EM am Netzanschlusspunkt, der über die Shelly Cloud angebunden ist und ebenfalls in EcoFlow integriert ist.
- Entwickelt und getestet wird beim Auftraggeber, der selbst eine EcoFlow-Anlage hat und einen Shelly 3EM, aber nicht am Netzanschlusspunkt und nicht in der Cloud und nicht in EcoFlow integriert. Zu Testzwecken kann dieser aber sicherlich benutzt werden.
- Der Auftraggeber richtet das Gerät ein. Die Nutzerin oder der Nutzer muss im Alltag nichts bedienen und nur nach Bedarf auf das Webinterface mit Dashboard schauen für weitere Daten oder evtl. Verläufe.
- Der Monitor liest nur. Er schaltet und verstellt nichts, weder an EcoFlow noch am Shelly.

## 3. Hardware

| Bauteil | Anforderung | Kommentar |
|---|---|---|
| Mikrocontroller | ESP32-C3 Super Mini | |
| Display | 2004-LCD (HD44780) mit I²C-Adapter (PCF8574) und Hintergrundbeleuchtung | |
| Pegelwandler | Zwischen 3,3-V-I²C des ESP32 und 5-V-LCD | Muss geprüft werden, ob notwendig. |
| Dimmschaltung | Beleuchtung per PWM über Transistor am LED-Jumper des I²C-Adapters; der Adapter allein kann nur ein/aus | |
| Lichtsensor | KY-018 LDR | |
| Taster | Ein gut erreichbarer Taster | Multifunktional; umgesetzt als **beleuchteter Taster** (die weiße Status-LED sitzt im Taster) |
| Netzteil | Geprüftes USB-Netzteil (CE), 5 V, mindestens 1 A, gutes Kabel | |
| Gehäuse | Standfuß oder Wandmontage, Zugentlastung, Sensorfenster ohne Streulicht vom Display | |
| Status-LED | Weiße LED **im Taster**, per PWM über NPN-Transistor an GPIO0 | nachgerüstet, umgesetzt; ab 0.9.6 **Nachtlicht**: bei dunklem Display glimmt sie schwach (einstellbar, 0 = aus), damit man den Taster im Dunkeln findet |

**Stand Dezember 2026: Die Hardware ist fertig aufgebaut und wird nicht mehr geändert (MUSS).** Alle weiteren Funktionen werden nur per Software umgesetzt, mit dem eingebauten Flash von 4 MB. Pinbelegung: `src/pins.h`, Schaltplan: [Schaltplan.md](Schaltplan.md). Ideen für einen späteren Neubau sammelt [Hardware_Rev2_Ideen.md](Hardware_Rev2_Ideen.md): ESP32-S3 mit mehr Speicher, passiver Summer, Streifen mit 8 adressierbaren LEDs, zweiter beleuchteter Taster, besserer Lichtsensor, Uhrbaustein. Sie sind nicht geplant.

## 4. Datenquellen

### 4.1 EcoFlow über den App-Zugang

- Login mit E-Mail und Passwort gegen api-e.ecoflow.com, danach MQTT-Zugangsdaten abrufen (MQTT über TLS).
- Daten vom Topic /app/device/property/{SN}, kodiert als Protobuf, teils XOR-verschleiert.
- Nachrichten können nur Teilmengen enthalten. Werte zusammenführen und je Wert den Zeitstempel merken.
- Einzige erlaubte Sendung an EcoFlow ist die Datenanforderung (get). Nie Stellbefehle.
- Der Zugang ist inoffiziell und kann sich ändern. Die Datenquelle ist deshalb ein austauschbares Modul, damit später die offizielle Entwickler-API eingesetzt werden kann.

Erwartete Felder der Stream Ultra, am echten Gerät samt Vorzeichen zu prüfen:

| Anzeige | Feld |
|---|---|
| Akkustand | cmsBattSoc |
| Akkuleistung und Richtung | powGetBpCms, cmsChgDsgState |
| Sonne gesamt | powGetPvSum (einzelne Eingänge powGetPv1 bis powGetPv4) |
| Netz | powGetSysGrid |
| Hausverbrauch | powGetSysLoad |
| Anschluss der Stream ans Hausnetz | gridConnectionPower |

Bei mehreren verbundenen Stream-Geräten die Systemwerte des Hauptgeräts verwenden.

### 4.2 Shelly 3EM lokal (SOLL)

- Direkte Abfrage im Heimnetz, alle 2 bis 5 Sekunden mit kurzem Timeout. Funktioniert auch ohne Internet.
- Generation automatisch über /shelly erkennen: Gen1 /status (total_power), Gen2 und neuer /rpc/EM.GetStatus?id=0 (total_act_power), ab 0.9.7 auch Einzelkanal-Geräte (EM1: Pro EM, EM Gen3, Pro 3EM einphasig) und Shelly EM der 1. Generation.
- Nur lesen (MUSS): ausschließlich HTTP GET, nie Einstellungen am Shelly ändern – darum kein CoIoT/MQTT-Push. Der Shelly darf zugleich in der Shelly-Cloud und in EcoFlow eingebunden sein.
- Nie hängen (MUSS): Adresse einmal auflösen, Zeitlimits für jede Anfrage, eine Wiederholung bei Abbruch, steigende Pausen; Gen1 höchstens alle 2 s. Webserver und Anzeige laufen unabhängig weiter.
- Alle Messwerte anzeigen (SOLL, ab 0.9.7, Expertenmodus): je Phase Leistung, Spannung, Strom, Leistungsfaktor, Frequenz, Zählerstände; Phasen/Kanäle für die Summe abwählbar. Meldet der Shelly einen Messfehler, wird der Wert nicht genommen.
- Ist der Shelly auch in EcoFlow eingebunden: nie doppelt zählen, Netzwert aus genau einer Quelle; Plausibilitätswarnung bei entgegengesetzter Richtung (SOLL). Einzelheiten: [Shelly.md](Shelly.md).
- Passwortschutz des Shelly unterstützen (Gen1 Basic, ab Gen2 Digest).
- Suche per mDNS, alternativ IP von Hand. Im Router eine feste IP vergeben.
- Bei der Installation prüfen: Misst der Shelly wirklich am Hausanschluss, und stimmt die Richtung?

### 4.3 Auswahl und Berechnung

- Einheitliche Vorzeichen intern: Netz positiv = Bezug, Stream positiv = liefert ins Haus.
- Netzwert: Einstellung „Automatisch“ (Shelly, sonst EcoFlow), „nur Shelly“ oder „nur EcoFlow“.
- Hausverbrauch: EcoFlow-Wert, wenn er sich im Test als richtig erweist. Sonst Netz (Shelly) + Leistung der Stream am Hausnetzanschluss.
- Verbraucher an den Steckdosen der Stream und weitere PV-Anlagen getrennt betrachten, sonst stimmt die Rechnung nicht.
- Messwerte aus zwei Quellen sind zeitlich versetzt. Leicht glätten; unplausible Werte (z. B. negativer Hausverbrauch) nicht anzeigen.
- Ohne Shelly muss alles Übrige voll funktionieren. Ohne EcoFlow zeigt das Gerät weiter den Netzwert des Shelly.

## 5. Anzeige

**Anmeldung (ab 0.9.15):** „Angemeldet bleiben (30 Tage)“ als freiwilliges Häkchen (KANN): fester Ablauf, kein
gespeichertes Passwort, jederzeit „Überall abmelden“. Anmeldung als normales Formular, damit der Passwort-Manager des
Browsers das Passwort speichern kann.

**Fehlerliste (ab 0.9.17):** Die Diagnose-Seite zeigt alle Fehlercodes mit Bedeutung und „Was tun“, aktive oben (SOLL).

**Begriffe (ab 0.9.14):** In Anzeige und Webinterface allgemeine Wörter statt Produktnamen: „Speicher“ für das
Speichersystem (heute EcoFlow Stream), „Akku“ für seinen Ladestand. Produktnamen nur dort, wo sie zum Einrichten
nötig sind (z. B. Seriennummer in der EcoFlow-App). So passen spätere Geräte anderer Hersteller ohne neue Texte.

**Webinterface (ab 0.9.14):** Die Netz-Kachel der Übersicht zeigt farbig, ob eingespeist („↑ ins Netz“, grün) oder
bezogen wird („↓ aus dem Netz“, orange), ohne das Layout zu verschieben (SOLL). Die Tageskurve im Verlauf lässt sich
zoomen (Knöpfe, zwei Finger, Strg + Mausrad), verschieben und antippen (Werte zur Uhrzeit); das rechnet nur der
Browser (KANN).

### 5.1 Hauptwerte (MUSS; bis 0.9.12 „Standardseite“)

```
Sonne:        642 W
Haus:         310 W
Akku:   87 %   lädt
Netzbezug:      0 W
```

Worte statt Vorzeichen: „Netzbezug“ oder „Einspeisung“, „lädt“ oder „liefert“. Werksseitig bleibt diese eine Seite stehen, ohne Durchblättern.

**Seitenfolge (MUSS, ab 0.9.13):** Welche Seiten erscheinen und in welcher Reihenfolge, legt die Person im Webinterface fest (Liste mit Ziehen am Griff und Pfeilen, auch auf dem Handy). Jeder Wert der Großanzeige ist auch als eigene Seite wählbar. Die erste Seite ist die **Startseite** (frei wählbar, nicht der Tipp); dorthin kehrt das Display ohne Durchblättern zurück. Die Seiten sind im Webinterface nummeriert, auf dem LCD nicht. Das Live-Bild nennt Nummer und Namen der gezeigten Seite. Alte Einstellungen (angehakte Seiten) werden übernommen.

### 5.2 Weitere Seiten, einzeln zuschaltbar

| Seite | Inhalt | Prio |
|---|---|---|
| Heute | Sonnenertrag, Verbrauch, Bezug, Einspeisung in kWh | SOLL |
| Großanzeige | Ein Wert in großen Ziffern aus Sonderzeichen | SOLL |
| Tipp | Bei längerem Überschuss „Viel Sonne: jetzt waschen lohnt“, Schwelle einstellbar | SOLL |
| Info | Uhrzeit, IP-Adresse, WLAN-Stärke, Version, Fehlercode | MUSS |

### 5.3 Darstellung

- Nur geänderte Zeichen neu schreiben, kein Flackern.
- Umlaute korrekt: je nach Zeichensatz des LCD fehlen Ä, Ö, Ü. Es gibt nur 8 eigene Zeichen, deshalb je Seite planen und nur beim Seitenwechsel neu laden.
- LCD regelmäßig neu initialisieren, damit Zeichensalat durch Störungen von selbst verschwindet.
- Zahlen rechtsbündig, ab 1000 W als kW.

### 5.4 Alte Werte und Fehler (MUSS)

- EcoFlow-Wert älter als 90 Sekunden: als alt kennzeichnen. Älter als 5 Minuten: -- anzeigen mit Uhrzeit des letzten Empfangs. Beim Shelly gilt 15 bzw. 60 Sekunden.
- Meldungen in Alltagssprache, mit dem nächsten Schritt:

| Fall | Meldung |
|---|---|
| WLAN fehlt | Kein WLAN, bitte Router prüfen |
| Internet oder EcoFlow nicht erreichbar | Keine Verbindung, ich versuche es weiter |
| Login abgelehnt | EcoFlow-Passwort prüfen |
| Stream offline | Akku meldet sich nicht |
| Shelly fehlt | Kleiner Hinweis, Rest läuft weiter |

## 6. Helligkeit und Taster

- Helligkeit folgt dem Lichtsensor, mit Mindest- und Höchstwert, sanften Übergängen und Hysterese gegen Pendeln (MUSS).
- Bei völliger Dunkelheit Beleuchtung und Anzeige aus; erst nach einer Wartezeit, damit ein kurzer Schatten nichts auslöst (MUSS).
- Schwellwerte im Webinterface einstellbar, mit Anzeige des aktuellen Lux-Werts (MUSS).
- Fällt der Sensor aus: feste mittlere Helligkeit (MUSS). Zusätzlich optionale Nachtzeit nach Uhr (KANN).
- Auch bei Abendlicht (unter ca. 3 Lux) müssen sich „dämmrig“ und „dunkel“ unterscheiden lassen (MUSS, ab 0.9.5). Mit der vorhandenen Hardware wird dazu der eingebaute Pull-Widerstand des ESP32 als zweiter Messbereich genutzt („Dunkelbereich erweitern“). Er misst sich selbst nach und schaltet sich ab, wenn er nicht wirkt.
- Jede Feineinstellung des Sensors hat im Webinterface eine verständliche Erklärung (MUSS).

| Tastendruck | Wirkung |
|---|---|
| Kurz | Anzeige für 30 Sekunden aufwecken; wenn hell, nächste Seite |
| 5 Sekunden | IP-Adresse zeigen und Einrichtungs-Hotspot öffnen |
| 15 Sekunden | Werkseinstellungen, mit sichtbarem Countdown; Loslassen bricht ab |

## 7. Einrichtung und Webinterface

### 7.1 Ablauf (MUSS)

1. Einstecken. Das Gerät öffnet den Hotspot „PV-Monitor-XXXX“; Name und Passwort stehen auf dem LCD.
2. Die Einrichtungsseite öffnet sich selbst (Captive Portal). WLAN aus einer Liste mit Signalstärke wählen.
3. Das LCD zeigt pvmonitor.local und die IP-Adresse.
4. Webpasswort vergeben.
5. EcoFlow: E-Mail, Passwort, Seriennummer. Knopf „Verbindung testen“ zeigt echte Werte.
6. Shelly suchen + Verbinden oder überspringen.
7. Anzeige wählen. Fertig.

### 7.2 Seiten

- Übersicht mit Livewerten und Status jeder Verbindung.
- Einstellungen: WLAN, EcoFlow, Shelly, Anzeige, Helligkeit.
- Diagnose, Update, Sichern und Wiederherstellen der Einstellungen (ohne Passwörter) und des Datenarchivs.
- **Daten löschen** (MUSS, ab 0.9.6): aufgezeichnete echte Werte gezielt löschen – Tageskurven, Tageswerte/Monate/Jahre im Archiv, heutige Werte mit 31-Tage-Liste, oder alles. Einstellungen bleiben. Mit deutlicher Bestätigung (Wort „LÖSCHEN“ eintippen).
- **Simulation** (SOLL, ab 0.9.6, Expertenmodus): ersetzt den Demo-Modus. Dynamische, glaubhafte Werte für alles, was EcoFlow und Shelly liefern (Sonne je Eingang mit Wolken und Jahreszeit, Haushaltsgeräte, Akku, Einspeisegrenze, Netz, Steckdosen, WLAN), Szenarien inklusive Störungen, Zeitraffer. Solange sie läuft, werden echte Werte nicht genommen (MUSS) und nichts Simuliertes dauerhaft gespeichert (MUSS); beim Beenden sind die simulierten Aufzeichnungen weg. Sie ist im Webinterface und auf dem LCD klar erkennbar (MUSS), beendet sich selbst nach einstellbarer Zeit und ist nach jedem Neustart aus. Einzelheiten: [Simulation.md](Simulation.md).
- **Übersicht** (erste Seite) ist immer eine schöne, moderne Übersicht ohne Fachbegriffe (MUSS). Der Display-Spiegel zeigt das LCD live. Mit Pfeilen bzw. Wischen lässt sich die Seite am Gerät aus dem Webinterface weiterblättern; das ist abschaltbar (SOLL, ab 0.9.5). Der Display-Spiegel zeigt immer volle Helligkeit, unabhängig von der echten Beleuchtung (ab 0.9.11); seine Farbe (gelbgrün, blau, grün, bernstein, weiß) ist wählbar, passend zum eigenen Display (KANN, ab 0.9.12). Nach Blättern von Hand blättert das Display nach einer einstellbaren Zeit (30 s–15 min) wieder selbst weiter oder bleibt auf Wunsch stehen; die Übersicht zeigt das und bietet „Weiter blättern“ (MUSS, ab 0.9.11). In der Titelleiste zeigt ein kleines Lämpchen, ob die Seite verbunden ist und live Werte bekommt (SOLL, ab 0.9.11).
- **Expertenmodus** (MUSS, ab 0.9.5): ein gut sichtbarer Schalter auf den Seiten Einstellungen und Diagnose, nicht auf der Übersicht. Ohne ihn sieht man nur, was ein Laie einstellen kann (WLAN, Zugangsdaten, Seiten, Helligkeitsschwellen, LED-Vorlagen, Passwort, Sicherung, Update). Mit ihm erscheinen alle Feinwerte, Vorzeichen, Sensorparameter, Zähler und Diagnosedaten. Die Einordnung steht in `CLAUDE.md`. Der Schalter gilt pro Browser (Handy des Helfers ja, Gerät der Nutzer nein).
- **Handy zuerst** (MUSS): Jede Seite muss auf einem Smartphone (ab 360 px Breite) vollständig bedienbar sein. Auf dem Handy liegt die Navigation unten. Lange Seiten haben eine Sprungleiste, die beim Scrollen oben stehen bleibt, und einen Knopf „nach oben“. Man muss nie weit hochscrollen.

Deutsch, große Schrift, fürs Handy gebaut, ohne Inhalte aus fremden Quellen (läuft auch ohne Internet). Passwörter lassen sich nur neu setzen, nie anzeigen. Im Webinterface soll man alles einstellen können, auch was das LCD anzeigt.

### 7.3 Wenn das WLAN wegfällt

Das Gerät versucht endlos neu zu verbinden. Nach 5 Minuten öffnet es zusätzlich den Hotspot (z. B. nach einem Routertausch) und schließt ihn wieder, sobald das WLAN zurück ist.

## 8. Stabilität (alle MUSS)

| ID | Anforderung |
|---|---|
| S1 | 30 Tage Dauerlauf ohne Eingriff, ohne ungeklärte Neustarts, freier Speicher ohne Abwärtstrend |
| S2 | Nach Stromausfall, Routerneustart oder EcoFlow-Störung von selbst wieder betriebsbereit |
| S3 | Watchdog; nichts blockiert. Anzeige und Taster reagieren auch, wenn das Netzwerk hängt |
| S4 | Neuversuche mit wachsenden Pausen. Bei falschem Passwort höchstens 3 Versuche, dann warten |
| S5 | MQTT kann stumm einfrieren, ohne zu trennen. Stufen: 60 s ohne Daten neu anfordern, 3 min MQTT neu verbinden, 10 min neu anmelden |
| S6 | Neustart nur als letzte Rettung bei hängender Verbindungstechnik, höchstens einmal pro Stunde, nie wegen eines offline gemeldeten Akkus |
| S7 | Eine einmal erzeugte MQTT-Client-ID speichern und wiederverwenden |
| S8 | Flash schonen: nur bei Änderungen schreiben, Verläufe gebündelt. **Lebensdauer 10 Jahre Dauerbetrieb**, auch im schlimmsten Fall (Dauerfehler). Nachgewiesen per Rechnung in [Datenhaltung.md](Datenhaltung.md) |
| S9 | Stromausfall beim Speichern darf keine Einstellungen zerstören |
| S10 | Update mit zwei Firmware-Plätzen und automatischem Rückfall; nach 3 Fehlstarts abgesicherter Modus mit Webinterface. Der Modus erklärt sich selbst (LCD und Webinterface: was passiert ist, was läuft, was zu tun ist), zeigt einen Absturzbericht (welche Aufgabe was tat, freier Speicher), lässt sich per Knopf beenden und versucht es nach 1 h (wachsend bis 24 h) selbst wieder normal |
| S11 | TLS-Zertifikate prüfen (Zertifikatsbündel), Prüfung nie abschalten |
| S12 | Zeit per NTP inklusive Sommerzeit; Laufzeit über 49 Tage ohne Überlauffehler |
| S13 | Fehlerhafte oder unbekannte Daten werden verworfen und protokolliert, nie ein Absturz |
| S14 | Bei Stromausfall gehen höchstens 15 min Tageswerte und 30 min Tageskurve verloren; das Archiv bleibt lesbar |
| S15 | Schreibbremse: automatische Schreibvorgänge sind je Stunde und je Tag begrenzt, damit ein Programmfehler den Flash nicht verschleißen kann. Eine Neustart-Schleife schreibt nicht |
| S17 | Speicher wird nie voll: Archiv hält eine feste Reserve frei und räumt selbst auf (älteste Kurven, dann älteste Tageswerte; Monats-/Jahressummen bleiben). Ein volles oder defektes Archiv hält das Gerät nie an |
| S18 | Webinterface: mehrere Geräte gleichzeitig (z. B. Handy und PC), keine Anfrage darf die anderen blockieren; langsame Vorgänge laufen im Hintergrund. Kein Neustart nötig, wenn ein Browser hängt |
| S16 | Firmware belegt höchstens 90 % eines Firmware-Platzes, damit Updates und spätere Funktionen Platz haben (automatische Prüfung) |
| S19 | Jede Aufgabe behält gemessen mindestens 1,5 KB freien Stapel (Diagnose „Stapel frei“). Arbeitsspeicher-Reserve für TLS: Eine EcoFlow-Verbindung braucht ca. 40 KB freien Speicher, davon ca. 17 KB am Stück. Große Puffer nur bei Bedarf belegen, nicht fest. Vor jedem TLS-Aufbau prüfen; reicht der Speicher nicht, verschieben und das melden. Freier Stapel je Aufgabe ist in der Diagnose sichtbar. Ab 0.9.9 zusätzlich ein 17-KB-Reserveblock, solange keine TLS-Verbindung offen ist. Kein Senden ins Netz, während die Zustandssperre gehalten wird |
| S22 | Gesundheitswächter (ab 0.9.20): Läuft die Anzeige, aber das Gerät ist nicht mehr erreichbar (Speicher dauerhaft < 20 KB, Webserver ohne Lebenszeichen, WLAN verbunden ohne Datenverkehr), stufenweise selbst heilen: Bericht sichern, WLAN neu starten, Gerät neu starten. Nie während Update oder Hotspot, Neustart höchstens 1× pro Stunde, Bericht höchstens 1× je Start zusätzlich zum Neustartgrund |
| S24 | Zeit ohne WLAN, während eines Updates oder der Einrichtung zählt nie als Hänger: kein Neustart und kein WLAN-Neustart direkt nach dem Wiederverbinden. Falsches Passwort führt nie zum Neustart (ab 0.9.22) |
| S25 | WLAN-Puffer auf je 16 Pakete begrenzt, damit ein Stau im Funk nicht den ganzen Arbeitsspeicher belegt (ab 0.9.22) |
| S26 | Abgebrochene Webverbindungen dürfen keinen Arbeitsspeicher festhalten: spätestens 15 s nach dem letzten Lebenszeichen des Browsers beendet (ab 0.9.23). Das Webinterface sendet nur, solange genug Speicher frei ist |
| S27 | Das Webinterface im Browser bleibt nie stehen: Zeitlimit bis zum letzten Byte jeder Antwort, selbsttätig neu versuchen, bei trägem Netz seltener fragen (ab 0.9.23) |
| S28 | Einzelne verlorene Shelly-Abfragen (bis 2, Wert jünger als 20 s) sind keine Störung; sie erscheinen in der Stundenbilanz (ab 0.9.23) |
| S23 | WLAN-Zustand nie allein aus `WiFi.status()` ableiten, sondern auch prüfen, ob die Verbindung und eine IP-Adresse wirklich bestehen (ab 0.9.21). Jede Trennung wird mit Grund protokolliert |
| S21 | Täglicher Neustart (KANN, ab 0.9.18): einstellbar zu einer vollen Stunde, Standard aus. Vorher Tageswerte und Kurve sichern, nicht als Störung eintragen, „Letzter Neustart“ zeigt „Täglicher Neustart (geplant)“. Nie während Update oder Simulation, nie ohne gültige Uhrzeit, nicht in den ersten 5 min nach einem Start (bis 0.9.18: 2 h, dadurch fiel er nach einem abendlichen Update aus). Er ersetzt keine Fehlersuche: S1 gilt auch ohne ihn |
| S20 | Fehlermeldungen nennen die Ursache (DNS, keine Verbindung, Zertifikat, Speicher, Zeitüberschreitung, HTTP-Code), nicht nur „nicht erreichbar“ |

## 9. Wartung, Sicherheit, Datenschutz

- Update durch Hochladen einer Datei im Webinterface (MUSS).
- Fernhilfe: Diagnoseseite mit Neustartgrund, Laufzeit, WLAN-Stärke, letztem Datenempfang und Version; Protokoll ohne Geheimnisse als Datei, die man verschicken kann (MUSS).
- Ausführliches Protokoll auf Knopfdruck für 5/15/30 min: alle Zwischenschritte und regelmäßige Zustandsaufnahmen, ohne Geheimnisse, läuft nach einem Absturz weiter, als Datei herunterladbar. Flash nur gebündelt und mit eigenen Grenzen (SOLL, ab 0.9.9).
- Simulation geht immer: unabhängig von Fehlern bei EcoFlow oder Shelly und auch im abgesicherten Modus (MUSS, ab 0.9.9).
- Webinterface mit Passwort, keine Portfreigabe ins Internet (MUSS). Vergessenes Webpasswort: Werkseinstellungen per Taster.
- Zugangsdaten nie in Protokollen oder Sicherungen (MUSS). Verschlüsselte Ablage im Flash (SOLL).
- Die betroffene Person muss wissen und zustimmen, dass ihr EcoFlow-Passwort auf dem Gerät liegt. Vor Weitergabe des Geräts auf Werkseinstellungen setzen.
- Schutz gegen fremde Webseiten (CSRF, DNS-Rebinding), steigende Sperrzeit bei falschen Webpasswörtern (MUSS, ab 0.9.5). Restrisiken und Prüfliste: [Sicherheit.md](Sicherheit.md).
- Sicherung der Einstellungen muss jede Einstellung außer Geheimnissen enthalten und sich verlustfrei einspielen lassen (MUSS, automatischer Rundlauftest). Das Datenarchiv lässt sich ebenfalls sichern und wieder einspielen (SOLL).

## 10. Tageswerte und Verläufe

- Tageswerte aus der Leistung aufsummieren, alle 15 Minuten sichern, Tageswechsel um Mitternacht. Tage mit Datenlücken kennzeichnen (SOLL).
- Netzbezug und Einspeisung aus der Summe aller drei Phasen bilden, nicht aus getrennten Phasenzählern, denn deutsche Stromzähler saldieren (SOLL).
- Version 2: Tageskurve im Webinterface, Summen für 7 und 30 Tage, CSV-Export.
- Datenarchiv (ab 0.9.4, umgesetzt): Tageswerte rund 8–9 Jahre im Gerät (länger per Archivsicherung), Monats- und Jahressummen dauerhaft, Tageskurve im 5-Minuten-Raster für 7 bis 60 Tage, Akku geladen/geliefert, Spitzenwerte, Autarkie, alles als CSV. Einzelheiten und Schreibhäufigkeit: [Datenhaltung.md](Datenhaltung.md).

## 11. Nicht im Umfang

Schalten oder Steuern von Geräten, Zugriff von außerhalb, eigener Cloud-Dienst, App, Verkauf an Dritte.

## 12. Abnahme

| Test | Erwartung |
|---|---|
| Vergleich mit der EcoFlow-App über einen sonnigen Tag | Abweichung höchstens 5 % oder 20 W, bei ruhiger Last |
| Router 30 Minuten aus | Verständliche Meldung, danach selbst wieder verbunden |
| Stecker ziehen, auch während des Speicherns | Startet normal, Einstellungen erhalten |
| Internet aus, WLAN an | Shelly-Wert läuft weiter |
| Shelly aus / Stream offline | Nur die betroffenen Werte fehlen |
| Falsches EcoFlow-Passwort | Klare Meldung, keine Login-Schleife |
| Defektes Update einspielen | Rückfall auf die alte Version |
| EcoFlow-App und ggf. Home Assistant parallel | Beide laufen ungestört |
| Raum hell, dämmrig, dunkel | Dimmen und Abschalten ohne Flackern |
| Ältere Testperson | Sagt in 5 Sekunden, ob die Sonne liefert und ob Strom gekauft wird |
| Einrichtung mit Kurzanleitung | Unter 10 Minuten |
| Dauerlauf 30 Tage | Anforderung S1 erfüllt |

## 13. Vorgaben für die umsetzende KI

### 13.1 Arbeitsweise

- Keine Protokolldetails erfinden. Bei Unklarheit nachfragen oder am echten Gerät messen.
- Nie behaupten, etwas sei getestet, wenn es nur geschrieben wurde.
- PlatformIO, alle Bibliotheken auf feste Versionen. Lizenz prüfen, bevor Code oder Protobuf-Definitionen übernommen werden.
- Auslesen, Berechnen und Anzeigen trennen. Parser und Berechnungen mit Tests am PC, gespeist aus echten, anonymisierten Nachrichten.
- Simulation mit dynamischen, simulierten Werten für Anzeige-, Funktions- und Fehlertests (ab 0.9.6, ersetzt den Demo-Modus; [Simulation.md](Simulation.md)). Das Rechenmodell ist am PC getestet.
- Verbindliche Projektregeln für jede Weiterentwicklung: [`CLAUDE.md`](../CLAUDE.md). Regeln zu Flash und Speicher: [Datenhaltung.md](Datenhaltung.md). Sicherheit: [Sicherheit.md](Sicherheit.md).

### 13.2 Phasen

| Phase | Ergebnis |
|---|---|
| 0 | Python-Skript am PC: Login, Daten dekodieren, mit App und Shelly vergleichen, Feldtabelle bestätigen |
| 1 | Hardware mit LCD, Lichtsensor, Taster im Demo-Modus |
| 2 | WLAN-Einrichtung, Webinterface, Speichern, Update mit Rückfall |
| 3 | EcoFlow-Anbindung auf dem ESP32 |
| 4 | Shelly und Berechnungen |
| 5 | Fehlertests und Dauerlauf |
| 6 | Zusatzseiten, Tageswerte, später Dashboards |

### 13.3 Zu liefern

Quellcode, Schaltplan, Stückliste, Anleitung zum Flashen, eine Seite Kurzanleitung in großer Schrift für die Nutzer und eine Wartungsanleitung mit Fehlercodes.

### 13.4 Referenzen

- HA-Integration tolwi/hassio-ecoflow-cloud: App-Zugang und Stream-Protokoll
- Feldliste Stream Ultra (ioBroker)
- Beschreibung von Login und Protobuf-Rahmen (anderes Gerät, gleicher Zugang)
