# Lastenheft PV Monitor

> **Endfassung zur Version 1.0, Dezember 2026.** Ursprung ist das Lastenheft des Auftraggebers; alle Wünsche und
> Entscheidungen aus der Entwicklung sind eingearbeitet. Verlauf der Versionen: [CHANGELOG.md](../CHANGELOG.md).
> Grundsatz: **kein BLE, Daten über die Cloud.**

## 1. Ziel und Prioritäten

Der PV Monitor ist ein kleines, eigenständiges Gerät, das die Werte einer EcoFlow Stream Ultra auf einem 4x20-LCD zeigt. Er braucht keine Smart-Home-Zentrale und keinen eigenen Server. Er soll auch von älteren Menschen ohne Technikkenntnisse benutzt werden können: einstecken und ablesen + optional Werte auf einem Dashboard in jedem Browser im Heimnetzwerk einsehen.

Bei Zielkonflikten gilt diese Reihenfolge:

1. Sicherheit der Integration (Benutzerdaten, API, Logins usw.)
2. Stabilität
3. Richtige und ehrliche Werte (nie Altes als aktuell zeigen)
4. Einfache Bedienung
5. Funktionsumfang

## 2. Einsatz und Rahmenbedingungen

- Einsatzort ist ein Haushalt mit WLAN (nur 2,4 GHz nutzbar), einer EcoFlow Stream Ultra mit 3, später 4 PV-Modulen und einem Shelly 3EM am Netzanschlusspunkt. Der Shelly hängt in der Shelly-Cloud und ist in EcoFlow eingebunden.
- Entwickelt und erprobt wurde an einer anderen Anlage: zwei Stream Ultra im Verbund **ohne PV-Module**, ein Shelly 3EM (1. Generation), der nur Lichtkreise misst. Was sich erst am Einsatzort prüfen lässt, steht in Abschnitt 12.
- Der Auftraggeber richtet das Gerät ein. Die Nutzerin oder der Nutzer muss im Alltag nichts bedienen und nur nach Bedarf auf das Webinterface mit Dashboard schauen für weitere Daten oder evtl. Verläufe.
- Der Monitor liest nur. Er schaltet und verstellt nichts, weder an EcoFlow noch am Shelly.

## 3. Hardware

| Bauteil | Anforderung | Kommentar |
|---|---|---|
| Mikrocontroller | ESP32-C3 Super Mini | |
| Display | 2004-LCD (HD44780) mit I²C-Adapter (PCF8574) und Hintergrundbeleuchtung | |
| Pegelwandler | Zwischen 3,3-V-I²C des ESP32 und 5-V-LCD | nötig (BSS138): Der PCF8574 braucht bei 5 V mindestens 3,5 V High |
| Dimmschaltung | Beleuchtung per PWM über Transistor am LED-Jumper des I²C-Adapters; der Adapter allein kann nur ein/aus | |
| Lichtsensor | KY-018 LDR | |
| Taster | Ein gut erreichbarer Taster | Multifunktional; umgesetzt als **beleuchteter Taster** (die weiße Status-LED sitzt im Taster) |
| Netzteil | Geprüftes USB-Netzteil (CE), 5 V, mindestens 1 A, gutes Kabel | |
| Gehäuse | Standfuß oder Wandmontage, Zugentlastung, Sensorfenster ohne Streulicht vom Display | |
| Status-LED | Weiße LED **im Taster**, per PWM über NPN-Transistor an GPIO0 | auch **Nachtlicht**: bei dunklem Display glimmt sie schwach (einstellbar, 0 = aus), damit man den Taster im Dunkeln findet |

**Die Hardware ist fertig aufgebaut und wird nicht mehr geändert (MUSS).** Alle weiteren Funktionen gehen nur per Software, mit dem eingebauten Flash von 4 MB. Pinbelegung: `src/pins.h`, Schaltplan: [Schaltplan.md](Schaltplan.md). Ideen für einen späteren Neubau sammelt [Hardware_Rev2_Ideen.md](Hardware_Rev2_Ideen.md): ESP32-S3 mit mehr Speicher, passiver Summer, Streifen mit 8 adressierbaren LEDs, zweiter beleuchteter Taster, besserer Lichtsensor, Uhrbaustein. Sie sind nicht geplant.

