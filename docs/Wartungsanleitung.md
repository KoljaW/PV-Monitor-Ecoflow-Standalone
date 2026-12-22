# Wartungsanleitung und Fehlercodes

Für die Person, die das Gerät eingerichtet hat und Fernhilfe leistet.

## Fernhilfe – was man sich schicken lässt

1. Webinterface öffnen (`http://pvmonitor.local` oder IP von der Info-Seite des LCD).
2. **Diagnose → Protokoll herunterladen** → Datei `pv-monitor-protokoll.txt` per Mail/Messenger schicken lassen.
   Das Protokoll enthält **keine** Passwörter, Schlüssel, E-Mail-Adressen oder Token
   (werden nie protokolliert und zusätzlich vor dem Speichern geschwärzt).
   Oben steht eine Zusammenfassung (Speicher, letzte Störung, letzter Absturz), darunter die letzten 100 wichtigen
   Meldungen. Läuft alles normal, kommen kaum neue Zeilen dazu – das ist Absicht.
3. **Ausführliches Protokoll** (ab 0.9.9), wenn das kurze nicht reicht: Diagnose → Fernhilfe → Dauer wählen
   (5, 15 oder 30 min) → „Aufzeichnung starten“. Am besten kurz bevor das Problem meist auftritt. Aufgezeichnet wird
   **alles**: jeder Schritt der Verbindungen zu EcoFlow und Shelly (jede Zustandsänderung und jeder Fehler; von den
   vielen gleichartigen Shelly-Abfragen und EcoFlow-Nachrichten jede 10. bzw. 20. und jede auffällige), jede Webanfrage
   (außer der häufigen Statusabfrage, wenn sie schnell war) und alle 20 s eine Zustandsaufnahme (Speicher, Stapel aller Aufgaben, Verbindungen, Werte). Geheimnisse werden wie immer
   geschwärzt, E-Mail und Seriennummer stehen nicht drin. Stürzt das Gerät während der Aufzeichnung ab, läuft sie
   nach dem Neustart für die Restzeit weiter. Danach „Ausführliches Protokoll herunterladen“ und die Datei
   `pv-monitor-protokoll-ausfuehrlich.txt` schicken. Sie bleibt nach dem Herunterladen absichtlich im Datenbereich
   (falls der Download abbricht), bis zur nächsten Aufzeichnung oder bis Sie **„Löschen“** drücken (ab 0.9.14; gibt den
   Platz sofort frei). Höchstens 128 KB, sonst endet die Aufzeichnung früher; ab 0.9.14 nennt die Meldung dann die
   Dateigröße. Braucht das Archiv den Platz, wird sie zuerst gelöscht – sie verdrängt nie Verlaufsdaten.
   Weil sie gebündelt schreibt (ab 3 KB, spätestens nach 30 s), können bei einem Absturz die letzten Sekunden fehlen.
   Dafür gibt es den Absturzbericht. Höchstens 128 KB und 80 Schreibvorgänge pro Tag (Flash schonen).
4. Alternativ Foto der Diagnoseseite: Neustartgrund, Laufzeit, WLAN-Stärke, letzter Datenempfang, Version.

Ohne Webinterface: Taste kurz drücken, bis die **Info-Seite** kommt (falls zugeschaltet): Uhrzeit, IP, WLAN-Stärke,
Version, Fehlercodes.

## Fehlercodes

Ab 0.9.17 steht diese Liste auch im Webinterface unter **Diagnose → Fehlercodes** (aktive Codes oben markiert, die übrigen
unter „Alle Fehlercodes anzeigen“).