## 4. Datenquellen

### 4.1 EcoFlow über die Cloud

Zwei Wege, im Webinterface wählbar: der **App-Zugang** (Standard) und die **offizielle Open API** (optional, mit Schlüssel aus dem EcoFlow-Entwicklerportal, Abfrage alle 15 s). Die Datenquelle ist ein austauschbares Modul.

- App-Zugang: Login mit E-Mail und Passwort gegen api-e.ecoflow.com, danach MQTT-Zugangsdaten abrufen (MQTT über TLS).
- Daten vom Topic /app/device/property/{SN}, kodiert als Protobuf, teils XOR-verschleiert.
- Nachrichten können nur Teilmengen enthalten. Werte zusammenführen und je Wert den Zeitstempel merken.
- Einzige erlaubte Sendung an EcoFlow ist die Datenanforderung (get). Nie Stellbefehle.
- Der App-Zugang ist inoffiziell und kann sich ändern; dann bleibt die Open API als Ausweg.

Verwendete Felder der Stream Ultra (Einzelheiten und Vorzeichen: [Protokoll.md](Protokoll.md)):

| Anzeige | Feld |
|---|---|
| Akkustand | cmsBattSoc |
| Akkuleistung und Richtung | powGetBpCms, cmsChgDsgState |
| Sonne gesamt | powGetPvSum (einzelne Eingänge powGetPv1 bis powGetPv4) |
| Netz | powGetSysGrid |
| Hausverbrauch | powGetSysLoad |
| Anschluss der Stream ans Hausnetz | gridConnectionPower |

Bei mehreren verbundenen Stream-Geräten gelten die Systemwerte des Hauptgeräts. Ist ein Nebengerät eingetragen, weist die Anzeige darauf hin (E12).

### 4.2 Shelly 3EM lokal (SOLL)

- Direkte Abfrage im Heimnetz, alle 2 bis 5 Sekunden mit kurzem Timeout. Funktioniert auch ohne Internet.
- Generation automatisch über /shelly erkennen: Gen1 /status (total_power), Gen2 und neuer /rpc/EM.GetStatus?id=0 (total_act_power), dazu Einzelkanal-Geräte (EM1: Pro EM, EM Gen3, Pro 3EM einphasig) und Shelly EM der 1. Generation.
- Nur lesen (MUSS): ausschließlich HTTP GET, nie Einstellungen am Shelly ändern – darum kein CoIoT/MQTT-Push. Der Shelly darf zugleich in der Shelly-Cloud und in EcoFlow eingebunden sein.
- Nie hängen (MUSS): Adresse einmal auflösen, Zeitlimits für jede Anfrage, eine Wiederholung bei Abbruch, steigende Pausen; Gen1 höchstens alle 2 s. Webserver und Anzeige laufen unabhängig weiter.
- Alle Messwerte anzeigen (SOLL, Expertenmodus): je Phase Leistung, Spannung, Strom, Leistungsfaktor, Frequenz, Zählerstände; Phasen/Kanäle für die Summe abwählbar. Meldet der Shelly einen Messfehler, wird der Wert nicht genommen.
- Ist der Shelly auch in EcoFlow eingebunden: nie doppelt zählen, Netzwert aus genau einer Quelle; Plausibilitätswarnung bei entgegengesetzter Richtung (SOLL). Einzelheiten: [Shelly.md](Shelly.md).
- Passwortschutz des Shelly unterstützen (Gen1 Basic, ab Gen2 Digest).
- Suche per mDNS, alternativ IP von Hand. Im Router eine feste IP vergeben.
- Bei der Installation prüfen: Misst der Shelly wirklich am Hausanschluss, und stimmt die Richtung?

### 4.3 Auswahl und Berechnung

- Einheitliche Vorzeichen intern: Netz positiv = Bezug, Stream positiv = liefert ins Haus.
- Netzwert: Einstellung „Automatisch“ (Shelly, sonst EcoFlow), „nur Shelly“ oder „nur EcoFlow“.
- Hausverbrauch: Einstellung „Automatisch“ (EcoFlow-Wert, sonst Netz + Leistung der Stream am Hausnetz), „nur EcoFlow“ oder „berechnet“.
- Verbraucher an den Steckdosen der Stream und weitere PV-Anlagen getrennt betrachten, sonst stimmt die Rechnung nicht.
- Messwerte aus zwei Quellen sind zeitlich versetzt. Leicht glätten; unplausible Werte (z. B. negativer Hausverbrauch) nicht anzeigen.
- Ohne Shelly muss alles Übrige voll funktionieren. Ohne EcoFlow zeigt das Gerät weiter den Netzwert des Shelly.

## 5. Anzeige

**Begriffe:** In Anzeige und Webinterface allgemeine Wörter statt Produktnamen: „Speicher“ für das Speichersystem (heute
EcoFlow Stream), „Akku“ für seinen Ladestand. Produktnamen nur dort, wo sie zum Einrichten nötig sind (z. B.
Seriennummer in der EcoFlow-App). So passen spätere Geräte anderer Hersteller ohne neue Texte.

### 5.1 Hauptwerte (MUSS)

```
Sonne:        642 W
Haus:         310 W
Akku:   87 %   lädt
Netzbezug:      0 W
```

Worte statt Vorzeichen: „Netzbezug“ oder „Einspeisung“, „lädt“ oder „liefert“. Werksseitig bleibt diese eine Seite stehen, ohne Durchblättern.

**Seitenfolge (MUSS):** Welche Seiten erscheinen und in welcher Reihenfolge, legt die Person im Webinterface fest (Liste mit Ziehen am Griff und Pfeilen, auch auf dem Handy). Jeder Wert der Großanzeige ist auch als eigene Seite wählbar. Die erste Seite ist die **Startseite** (frei wählbar, nicht der Tipp); dorthin kehrt das Display ohne Durchblättern zurück. Die Seiten sind im Webinterface nummeriert, auf dem LCD nicht. Das Live-Bild nennt Nummer und Namen der gezeigten Seite.

### 5.2 Weitere Seiten, einzeln zuschaltbar

| Seite | Inhalt | Prio |
|---|---|---|
| Heute | Sonnenertrag, Verbrauch, Bezug, Einspeisung in kWh | SOLL |
| Großansichten | **Genau ein Wert** je Seite über das ganze Display, daneben nur Bezeichnung und Einheit; nie zwei Werte oder Watt und kWh gemischt. 16 Ansichten wählbar, darunter der Akku als Bild | SOLL |
| Tipp | Bei längerem Überschuss „Viel Sonne: jetzt waschen lohnt“, Schwelle einstellbar | SOLL |
| Info | Uhrzeit, IP-Adresse, WLAN-Stärke, Version, Fehlercode | MUSS |

**Werte mit 0 ausblenden (SOLL, abschaltbar):** Zeilen und Großansichten, deren Wert 0 ist, verschwinden vom Display, mit Hysterese (weg nach 60 s unter 10 W, zurück nach 5 s ab 20 W). Akkustand und fehlende Werte bleiben sichtbar.

**Startbild (MUSS):** Nach dem Einschalten 10 Sekunden lang Name, Version, ein kurzer Spruch und ein Ladebalken. Das Gerät verbindet sich währenddessen schon; ein Tastendruck überspringt das Bild. Nach einem Neustart im Dunkeln (z. B. dem täglichen in der Nacht) bleibt das Display aus.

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

Alle Fehlercodes E01–E14 stehen mit Bedeutung und „Was tun“ in der Diagnose des Webinterface, aktive oben (SOLL), und in der [Wartungsanleitung](Wartungsanleitung.md).

## 6. Helligkeit und Taster