| Code | Anzeige | Bedeutung | Was tun |
|---|---|---|---|
| E01 | Kein WLAN, bitte Router prüfen | WLAN seit > 30 s weg | Router prüfen. Gerät versucht endlos neu (Pausen 5 s … 60 s). Nach 5 min öffnet es zusätzlich den Hotspot `PV-Monitor-XXXX` (z. B. nach Routertausch: dort neues WLAN eintragen). |
| E02 | Keine Verbindung zu EcoFlow | WLAN da, EcoFlow-Server nicht erreichbar, Werte veraltet | Internet prüfen. Shelly-Wert läuft lokal weiter. Neue Versuche mit wachsenden Pausen. Die genaue Ursache steht unter Diagnose → EcoFlow (siehe [EcoFlow nicht erreichbar](#ecoflow-nicht-erreichbar)). |
| E03 | EcoFlow-Zugang abgelehnt | Login (Passwort) bzw. Open-API-Schlüssel abgelehnt | Zugangsdaten im Webinterface neu eingeben. Nach **3 Ablehnungen** wartet das Gerät 6 h (keine Login-Schleife, kein Konto-Sperren). Neue Zugangsdaten heben die Sperre sofort auf. |
| E04 | Akku meldet sich nicht (LCD: „Speicher prüfen“) | Speicher (EcoFlow Stream) ist offline (Cloud meldet offline bzw. keine Daten mehr) | Speicher eingeschaltet? Sein WLAN ok (EcoFlow-App)? **Kein** Neustart des Monitors deswegen. |
| E05 | (kleiner Hinweis) | Shelly antwortet nicht | IP geändert? Im Router feste IP vergeben. Rest läuft weiter. |
| E06 | (kleiner Hinweis) | Shelly-Passwort falsch | Passwort im Webinterface neu setzen. Wiederholung nur alle 60 s. |
| E07 | Keine Daten vom Akku – Seriennummer prüfen | Verbunden, aber seit 5 min keine Daten zu dieser Seriennummer | Seriennummer (Hauptgerät!) prüfen, Groß-/Kleinschreibung egal. |
| E08 | (Info-Seite) | Uhrzeit nicht per NTP gestellt | Internet/Firewall (UDP 123). Tageswerte zählen erst mit gültiger Uhr; Open API braucht die Uhr. |
| E09 | (Info-Seite) | Lichtsensor gestört (verrauscht/offen oder > 20 h am Anschlag) | Verkabelung GPIO3 prüfen. Bis dahin feste mittlere Helligkeit. |
| E10 | 3 Abstürze in Folge – nur Webinterface läuft | 3 Abstürze in Folge, jeweils in der ersten Minute nach dem Start | Ausführlich im Abschnitt [Abgesicherter Modus (E10)](#abgesicherter-modus-e10). Kurz: Protokoll holen, „Normal neu starten“ drücken. Nach 1 h versucht das Gerät es von selbst wieder. |
| E11 | Bitte einrichten | Kein WLAN eingerichtet | Hotspot `PV-Monitor-XXXX` (Passwort steht auf dem LCD) → Einrichtung. |
| E12 | Nebengerät gewählt: Seriennummer des Hauptgeräts nehmen | Seriennummer gehört zu einem Nebengerät (`distributedDeviceStatus = 2`) | Bei mehreren Geräten im EcoFlow-System die SN des **Hauptgeräts** eintragen. Bis dahin zeigt das Gerät nur den eigenen Akkustand, Sonne/Haus/Akkuleistung als „--“ (ein Nebengerät sendet dort 0). |
| E13 | (Info-Seite) | Mehr als die Hälfte der EcoFlow-Nachrichten unlesbar | Protokoll hat sich evtl. geändert → Phase-0-Skript laufen lassen, Mitschnitt an Entwickler; Umstieg auf Open API prüfen. |
| E14 | (Info-Seite) | Freier Speicher < 20 KB | Protokoll schicken. Ab 0.9.20 hilft sich das Gerät selbst (Gesundheitswächter, siehe „Selbstheilung“); davor nicht. |

Vollbildmeldungen (abwechselnd 5 s mit den Werten): E11, E01, E03, E02, E04, E07, E12 – in dieser Rangfolge.
Alle anderen nur auf der Info-Seite und im Webinterface.

## Schwaches WLAN (Signalstärke)

Die Signalstärke (Übersicht → Verbindungen, Diagnose → WLAN) kommt direkt aus dem Funkchip – sie ist kein
Anzeigefehler. Einzelwerte springen um mehrere dB; aussagekräftiger ist der **Mittelwert** (ca. 30 s).

| Mittelwert | Bewertung |
|---|---|
| besser als −60 dBm | sehr gut |
| −60 … −70 dBm | gut |
| −70 … −78 dBm | ausreichend |
| −78 … −85 dBm | schwach (Aussetzer möglich) |
| schlechter als −85 dBm | sehr schwach |

Was hilft (der ESP32-C3 Super Mini ist für seine schwache Antenne bekannt):

1. **Antenne frei:** nicht hinter/unter dem LCD-Blech, nicht auf Metall, Kabel und Litzen von der Antenne
   wegführen. Schon Drehen des Geräts ändert oft 10 dB.
2. **Externe Antenne:** Bei Boards mit Antennenbuchse wählt bei manchen Varianten ein winziger 0-Ω-Widerstand bzw.
   eine Lötbrücke zwischen eingebauter Antenne und Buchse. Steht er auf „eingebaut“, bringt die externe Antenne
   nichts – Datenblatt/Produktbild des eigenen Boards prüfen. Nur 2,4-GHz-Antennen verwenden.
3. **Sendeleistung:** Einstellungen → WLAN → **Sendeleistung 8,5 dBm** probieren, wenn die Verbindung abbricht.
   Viele Super-Mini-Boards senden bei voller Leistung unsauber. Die angezeigte Stärke (Empfang) ändert sich dadurch
   kaum, die Verbindung wird aber oft stabiler.
4. **Router:** 2,4-GHz-Kanal fest einstellen (1, 6 oder 11), kein reiner WPA3-Modus.

## Weiße Status-LED

Die LED sitzt **im Taster**. **Nachtlicht** (ab 0.9.6): Ist das Display aus (dunkel oder Nachtzeit), glimmt die LED
mit „Nachtlicht im Taster“ (Standard 3 %, 0 = aus) – so findet man den Taster im Dunkeln. Ist es zu hell: 1–2 %
wählen. Mit „Muster auch nachts zeigen“ (Experte) flackert sie bei einer Störung nachts schwach im Takt des Musters.
Das Nachtlicht gilt nur mit „Mit der Display-Beleuchtung mitdimmen“. Tipp: Die Vorlage „Ruhiges Lebenszeichen“ oder
das Muster „schwach“ als Grundzustand machen den Taster auch tagsüber sichtbar.

Einstellbar unter **Webinterface → Einstellungen → Weiße Status-LED** als **Matrix**: jede Zeile eine Bedingung,
jede Spalte ein Leuchtmuster, rechts der **Vorrang**. Sind mehrere Bedingungen erfüllt, gewinnt die mit dem kleinsten
Vorrang (bei Gleichstand die weiter oben). Erfüllte Bedingungen sind in der Tabelle grün markiert, die gewinnende
Zeile ist hinterlegt; darunter steht „Jetzt: …“.

**Muster:** aus · an · schwach · Blinken langsam (1 s/1 s) · Blinken schnell (4×/s) · Blitz (alle 2 s) ·
Doppelblitz (alle 2,5 s) · Pulsieren langsam (4 s) · Pulsieren schnell (1,5 s) · Herzschlag.
Ein Tipp auf das Muster im Tabellenkopf lässt die LED es 5 s lang zeigen.

| Bedingung | erfüllt, wenn … | Werkseinstellung |
|---|---|---|
| Störung | eine Vollbildmeldung auf dem Display steht (E01 … E12, abgesicherter Modus) | **Blitz**, Vorrang 1 |
| Kein WLAN | E01 | aus |
| EcoFlow-Verbindung gestört | E02, E03, E04 oder E07 | aus |
| Werte veraltet | Akkustand oder Netzwert nicht frisch | aus |
| Einrichtungs-Hotspot offen | Hotspot `PV-Monitor-XXXX` aktiv | aus |
| Viel Sonne (Tipp) | gleiche Bedingung wie die Tipp-Seite | **an**, Vorrang 6 |
| Einspeisung | Einspeisung über „Einspeisung ab“ (Standard 100 W) | aus |
| Strombezug | Bezug über „an ab“ (50 W), aus unter „aus unter“ (20 W) | aus |
| Sonne liefert | Sonne über „Sonne liefert ab“ (50 W) | aus |
| Akku lädt / liefert | Lade-/Entladezustand des Speichers | aus |
| Akku fast leer | unter „fast leer unter“ (20 %), aus ab +3 % | aus |
| Akku voll | ab „voll ab“ (98 %) | aus |
| Hoher Verbrauch | Haus über „Hoher Verbrauch ab“ (2500 W) | aus |
| Immer | immer – z. B. „schwach“ als Grundlicht mit Vorrang 99 | aus |

Alle Leistungsschwellen haben eine kleine Hysterese (z. B. Einspeisung aus erst unter 70 % der Schwelle).

* **Mitdimmen** (Standard an): die LED wird mit der Display-Beleuchtung heller/dunkler und ist **aus, wenn das
  Display aus ist** (Dunkelheit/Nacht). Maximalhelligkeit „Helligkeit (%)“ (Standard 60), Muster „schwach“ = 25 % davon.
* **Beim Einschalten** leuchtet die LED ca. 1 s schwach – Lebenszeichen der Firmware.
* **„LED testen“**: 5 s schnelles Blinken (Verdrahtung prüfen).
* Einstellungen aus Version 0.9.0/0.9.1 werden beim Update übernommen (alte „Bedeutung“ → passende Zeile auf „an“,
  Störungsblitz → Zeile „Störung“ auf „Blitz“).

## Selbstheilung (was das Gerät allein macht)

| Situation | Reaktion |
|---|---|
| MQTT liefert 60 s nichts | Daten neu anfordern |
| 3 min nichts | MQTT neu verbinden |
| 10 min nichts | neu anmelden; danach nur noch alle 10 min anfordern, stündlich neu anmelden |
| WLAN da, aber 60 min **kein** erfolgreicher Verbindungsaufbau **und** auch der Shelly antwortet nicht | Neustart (höchstens 1× pro Stunde) |
| Netz- oder EcoFlow-Aufgabe hängt (kein Lebenszeichen) | Neustart (höchstens 1× pro Stunde). Bis 0.9.15 löste ein Rechenfehler diesen Neustart oft fälschlich aus (erkennbar an „wartet (seit 0 s)“); ab 0.9.16 behoben. Ab 0.9.14 steht vor „Letzte Störung“ in eckigen Klammern Datum, Uhrzeit und Version – ältere Einträge ohne Klammern stammen von einer früheren Version. Ab 0.9.11 steht im Protokoll und unter „Letzte Störung“, **wobei** sie hing (z. B. „Netz-Aufgabe hängt bei: Uhrzeit“) – bitte bei der Fernhilfe mitschicken |
| **Gesundheitswächter (ab 0.9.20):** Arbeitsspeicher dauerhaft unter 20 KB **oder** Webserver antwortet intern nicht | nach 1 min Bericht unter „Letzte Störung“ sichern (übersteht auch Steckerziehen), nach 2 min WLAN neu starten, nach 5 min (Speicher) bzw. 4 min (Webserver) Neustart. Neustart nie in der ersten Stunde nach einem Start |
| **Gesundheitswächter:** WLAN „verbunden“, aber weder Shelly noch EcoFlow kommen durch | nach 2 min Bericht, nach 3 min WLAN neu starten (höchstens alle 30 min). Deswegen allein kein Neustart, der Router oder das Internet kann weg sein |
| Browser verschwindet mitten im Laden (Neuladen, PC schläft, Funkloch) | ab 0.9.23: verwaiste Verbindung nach 10 bis 15 s beenden (bei knappem Speicher nach 3 s); vorher blieb der Speicher bis zu 38 min belegt |
| Shelly verliert einzelne Abfragen | ab 0.9.23: erst nach 3 Fehlschlägen in Folge oder 20 s ohne Wert als E05 melden; Zählung in der Stundenzeile |
| WLAN war länger als 5 min weg (z. B. Nachtabschaltung) | ab 0.9.22 beginnen alle Wartezeiten nach dem Wiederverbinden neu, kein unnötiger Neustart |
| WLAN getrennt | sofort neu verbinden, dann mit wachsenden Pausen (5 bis 60 s); nach 5 min zusätzlich Hotspot; ab 0.9.21 nach 10 min und dann alle 30 min den WLAN-Treiber neu starten (außer jemand benutzt gerade den Hotspot). Im Protokoll steht der Trennungsgrund („WLAN getrennt, Grund 2“) |
| Anzeige-Aufgabe hängt 30 s | Hardware-Watchdog startet neu |
| LCD zeigt Zeichensalat | Neuinitialisierung alle 10 min |
| Neue Firmware stürzt ab | Bootloader startet die alte Version |
| 3 Abstürze in Folge | Abgesicherter Modus (E10), nach 1 h (dann 2, 4 … 24 h) selbst Versuch im Normalbetrieb |
| Zu wenig Arbeitsspeicher mitten in einem Vorgang (ab 0.9.10) | nur dieser Vorgang scheitert (Webanfrage, Shelly-Abfrage, EcoFlow-Verbindung: neuer Versuch in 30 s), Meldung „Zu wenig Speicher“ im Protokoll, **kein Absturz** |
| Zu wenig Arbeitsspeicher für TLS | EcoFlow-Verbindung wird verschoben (alle 30 s neu geprüft) statt mit sicherem Fehlschlag versucht |
| EcoFlow baut TLS auf | Shelly-Abfragen pausieren für diese Sekunden (Speicherspitze) |

**Stundenzeilen im Protokoll lesen (ab 0.9.23):**

```text
I sys    Laufzeit 22 h, freier Speicher 45160 (min 27320, Block 29684)
I netz   -66 dBm; Shelly 880 ok, 12 Wdh, 3 aus (Router ok 2/weg 1); EF neu 1; Web verwaist 4
```

- `min` ist ab 0.9.23 der echte Tiefstwert seit dem Start (auch für Sekundenbruchteile, z. B. beim TLS-Aufbau) und
  fällt deshalb niedriger aus als in älteren Versionen.
- `Wdh`: erst der zweite Versuch klappte. `aus`: beide Versuche scheiterten. `Router ok/weg`: Hat der Router beim ersten
  Ausfall auf ein Ping geantwortet? **ok** spricht für den Shelly oder dessen Empfang, **weg** für das WLAN des PV Monitors.
  Manche Router beantworten kein Ping; dann steht dort immer „weg“.
- `EF neu`: 60 s ohne Daten vom Speicher, neu angefordert. `Web verwaist`: beendete Verbindungen verschwundener Browser.
- `Speicher kurz knapp (…)` nennt den Tiefstwert, offene und verwaiste Webverbindungen und die Bytes, die noch auf
  Bestätigung warten.

## Abgesicherter Modus (E10)

**Was passiert ist:** Das Gerät ist dreimal hintereinander abgestürzt, jedes Mal in der ersten Minute nach dem Start
(Programmfehler, Watchdog). Damit es nicht endlos neu startet, schaltet es in den abgesicherten Modus.

**Was dann läuft:** WLAN, LCD, Taster, Status-LED und das Webinterface. **EcoFlow und Shelly werden nicht abgefragt**,
deshalb zeigt das LCD keine Werte, sondern „3 Abstürze in Folge / Nur Webinterface läuft“ und die Adresse.
Einstellungen, Tageswerte und Archiv bleiben unverändert.

**Was es von selbst tut:** Nach **1 Stunde** startet es selbst im Normalbetrieb neu. Ist die Ursache vorbei (z. B. ein
kurzer Server- oder Netzfehler), läuft es danach normal. Kommt der Fehler wieder, folgen drei kurze Abstürze und erneut der
abgesicherte Modus. Die Wartezeit verdoppelt sich dann (2 h, 4 h, … höchstens 24 h). Nach 6 h stabilem Normalbetrieb
oder einem Stromausfall beginnt sie wieder bei 1 h.

**Was Sie tun können (Webinterface, Übersicht – oben steht eine rote Karte mit dieser Erklärung):**

1. **Protokoll herunterladen** und dem Entwickler schicken. In der roten Karte und unter Diagnose → „Letzter Absturz“
   steht ein **Absturzbericht**: wie lange das Gerät lief, wie viel Arbeitsspeicher frei war und was jede Aufgabe gerade
   tat, z. B. `EcoFlow: Anmeldung (HTTPS) (2 s); Web: /api/status (0 s)`. Daran erkennt man die Ursache.
2. **„Normal neu starten“** drücken. Das löscht den Absturzzähler und startet normal.
3. Stecker ziehen und wieder einstecken wirkt genauso.
4. Hilft das nicht: neuere Firmware einspielen (Einstellungen → Update) oder Werkseinstellungen.

Die Spuren für den Absturzbericht liegen im RTC-Speicher, nicht im Flash (kein Verschleiß). Dieser Speicher übersteht
einen Absturz, aber keinen Stromausfall. Nach einem Absturz wird der Bericht einmal als „Letzte Störung“ in den Flash
geschrieben (über die Schreibbremse) und steht im Protokoll.

## EcoFlow nicht erreichbar

Ab 0.9.8 nennt die Diagnose die **genaue Ursache** statt nur „nicht erreichbar“:

| Meldung | Bedeutung | Was tun |
|---|---|---|
| Servername nicht auflösbar (DNS) | Der Router kann `api-e.ecoflow.com` nicht auflösen | Internet am Router prüfen, Router neu starten |
| keine Verbindung zum Server (Port 443) | Name bekannt, aber keine Verbindung | Internet, Firewall/Kindersicherung im Router |
| Server-Zertifikat nicht bestätigt | TLS-Prüfung schlägt fehl | Firmware aktuell halten (Zertifikatsliste); Protokoll schicken |
| zu wenig freier Speicher für TLS / Warte auf freien Speicher | Für die verschlüsselte Verbindung fehlt zusammenhängender Arbeitsspeicher (ca. 17 KB am Stück, 40 KB frei) | Protokoll schicken (Diagnose → Freier Arbeitsspeicher). Das Gerät versucht es alle 30 s neu |
| TLS-Fehler -0x…. | anderer TLS-Fehler (Code aus mbedTLS) | Protokoll schicken |
| Server antwortet nicht (Zeitüberschreitung) | Verbindung steht, Antwort bleibt aus | meist vorübergehend; wartet von selbst |
| EcoFlow-Server antwortet fehlerhaft (HTTP …) | Server erreichbar, lehnt aber ab | ggf. Server-Einstellung (Experte) prüfen |

Der EcoFlow-Server (Experte) kann nur ein Name unter `ecoflow.com` sein. Ein leerer oder fremder Eintrag, z. B. aus einer
alten Sicherung, wird automatisch auf `api-e.ecoflow.com` zurückgesetzt.

## Werkseinstellungen

Taste **15 s** halten (Countdown auf dem LCD, Loslassen bricht ab) **oder** Webinterface → Diagnose →
Werkseinstellungen. Löscht WLAN, Passwörter, Schlüssel, Einstellungen, Tageswerte und die MQTT-Client-ID.
**Vor jeder Weitergabe des Geräts durchführen.**

Webpasswort vergessen → nur über Werkseinstellungen (absichtlich, keine Hintertür).

**Angemeldet bleiben** (ab 0.9.15): Beim Anmelden „Angemeldet bleiben (30 Tage)“ einschalten – dann fragt dieser
Browser 30 Tage lang nicht nach dem Passwort, auch nach einem Neustart des Geräts. Danach einmal neu anmelden. Handy
verloren oder Gerät weitergegeben: **Einstellungen → Webpasswort → „Überall abmelden“** (oder Passwort ändern).
Höchstens 4 Geräte gleichzeitig; ein fünftes verdrängt das am frühesten ablaufende.

## Shelly hängt ab und zu

Diagnose (Expertenmodus) → **Shelly-Verbindung**: Antwortzeit, Fehlschläge in Folge, Wiederholungen. Das Gerät
wiederholt abgebrochene Antworten einmal und macht nach Fehlern steigende Pausen (bis 60 s); die Anzeige nimmt
solange den EcoFlow-Netzwert. Wenn es oft passiert: Abfrage unter Einstellungen → Shelly → Feineinstellungen auf 5 s,
feste IP im Router, WLAN-Empfang des Shelly prüfen (Shelly-App). Ausführlich: [Shelly.md](Shelly.md).

## Daten löschen

Webinterface → Diagnose → **Daten löschen**: Tageskurven, Tageswerte/Monate/Jahre im Archiv, heutige Werte mit
31-Tage-Liste oder alles. Einstellungen und Zugangsdaten bleiben. Zur Sicherheit muss man „LÖSCHEN“ eintippen. Vorher
am besten **Archiv sichern**. Einzelheiten: [Datenhaltung.md](Datenhaltung.md#daten-löschen-ab-096).

## Simulation (Ausprobieren ohne echte Anlage)

Diagnose → Expertenmodus → **Simulation**. Solange oben der lila Hinweis steht, sind **alle Werte erfunden** und es
wird nichts gespeichert. Sieht das Gerät „komisch“ aus (Werte passen nicht zur App): zuerst prüfen, ob die
Simulation läuft → „Beenden“. Nach einem Neustart ist sie immer aus. Ab 0.9.9 läuft sie in einer eigenen Aufgabe und
geht deshalb **immer**: auch wenn EcoFlow oder Shelly gerade nicht erreichbar sind oder hängen, und auch im
abgesicherten Modus (E10). Ausführlich: [Simulation.md](Simulation.md).

## Sichern / Wiederherstellen

Diagnose → Sichern und Wiederherstellen:

| Was | Datei | Inhalt |
|---|---|---|
| Einstellungen sichern | `pv-monitor-sicherung.json` | **alle** Einstellungen, **ohne** Passwörter/Schlüssel/E-Mail (geprüft per Rundlauftest) |
| Archiv sichern | `pv-monitor-archiv-JJJJMMTT.bin` | Tageswerte, Monate, Jahre, Tageskurven |

Beim Einspielen der Einstellungen bleibt das aktuelle WLAN unverändert; EcoFlow-Zugangsdaten und ggf.
Shelly-Passwort danach neu eingeben. Nach Werkseinstellungen geht das schon im Einrichtungsassistenten (Schritt 3,
„Sie haben eine Sicherung?“). Beim Einspielen des Archivs werden gleichnamige Tage/Monate ersetzt, alles andere bleibt.
Jede Datei darin hat eine Prüfsumme. Eine beschädigte Datei wird abgelehnt.

## Datenspeicher und Verlauf

Webinterface → Verlauf → ganz unten „Datenspeicher“ sowie Diagnose → „Datenarchiv“.

| Anzeige | Bedeutung | Was tun |
|---|---|---|
| „bereit“ | Archiv läuft | nichts |
| „aus – Datenbereich fehlt“ | Firmware ab 0.9.4 nur per Webinterface eingespielt | einmal per USB flashen, siehe [Flashen.md](Flashen.md) |
| „gebremst N“ bei den Schreibvorgängen | Schreibbremse hat zugeschlagen, Programmfehler | Protokoll herunterladen und an den Entwickler schicken; das Gerät schützt den Flash bis dahin selbst |
| Belegung über 60 % | ältere Tageskurven werden gelöscht (mindestens 7 bleiben) | nichts |
| Belegung über 75 % | normal erst nach ca. 8 Jahren; ältestes Jahr der Tageswerte wird gelöscht, Monate und Jahre bleiben | vorher „Archiv sichern“, wenn gewünscht |
| „Archiv voll – Schreiben übersprungen“ im Protokoll | sollte nie vorkommen | Protokoll an den Entwickler; das Gerät läuft normal weiter |

Der Flash ist auf 10 Jahre Dauerbetrieb ausgelegt, auch wenn ein Fehler dauernd schreiben wollte (Rechnung:
[Datenhaltung.md](Datenhaltung.md)). Empfehlung: **einmal im Jahr „Archiv sichern“** auf dem PC ablegen.

## Webinterface reagiert langsam

**Verbindungs-Lämpchen oben rechts** (ab 0.9.11, neben der Versionsnummer):

| Lämpchen | Bedeutung |
|---|---|
| grün, blinkt kurz bei jeder neuen Abfrage | verbunden, Werte sind live |
| gelb | verbunden, aber die letzten Antworten kamen verspätet |
| grau | pausiert (Tab im Hintergrund) – lädt weiter, sobald die Seite wieder sichtbar ist |
| rot, Text „getrennt“ | keine Antwort vom Gerät (WLAN weg, Gerät startet neu) |


Ab 0.9.5 bedient der Webserver mehrere Geräte gleichzeitig (Handy und PC). Langsame Vorgänge laufen im Hintergrund.

1. Steht oben „Verbindung unterbrochen …“: Die Seite versucht es selbst weiter. Meist ist kurz das WLAN schwach
   (Diagnose → WLAN-Bewertung, ggf. Abschnitt „Schwaches WLAN“).
2. Seite neu laden. Ein Neustart des Geräts sollte nicht mehr nötig sein.
3. Wenn doch: vorher Diagnose → **Protokoll herunterladen** und an den Entwickler schicken (zeigt freien Speicher
   und Neustartgründe).

## Welche Seite zeigt das Display gerade?

Übersicht → Display am Gerät: Über dem Bild steht z. B. „Live-Bild des LCD – Seite 3: Groß: Akkustand mit Balken“. Die
Nummer ist die Position in **Einstellungen → Anzeige → Seiten und Reihenfolge**. „Vorschau“ heißt: eine Seite, die nicht
in der Folge steht, wurde mit den Pfeilen zur Ansicht geholt. Bei Störungen wechselt das Display zwischen
„Störungsmeldung“ und der Seite.

## Display blättert nicht mehr von selbst

Nach dem Blättern von Hand (Taster oder Pfeile im Webinterface) hält das Display kurz an. Wie lange, steht unter
**Einstellungen → Anzeige → „Nach dem Blättern von Hand“** (30 s bis 15 min, oder „anhalten“). In der Übersicht steht
unter dem Display-Bild „Automatisches Blättern pausiert – weiter in m:ss“ bzw. „angehalten“, daneben der Knopf
**„Weiter blättern“**. Automatisch geblättert wird nur, wenn unter „Automatisch weiterblättern alle … Sekunden“ mehr als
0 steht und mehr als eine Seite gewählt ist.

## Lichtsensor im Dunkeln

Der Messeingang des ESP32-C3 kann nur bis ca. 2,9 V messen. Im Dunkeln liegt der Sensor darüber. Deshalb nutzt
die Firmware ab 0.9.5 automatisch einen zweiten Messbereich mit dem eingebauten Widerstand des Chips („Dunkelbereich
erweitern“, Einstellungen → Helligkeit, im Expertenmodus).

| Anzeige bei „Dunkelbereich erweitern“ | Bedeutung |
|---|---|
| wird geprüft | braucht einmal Dämmer- oder Abendlicht (ca. 5–20 Lux), um sich einzumessen |
| wirkt – interner Widerstand ca. 45 kΩ | alles gut; jetzt sind auch 0,1–3 Lux unterscheidbar |
| wirkt bei diesem Chip nicht | es wird wie bisher gemessen; dunkler als ca. 1 Lux ist dann nicht unterscheidbar |

Nach dem Einmessen die Schwellen neu mit „Jetzt-Wert übernehmen“ setzen (die Lux-Werte im Dunkeln werden genauer
und damit kleiner). Hinweise für einen besseren Sensor bei einem späteren Neubau: [Hardware_Rev2_Ideen.md](Hardware_Rev2_Ideen.md).

## Täglicher Neustart (ab 0.9.18, Standard aus; zuverlässig ab 0.9.19)

Unter **Diagnose → System → Täglicher Neustart** lässt sich eine Uhrzeit wählen (z. B. 03:00 Uhr). Das Gerät startet
dann jede Nacht 30 s nach dieser vollen Stunde neu. Vorher sichert es Tageswerte und Verlauf wie bei jedem gewollten
Neustart; es fehlen nur die ca. 20–30 s des Neustarts, im 5-Minuten-Verlauf ist das nicht zu sehen. Danach meldet es sich
neu bei EcoFlow an (einmal pro Nacht, unkritisch).

* **Nötig ist das nicht.** Die Messung mit 0.9.17 (5 h am Stück, stündliche Werte im Protokoll) zeigte freien
  Arbeitsspeicher ohne Abwärtstrend und einen gleichbleibend großen freien Block; der 30-Tage-Dauerlauf (S1) steht noch aus. Der Neustart ist eine zusätzliche Absicherung gegen unbekannte, sehr langsame
  Fehler (z. B. in Bibliotheken).
* Er gibt Arbeitsspeicher frei, den ein solcher Fehler verloren hätte, und setzt die Zerstückelung des Speichers zurück.
  Ohne solchen Fehler bringt er nichts.
* Er läuft nicht während eines Updates, einer Simulation, ohne gültige Uhrzeit und nicht in den ersten 5 min nach einem
  Start (bis 0.9.18 waren es 2 h: Nach einem Update am Abend fiel der Neustart dann aus). Er steht nicht unter „Letzte Störung“; „Letzter Neustart“ zeigt „Täglicher Neustart (geplant)“, im Protokoll
  steht „Täglicher Neustart (03:00 Uhr eingestellt)“. Fällt er aus, steht dort ab 0.9.19 „Täglicher Neustart übersprungen“ mit Grund. „Starts gesamt“ steigt dadurch um 1 pro Tag.
* Bei der Fehlersuche (Dauerlauf, Phase 5) besser ausschalten, damit echte Neustarts auffallen.

## Regelmäßige Kontrolle (optional, z. B. halbjährlich)

* Diagnose: „Letzter Neustart“ sollte „Einschalten“, „auf Anforderung“ oder (wenn eingeschaltet) „Täglicher Neustart (geplant)“ sein; „Unterspannung“ → Netzteil/Kabel tauschen.
* Freier Speicher (min) stabil, kein Abwärtstrend.
* Gelegentlich App-Werte mit dem Display vergleichen.