- Helligkeit folgt dem Lichtsensor, mit Mindest- und Höchstwert, sanften Übergängen und Hysterese gegen Pendeln (MUSS).
- Bei völliger Dunkelheit Beleuchtung und Anzeige aus; erst nach einer Wartezeit, damit ein kurzer Schatten nichts auslöst (MUSS).
- Schwellwerte im Webinterface einstellbar, mit Anzeige des aktuellen Lux-Werts (MUSS).
- Fällt der Sensor aus: feste mittlere Helligkeit (MUSS). Zusätzlich optionale Nachtzeit nach Uhr (KANN).
- Auch bei Abendlicht (unter ca. 3 Lux) müssen sich „dämmrig“ und „dunkel“ unterscheiden lassen (MUSS). Mit der vorhandenen Hardware wird dazu der eingebaute Pull-Widerstand des ESP32 als zweiter Messbereich genutzt („Dunkelbereich erweitern“). Er misst sich selbst nach und schaltet sich ab, wenn er nicht wirkt.
- Jede Feineinstellung des Sensors hat im Webinterface eine verständliche Erklärung (MUSS).

| Tastendruck | Wirkung |
|---|---|
| Kurz | Anzeige für 30 Sekunden aufwecken; wenn hell, nächste Seite |
| Zweimal kurz | Info-Seite für 30 Sekunden (Adresse, WLAN-Stärke, Version, Fehlercodes) – für Hilfe am Telefon. Einstellbar: Tageswerte, Startseite oder nichts |
| 5 Sekunden | Einrichtungs-Hotspot öffnen; das Display zeigt abwechselnd Adresse und Hotspot-Daten. Kurz drücken oder 5 Minuten warten: zurück zum Normalbetrieb. Der Hotspot schließt nach 5 Minuten ohne verbundenes Gerät, spätestens nach 20 |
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

**QR-Zettel (SOLL):** Das Webinterface druckt einen Zettel mit QR-Code, über den sich ein Handy ohne Tippen mit dem Einrichtungs-Hotspot verbindet. Name und Passwort des Hotspots sind dafür je Gerät fest. Auf dem LCD selbst ist kein QR-Code möglich: Es kann nur 8 frei gezeichnete Zeichen zugleich zeigen, ein WLAN-Code braucht mindestens 24.

### 7.2 Seiten

- Übersicht mit Livewerten und Status jeder Verbindung.
- Einstellungen: WLAN, EcoFlow, Shelly, Anzeige, Helligkeit.
- Diagnose, Update, Sichern und Wiederherstellen der Einstellungen (ohne Passwörter) und des Datenarchivs.
- **Verlauf löschen** (MUSS, auf der Seite Verlauf): aufgezeichnete echte Werte gezielt löschen – Tageskurven, Tageswerte/Monate/Jahre im Archiv, heutige Werte mit 31-Tage-Liste, einen Tag oder Zeitraum, oder alles. Einstellungen bleiben. Mit deutlicher Bestätigung (Wort „LÖSCHEN“ eintippen).
- **Simulation** (SOLL, Expertenmodus): dynamische, glaubhafte Werte zum Ausprobieren ohne echte Anlage, für alles, was EcoFlow und Shelly liefern (Sonne je Eingang mit Wolken und Jahreszeit, Haushaltsgeräte, Akku, Einspeisegrenze, Netz, Steckdosen, WLAN), Szenarien inklusive Störungen, Zeitraffer. Solange sie läuft, werden echte Werte nicht genommen (MUSS) und nichts Simuliertes dauerhaft gespeichert (MUSS); beim Beenden sind die simulierten Aufzeichnungen weg. Sie ist im Webinterface und auf dem LCD klar erkennbar (MUSS), beendet sich selbst nach einstellbarer Zeit und ist nach jedem Neustart aus. Einzelheiten: [Simulation.md](Simulation.md).
- **Übersicht** (erste Seite) ist immer eine schöne, moderne Übersicht ohne Fachbegriffe (MUSS).
  - Der Display-Spiegel zeigt das LCD live, immer in voller Helligkeit und in wählbarer Farbe passend zum Display. Mit Pfeilen oder Wischen blättert man die Seite am Gerät weiter; das ist abschaltbar (SOLL).
  - Nach Blättern von Hand blättert das Display nach einer einstellbaren Zeit (30 s–15 min) selbst weiter oder bleibt auf Wunsch stehen; die Übersicht zeigt das und bietet „Weiter blättern“ (MUSS).
  - Die Netz-Kachel zeigt farbig, ob eingespeist („↑ ins Netz“, grün) oder bezogen wird („↓ aus dem Netz“, orange) (SOLL).
  - Ein kleines Lämpchen in der Titelleiste zeigt, ob die Seite verbunden ist und live Werte bekommt (SOLL).
- **Verlauf**: Tageskurve, Tage, Monate und Jahre mit CSV-Export. Die Tageskurve lässt sich zoomen, verschieben und antippen; das rechnet nur der Browser (KANN).
- **Anmeldung**: Webpasswort; auf Wunsch „Angemeldet bleiben (30 Tage)“ mit festem Ablauf, ohne gespeichertes Passwort, jederzeit „Überall abmelden“ (KANN).
- **Expertenmodus** (MUSS): ein gut sichtbarer Schalter auf den Seiten Einstellungen und Diagnose, nicht auf der Übersicht. Ohne ihn sieht man nur, was ein Laie einstellen kann (WLAN, Zugangsdaten, Seiten, Helligkeitsschwellen, LED-Vorlagen, Passwort, Sicherung, Update). Jede Einstellung hat einen kurzen Hilfetext. Mit ihm erscheinen alle Feinwerte, Vorzeichen, Sensorparameter, Zähler und Diagnosedaten. Der Schalter gilt pro Browser (Handy des Helfers ja, Gerät der Nutzer nein).
- **Handy zuerst** (MUSS): Jede Seite muss auf einem Smartphone (ab 360 px Breite) vollständig bedienbar sein. Auf dem Handy liegt die Navigation unten. Lange Seiten haben eine Sprungleiste, die beim Scrollen oben stehen bleibt, und einen Knopf „nach oben“. Man muss nie weit hochscrollen.

- **Lesbar für jedes Alter** (MUSS): Text mindestens 4,5:1 Kontrast, Feldränder und Schalter mindestens 3:1, hell und dunkel. Keine Schrift unter 13 px, Hilfetexte 15 px. Die vier Energiefarben sind auch bei Farbsehschwäche unterscheidbar, Farbe steht nie allein (immer mit Wort, Zeichen oder Zahl).
- **Hell, dunkel oder automatisch** (SOLL): wählbar unter Einstellungen, gilt je Browser.
- **Übersichtliche Einstellungen** (MUSS): aufklappbare Bereiche mit Kurzbeschreibung, einer offen. Felder, die gerade nicht gelten, sind ausgeblendet. Ungespeicherte Änderungen sind markiert und gehen nicht still verloren.

Deutsch, große Schrift, fürs Handy gebaut, ohne Inhalte aus fremden Quellen (läuft auch ohne Internet). Gespeicherte Passwörter lassen sich nur neu setzen, nie anzeigen (der Knopf „Anzeigen“ zeigt nur, was man gerade eintippt). Im Webinterface soll man alles einstellen können, auch was das LCD anzeigt.

Keine Sonderseite des Displays darf hängen bleiben (MUSS): Einrichtungs-, Info- und Startbild enden von selbst und per Taste oder Webinterface.

### 7.3 Wenn das WLAN wegfällt

Das Gerät versucht endlos neu zu verbinden. Nach 5 Minuten öffnet es zusätzlich den Hotspot (z. B. nach einem Routertausch) und schließt ihn wieder, sobald das WLAN zurück ist.

## 8. Stabilität (alle MUSS, wenn nicht anders angegeben)

Stand: **G** = am Gerät bestätigt · **P** = am PC geprüft (automatischer Test, Rechnung oder nachgestellt), am Gerät nicht gezielt erprobt · **E** = zeigt sich erst im Einsatz

| ID | Anforderung | Stand |
|---|---|---|
| S1 | Dauerbetrieb ohne Eingriff, ohne ungeklärte Neustarts, freier Speicher ohne Abwärtstrend | G über 22 h (0.9.22: kein Neustart, Leerlauf stabil bei 45 KB), darüber hinaus E |
| S2 | Nach Stromausfall, Routerneustart oder EcoFlow-Störung von selbst wieder betriebsbereit | P; nach jedem Neustart am Gerät von selbst wieder verbunden |
| S3 | Watchdog; nichts blockiert. Anzeige und Taster reagieren auch, wenn das Netzwerk hängt | G |
| S4 | Neuversuche mit wachsenden Pausen. Bei falschem Passwort höchstens 3 Versuche, dann warten | P |
| S5 | MQTT kann stumm einfrieren, ohne zu trennen. Stufen: 60 s ohne Daten neu anfordern, 3 min MQTT neu verbinden, 10 min neu anmelden | G für die erste Stufe, sonst P |
| S6 | Neustart nur als letzte Rettung bei hängender Verbindungstechnik, höchstens einmal pro Stunde, nie wegen eines offline gemeldeten Akkus | P |
| S7 | Eine einmal erzeugte MQTT-Client-ID speichern und wiederverwenden | P |
| S8 | Flash schonen: nur bei Änderungen schreiben, Verläufe gebündelt. **Lebensdauer 10 Jahre Dauerbetrieb**, auch bei einem Dauerfehler ([Datenhaltung.md](Datenhaltung.md)) | P (Rechnung und Dateisystem-Versuch), Schreibzähler am Gerät passen dazu |
| S9 | Stromausfall beim Speichern darf keine Einstellungen zerstören | P |
| S10 | Update mit zwei Firmware-Plätzen und automatischem Rückfall; nach 3 Fehlstarts abgesicherter Modus, der sich selbst erklärt, einen Absturzbericht zeigt, sich per Knopf beenden lässt und nach 1 h (wachsend bis 24 h) selbst den Normalbetrieb versucht | G für Update und abgesicherten Modus. **Rückfall nach defektem Update nicht am Gerät erprobt** |
| S11 | TLS-Zertifikate prüfen (Zertifikatsbündel), Prüfung nie abschalten | G |
| S12 | Zeit per NTP inklusive Sommerzeit; Laufzeit über 49 Tage ohne Überlauffehler | G für die Uhrzeit, sonst P |
| S13 | Fehlerhafte oder unbekannte Daten werden verworfen und protokolliert, nie ein Absturz | G |
| S14 | Bei Stromausfall gehen höchstens 15 min Tageswerte und 30 min Tageskurve verloren; das Archiv bleibt lesbar | P |
| S15 | Schreibbremse: automatische Schreibvorgänge sind je Stunde und je Tag begrenzt. Eine Neustart-Schleife schreibt nicht | P |
| S16 | Firmware belegt höchstens 90 % eines Firmware-Platzes (automatische Prüfung) | erfüllt (87,4 %) |
| S17 | Speicher wird nie voll: Das Archiv hält eine feste Reserve frei und räumt selbst auf (älteste Kurven, dann älteste Tageswerte; Monats- und Jahressummen bleiben). Ein volles oder defektes Archiv hält das Gerät nie an | P (12 Jahre am PC durchgespielt) |
| S18 | Webinterface: mehrere Geräte gleichzeitig, keine Anfrage blockiert die anderen; langsame Vorgänge laufen im Hintergrund | G |
| S19 | Jede Aufgabe behält gemessen mindestens 1,5 KB freien Stapel. Vor jedem TLS-Aufbau den Arbeitsspeicher prüfen (ca. 40 KB frei, davon 17 KB am Stück), sonst verschieben und melden. Große Puffer nur bei Bedarf. Kein Senden ins Netz mit gehaltener Zustandssperre | G |
| S20 | Fehlermeldungen nennen die Ursache (DNS, keine Verbindung, Zertifikat, Speicher, Zeitüberschreitung, HTTP-Code) | P |
| S21 | Täglicher Neustart (KANN): zu einer vollen Stunde, Standard aus. Vorher Tageswerte und Kurve sichern, nicht als Störung eintragen. Nie während Update oder Simulation, nie ohne gültige Uhrzeit, nicht in den ersten 5 min nach einem Start | **am Gerät nach der Korrektur in 0.9.19 nicht bestätigt** |
| S22 | Gesundheitswächter: Läuft die Anzeige, aber das Gerät ist nicht mehr erreichbar, stufenweise selbst heilen: Bericht sichern, WLAN neu starten, Gerät neu starten (höchstens einmal pro Stunde, nie während eines Updates) | P |
| S23 | WLAN-Zustand nie allein aus `WiFi.status()` ableiten, sondern auch Verbindung und IP-Adresse prüfen. Jede Trennung mit Grund protokollieren | P |
| S24 | Zeit ohne WLAN, während eines Updates oder der Einrichtung zählt nie als Hänger. Falsches Passwort führt nie zum Neustart | P |
| S25 | WLAN-Puffer auf je 16 Pakete begrenzt, damit ein Stau im Funk nicht den ganzen Arbeitsspeicher belegt | G (läuft seit 0.9.22) |
| S26 | Abgebrochene Webverbindungen halten keinen Arbeitsspeicher fest (nach höchstens 15 s beendet). Das Webinterface sendet nur, solange genug Speicher frei ist | P (mit dem Netzwerkcode von Espressif nachgestellt) |
| S27 | Das Webinterface im Browser bleibt nie stehen: Zeitlimit bis zum letzten Byte, selbsttätig neu versuchen, bei trägem Netz seltener fragen | P |
| S28 | Einzelne verlorene Shelly-Abfragen (bis 2, Wert jünger als 20 s) sind keine Störung; sie erscheinen in der Stundenbilanz des Protokolls | P |

## 9. Wartung, Sicherheit, Datenschutz

- Update durch Hochladen einer Datei im Webinterface (MUSS).
- Fernhilfe: Diagnoseseite mit Neustartgrund, Laufzeit, WLAN-Stärke, letztem Datenempfang und Version; Protokoll ohne Geheimnisse als Datei, die man verschicken kann (MUSS).
- Ausführliches Protokoll auf Knopfdruck für 5/15/30 min: alle Zwischenschritte und regelmäßige Zustandsaufnahmen, ohne Geheimnisse, läuft nach einem Absturz weiter, als Datei herunterladbar. Flash nur gebündelt und mit eigenen Grenzen (SOLL).
- Simulation geht immer: unabhängig von Fehlern bei EcoFlow oder Shelly und auch im abgesicherten Modus (MUSS).
- Webinterface mit Passwort, keine Portfreigabe ins Internet (MUSS). Vergessenes Webpasswort: Werkseinstellungen per Taster.
- Zugangsdaten nie in Protokollen oder Sicherungen (MUSS). Verschlüsselte Ablage im Flash (SOLL).
- Die betroffene Person muss wissen und zustimmen, dass ihr EcoFlow-Passwort auf dem Gerät liegt. Vor Weitergabe des Geräts auf Werkseinstellungen setzen.
- Schutz gegen fremde Webseiten (CSRF, DNS-Rebinding), steigende Sperrzeit bei falschen Webpasswörtern (MUSS). Restrisiken und Prüfliste: [Sicherheit.md](Sicherheit.md).
- Sicherung der Einstellungen muss jede Einstellung außer Geheimnissen enthalten und sich verlustfrei einspielen lassen (MUSS, automatischer Rundlauftest). Das Datenarchiv lässt sich ebenfalls sichern und wieder einspielen (SOLL).

## 10. Tageswerte und Verläufe

- Tageswerte aus der Leistung aufsummieren, alle 15 Minuten sichern, Tageswechsel um Mitternacht. Tage mit Datenlücken kennzeichnen (SOLL).
- Netzbezug und Einspeisung aus der Summe aller drei Phasen bilden, nicht aus getrennten Phasenzählern, denn deutsche Stromzähler saldieren (SOLL).
- Datenarchiv im Gerät: Tageswerte rund 8 Jahre (länger per Archivsicherung), Monats- und Jahressummen dauerhaft, Tageskurve im 5-Minuten-Raster anfangs rund 30 Tage, später mindestens 7. Dazu Akku geladen/geliefert, Spitzenwerte, Autarkie, Summen für 7 und 30 Tage, alles als CSV. Einzelheiten: [Datenhaltung.md](Datenhaltung.md).

## 11. Nicht im Umfang

Schalten oder Steuern von Geräten, Zugriff von außerhalb, eigener Cloud-Dienst, App, Verkauf an Dritte.

## 12. Abnahme

Der Auftraggeber hat die Erprobung am 22.12.2026 abgeschlossen: Hardware, EcoFlow-Anbindung und Shelly-Anbindung laufen. Statt eines 30-Tage-Dauerlaufs vor der Übergabe wird das Gerät im Einsatz beobachtet. Endgültige Version: **1.0** (23.12.2026). 12 Stunden Dauerlauf mit 1.0.1 ohne Neustart und ohne Störung, freier Speicher gleichbleibend.

| Prüfung | Erwartung | Stand |
|---|---|---|
| Hardware: LCD, Taster, Lichtsensor, Dimmung, Status-LED | arbeiten wie beschrieben | bestätigt |
| EcoFlow: Anmeldung, laufende Werte, Akkustand | Werte wie in der App | bestätigt |
| Shelly 3EM (1. Generation) mit Passwort | Netzwert alle paar Sekunden | bestätigt |
| Update über das Webinterface | neue Version läuft, Einstellungen bleiben | bestätigt |
| Webinterface lädt zügig | Seite in wenigen Sekunden da | bestätigt am 23.12.2026 (nach Korrektur des dauerhaft offenen Hotspots) |
| Neustart, Stecker ziehen | startet normal, Einstellungen erhalten | Neustart bestätigt; Stecker ziehen im Kurztest vor der Übergabe |
| **Sonne, Laden und Liefern mit PV-Modulen** | gleiche Zahlen und Richtung wie in der App (höchstens 5 % oder 20 W Abweichung) | **am Einsatzort prüfen** (Testanlage ohne PV) |
| **Shelly am Hausanschluss** | Richtung stimmt, Hausverbrauch plausibel | **am Einsatzort prüfen** |
| Helligkeit am Aufstellort | dimmt und schaltet ohne Flackern ab | am Einsatzort einstellen |
| Router 30 Minuten aus, Internet aus, falsches EcoFlow-Passwort | verständliche Meldung, danach von selbst wieder verbunden, keine Login-Schleife | am PC geprüft |
| Defektes Update | Rückfall auf die alte Version | nicht am Gerät erprobt |
| Open API statt App-Zugang | gleiche Werte | nicht am Gerät erprobt (kein Schlüssel) |
| Ältere Person liest ab | erkennt in 5 Sekunden, ob die Sonne liefert und ob Strom gekauft wird | bei der Übergabe |

Ablauf vor Ort: [Installation.md](Installation.md).

## 13. Vorgaben für die Weiterentwicklung

- Keine Protokolldetails erfinden. Bei Unklarheit nachfragen oder am echten Gerät messen.
- Nie behaupten, etwas sei getestet, wenn es nur geschrieben wurde.
- PlatformIO, alle Bibliotheken auf feste Versionen. Lizenz prüfen, bevor Code oder Protobuf-Definitionen übernommen werden.
- Auslesen, Berechnen und Anzeigen trennen. Parser und Berechnungen mit Tests am PC, gespeist aus echten, anonymisierten Nachrichten.
- **Eine** Firmware für alle Geräte (Umgebung `esp32c3`). Zum Ausprobieren dient die eingebaute Simulation ([Simulation.md](Simulation.md)).
- Verbindliche Projektregeln: [`CLAUDE.md`](../CLAUDE.md). Flash und Speicher: [Datenhaltung.md](Datenhaltung.md). Sicherheit: [Sicherheit.md](Sicherheit.md).

**Geliefert:** Quellcode, Schaltplan, Stückliste, Anleitung zum Aufspielen, Einrichtung und Übergabe, eine Seite Kurzanleitung in großer Schrift und eine Wartungsanleitung mit Fehlercodes.

**Quellen zum EcoFlow-Zugang:** [Protokoll.md](Protokoll.md) und [NOTICE.md](../NOTICE.md).
