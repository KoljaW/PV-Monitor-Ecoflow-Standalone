# Phase 2 – WLAN, Webinterface, Speichern und Update

**Ziel:** Das Gerät ist im WLAN, das Webinterface ist mit Passwort geschützt, Einstellungen überstehen einen
Stromausfall, und ein Firmware-Update über das Webinterface funktioniert – **einschließlich** der automatischen
Rückkehr zur alten Version, wenn die neue abstürzt.

**Voraussetzung:** [Phase 1](Phase1_Hardware_Demo.md) abgeschlossen.

**Sie brauchen:** Handy (oder Laptop mit WLAN), den Namen und das Passwort Ihres **2,4-GHz**-WLANs, den PC mit VS Code.

---

## Teil A: Normale Firmware aufspielen (per USB)

Bisher lief die Demo-Firmware. Jetzt kommt die normale. Ihre Einstellungen bleiben dabei erhalten
(bis jetzt sind ohnehin keine gespeichert).

1. Gerät per USB mit dem PC verbinden.
2. VS Code → PlatformIO-Symbol → **PROJECT TASKS → esp32c3 → General → Upload**.
3. Warten auf `[SUCCESS]`.
4. **esp32c3 → General → Monitor** öffnen, RESET drücken.

> **Erwartet** im Monitor:
> ```
> +0s I sys    PV Monitor 0.9.0, Start #…, Grund: …, Partition app0
> +0s I cfg    Keine Einstellungen gefunden - Einrichtung nötig
> +0s I lcd    LCD an Adresse 0x27
> … I wifi   Hotspot PV-Monitor-A1B2 geöffnet (Ersteinrichtung)
> ```
> **Auf dem LCD** stehen dauerhaft die Hotspot-Daten, z. B.:
> ```
> Einrichtung: WLAN
> PV-Monitor-A1B2
> Passwort: k7mq2xpr
> dann 192.168.4.1
> ```
> Den Hotspot-Namen und das Passwort notieren (das Passwort wird bei jedem Start neu ausgewürfelt).

Den Monitor können Sie offen lassen – er zeigt während der Einrichtung mit, was passiert.

---

## Teil B: Einrichtung über den Hotspot

### B1. Mit dem Hotspot verbinden

1. Am Handy: **Einstellungen → WLAN**.
2. In der Liste **PV-Monitor-A1B2** (Ihr Name vom LCD) antippen.
3. Das Passwort vom LCD eingeben (Groß-/Kleinschreibung beachten).
4. Das Handy meldet evtl. „Kein Internet“ → **„Verbunden bleiben“** / „Trotzdem verwenden“ wählen.

> **Erwartet:** Nach einigen Sekunden öffnet sich auf dem Handy von selbst die Seite **„PV Monitor“**
> mit „1. WLAN wählen“.
>
> **Wenn nicht:** Im Browser des Handys `http://192.168.4.1` eintippen (**http**, nicht https).
> Öffnet sich trotzdem nichts: Mobile Daten am Handy kurz ausschalten und erneut versuchen.

### B2. Schritt 1 – WLAN wählen

1. Nach ein paar Sekunden erscheint eine Liste der WLANs in der Nähe. Ihr WLAN antippen – der Name wird
   automatisch eingetragen.
   * Steht Ihr WLAN nicht in der Liste: Das Gerät kann nur **2,4 GHz**. Bei FRITZ!Box: **WLAN → Funknetz** –
     2,4 GHz muss aktiv sein. Mit „Neu suchen“ erneut suchen oder den Namen von Hand eintippen.
2. Bei **WLAN-Passwort** Ihr WLAN-Passwort eingeben.
3. **Verbinden** antippen.

> **Erwartet:** Nach 5–20 s die Meldung „Verbunden …“ mit der IP-Adresse. Das LCD zeigt:
> ```
> Im WLAN verbunden.
> Im Browser öffnen:
> pvmonitor.local
> 192.168.178.37
> ```
> IP-Adresse notieren. Im Monitor: `I wifi   Verbunden mit IhrWLAN, IP 192.168.178.37, -55 dBm`.
>
> **Wenn nicht** („Keine Verbindung … Passwort prüfen oder näher an den Router“): Passwort korrigieren und erneut
> „Verbinden“. Der Hotspot bleibt so lange offen.

Die Einrichtung geht auf derselben Seite weiter (das Handy bleibt dafür noch im Hotspot).

### B3. Schritt 2 – Webpasswort vergeben

Das Webpasswort schützt die Einstellungsseite. **Ohne** dieses Passwort kann später niemand im Heimnetz etwas ändern.

1. Ein Passwort mit **mindestens 8 Zeichen** ausdenken und **notieren** (Passwort-Manager oder Papier).
   Es kann **nicht** wiederhergestellt werden – vergessen heißt: Werkseinstellungen.
2. In **Neues Passwort** und **Wiederholen** eintragen → **Speichern**.

> **Erwartet:** Der Wizard springt zu „3. EcoFlow“.

### B4. Schritt 3 – EcoFlow (jetzt noch überspringen)

EcoFlow wird erst in Phase 3 eingerichtet.

1. **Später** antippen.

### B5. Schritt 4 – Shelly (überspringen)

1. **Überspringen** antippen.

### B6. Schritt 5 – Anzeige

1. **Zeichensatz des LCD**: Zunächst „A00“ lassen.
2. Alles andere unverändert lassen → **Fertig**.

> **Erwartet:** Die Übersicht erscheint mit oben den Reitern **Übersicht · Tageswerte · Einstellungen ·
> Diagnose · Abmelden**. Die Werte stehen auf „--“, das ist richtig (noch keine Datenquelle).

### B7. Ab jetzt aus dem Heimnetz

1. Am Handy das WLAN wieder auf Ihr **Heim-WLAN** umstellen (der Hotspot schließt sich nach einigen Minuten von selbst).
2. Im Browser (Handy oder PC im selben Netz) `http://pvmonitor.local` öffnen.
   * Klappt das nicht (manche Android-Handys und ältere Windows-Versionen kennen `.local` nicht): die notierte
     IP eingeben, z. B. `http://192.168.178.37`.
3. Die Anmeldeseite erscheint → Webpasswort eingeben → **Anmelden**. Auf dem eigenen Handy/PC können Sie
   „Angemeldet bleiben (30 Tage)“ einschalten; dann entfällt die Passworteingabe 30 Tage lang.

> **Tipp:** Im Router (FRITZ!Box: **Heimnetz → Netzwerk → Gerät bearbeiten**) für „pvmonitor“ den Haken
> **„Diesem Netzwerkgerät immer die gleiche IPv4-Adresse zuweisen“** setzen.

---

## Teil C: Zeichensatz und Lichtsensor einstellen

### C1. Umlaute prüfen

1. Wenn die Werte noch „--“ zeigen, kommt kein Umlaut vor. Darum zum Prüfen kurz die Simulation einschalten:
   **Diagnose → Expertenmodus an → Karte „Simulation (freies Spiel)“ → Selbst beenden nach: „4 Stunden“ →
   „Simulation starten“.** Oben im Webinterface erscheint ein lila Hinweis „Simulation“.
2. Auf dem LCD bei „Akku“ steht „lädt“ oder „liefert“.

| LCD zeigt | Aktion |
|---|---|
| `lädt` korrekt | nichts tun |
| `l?dt`, `lΣdt` o. ä. | **Einstellungen → Anzeige → Zeichensatz des LCD → A02** → Speichern. Prüfen, ob „lädt“ jetzt korrekt ist. |

Ergebnis (A00 oder A02) in die Protokollvorlage.

### C2. Lichtsensor-Richtung prüfen

1. **Einstellungen → Helligkeit und Lichtsensor**. Oben steht „Jetzt gemessen: **xx Lux** · Sensorspannung **yyyy mV**“.
   Der Wert aktualisiert sich alle paar Sekunden und ist um ca. 2 s geglättet – nach jeder Änderung kurz warten.
2. Hand über den Sensor halten.

| Wert | Aktion |
|---|---|
| **sinkt** deutlich | richtig, nichts tun |
| **steigt** | Haken **„Sensor umgekehrt angeschlossen“** setzen → Speichern → erneut prüfen |
| bleibt stehen / „–“ | Verkabelung GPIO3 prüfen (Phase 1, Stufe 4) |

> Der Lux-Wert ist eine **Schätzung**, keine Messung. Wichtig ist nur die Richtung. Die Schwellen stellen Sie
> am einfachsten mit den Knöpfen **„Jetzt-Wert übernehmen“** ein (siehe C3).

### C3. Ein-/Ausschalten nach Licht einstellen (Kalibrieren)

Ein Fotowiderstand (LDR) misst keine echten Lux, und das eigene Display leuchtet den Sensor im Dunkeln etwas an.
Deshalb stellt man die Schwellen am besten **am Aufstellort** ein – ohne zu rechnen:

1. Raum so dunkel machen, wie die Anzeige **ausgehen** soll (Display läuft dabei noch mit Mindesthelligkeit).
   10 Sekunden warten.
2. Bei **„Aus, wenn dunkler als“** auf **„Jetzt-Wert übernehmen (+20 %)“** drücken.
3. Licht so weit einschalten, wie die Anzeige **wieder angehen** soll. 10 Sekunden warten.
4. Bei **„Wieder an, wenn heller als“** auf **„Jetzt-Wert übernehmen (−20 %)“** drücken.
5. **Speichern**.

> Beispiel aus dem Testaufbau (vor 0.9.5): völlig dunkel ≈ 1 Lux (ca. 2920 mV), schummriges Abendlicht ≈ 6 Lux
> (2230 mV), Taschenlampe direkt davor ≈ 1750 Lux (127 mV). Bei ca. 2920 mV ist der Messeingang des ESP32-C3 am
> Ende. Deshalb sahen „Abendbeleuchtung“ und „ganz dunkel“ beide wie 1 Lux aus.
>
> **Ab 0.9.5** misst das Gerät dort zusätzlich mit dem eingebauten Widerstand des Chips („Dunkelbereich
> erweitern“, automatisch). Es muss sich einmal bei Dämmerlicht einmessen (Expertenmodus → Helligkeit → Sensor
> zeigt „wirkt – interner Widerstand ca. … kΩ“). Danach sind auch 0,1–3 Lux unterscheidbar. Die Schwellen dann
> mit „Jetzt-Wert übernehmen“ **neu** setzen. Der Abstand zwischen „aus“ und „wieder an“ (Hysterese) verhindert
> ständiges Ein/Aus in der Dämmerung.

Weitere Einstellungen in dieser Karte:

| Feld | Bedeutung | Standard |
|---|---|---|
| *(ab 0.9.5 stehen alle folgenden Felder nur im **Expertenmodus**, jeweils mit Erklärung)* | | |
| … und das so lange (bei „aus“) | so lange muss es dunkel sein, bevor die Anzeige ausgeht | 120 s |
| … und das so lange (bei „wieder an“) | so lange muss es hell sein, bevor sie wieder angeht | 2 s |
| Nach Tastendruck im Dunkeln an für / mit Helligkeit | Aufwecken per Taste | 30 s / 20 % |
| Mindest-/Höchsthelligkeit, „bis/ab (Lux)“ | Helligkeitskurve, wenn die Anzeige an ist (auch mit „Jetzt-Wert übernehmen“) | 8–100 %, 5–300 Lux |
| Feineinstellung: Glättung, Übergangsgeschwindigkeit, Änderung ab … % | Ruhe gegen Flackern bzw. wie schnell geregelt wird | 2 s, 40 %/s, 4 % |
| Feineinstellung: Sensor-Kennlinie (Widerstand bei 10 Lux, Gamma, Festwiderstand) | Umrechnung mV → Lux; verschiebt nur die Skala | 15 kΩ, 0,7, 10 kΩ |
| Dunkelbereich erweitern, interner Widerstand (Startwert) | zweiter Messbereich für Dämmerung/Dunkelheit, misst sich selbst nach | Automatisch, 45 kΩ |

> **Tipp:** Ändert sich der Wert bei Licht kaum (z. B. Taschenlampe und Abendlicht ergeben dieselbe Spannung),
> zuerst prüfen, ob die Anzeige schon nachgezogen hat (ein paar Sekunden warten, Seite neu laden). Bleibt es gleich:
> Spannung an GPIO3 mit dem Multimeter messen (Phase 1, Stufe 4) – vermutlich wird dann gar nicht der
> Fotowiderstand beleuchtet (Sensor im Gehäuse abgedeckt?) oder ein Anschluss am Modul ist vertauscht.

---

## Teil D: Speichern über Stromausfall (Lastenheft: Einstellungen bleiben erhalten)

1. Irgendeine Einstellung ändern, z. B. **Einstellungen → Helligkeit → Mindesthelligkeit** auf `12` → **Speichern**.
2. **USB-Stecker ziehen**, 10 Sekunden warten, wieder einstecken.
3. Nach ca. 20 s im Browser die Seite neu laden (es kann nötig sein, sich neu anzumelden).

> **Erwartet:**
> * Das Gerät verbindet sich **ohne Hotspot** direkt mit dem WLAN (LCD zeigt Werte bzw. Demo-Werte).
> * Mindesthelligkeit steht weiterhin auf 12.
> * **Diagnose → Gerät → Letzter Neustart: „Einschalten“**.

Danach Mindesthelligkeit wieder auf `8` zurücksetzen.

---

## Teil E: Sichern und Wiederherstellen

### E1. Sicherung herunterladen

1. **Diagnose → Sichern und Wiederherstellen → Einstellungen sichern**.
2. Die Datei (z. B. `pv-monitor-sicherung.json`) wird im Download-Ordner gespeichert.
3. Datei mit einem Texteditor (Windows: Rechtsklick → Öffnen mit → Editor) öffnen.

> **Erwartet:** Einstellungen wie `"minPct": 8`, aber **kein** WLAN-Passwort, **kein** Webpasswort,
> **keine** Schlüssel. Suchen Sie mit **Strg+F** nach einem Teil Ihres WLAN-Passworts – es darf **nicht** gefunden werden.
> Ergebnis in die Protokollvorlage.

### E2. Wiederherstellen prüfen

1. Eine Einstellung ändern (z. B. Mindesthelligkeit `20`) → Speichern.
2. **Einstellungen einspielen → Datei auswählen** → die eben heruntergeladene Datei → **Wiederherstellen**.

> **Erwartet:** Meldung „Einstellungen wiederhergestellt“. Nach dem Neuladen der Seite steht Mindesthelligkeit wieder auf `8`.
> Das WLAN bleibt verbunden (das WLAN wird beim Wiederherstellen nie verändert).

### E3. Archiv sichern (optional, ab 0.9.5)

1. **Diagnose → Archiv sichern** → Datei `pv-monitor-archiv-….bin`.
2. Zum Prüfen: dieselbe Datei bei **Archiv einspielen** wählen → **Archiv wiederherstellen**.

> **Erwartet:** „Archiv wiederhergestellt (N Dateien)“. Der Verlauf sieht danach genauso aus wie vorher.
> Eine andere Datei (z. B. die .json-Sicherung) wird mit einer klaren Meldung abgelehnt.

---

## Teil F: Simulation – Fehleranzeigen und freies Spiel

Die Simulation ist aus Teil C1 noch an (sonst wie dort beschrieben einschalten). Alles Wissenswerte steht in
[docs/Simulation.md](../Simulation.md).

1. **Diagnose → Simulation → Szenario** wählen → **„Änderungen übernehmen“**. Je Szenario 1–2 min beobachten:

| Szenario | Erwartet auf dem LCD |
|---|---|
| wechselhaft | Werte ändern sich ständig: Wolken ziehen über die Module, im Haus starten Geräte (Wasserkocher, Herd, Waschmaschine …). Alle 10 s steht 1 s lang „** SIMULATION **“ in der ersten Zeile |
| sonniger Tag / Akku voll | viel Sonne, Akku lädt; bei vollem Akku Einspeisung. Die **weiße LED** leuchtet nach der Tipp-Wartezeit (Standard 10 min) |
| Akku fast leer | Akku bei ca. 10 %, „Netzbezug“ übernimmt |
| Störung: EcoFlow-Werte veralten | nach ca. 30 s keine neuen Werte; nach weiteren ca. 1,5 min ein **Sanduhr-Symbol** (= alt) und im Wechsel „Akku meldet sich nicht“ **E04**; nach 5 min „-- seit hh:mm“ |
| Störung: Shelly antwortet nicht | kleiner Hinweis **E05** (Infoseite, Webinterface); der Netzwert kommt dann von EcoFlow |
| Störung: EcoFlow-Zugang abgelehnt | im Wechsel (5 s) „EcoFlow-Zugang abgelehnt. Passwort prüfen“ **E03** |
| Störung: Stream offline | „Akku meldet sich nicht. Stream prüfen“ **E04** im Wechsel |
| Stream als Nebengerät | im Wechsel „Nebengerät gewählt“ **E12**, Sonne und Akku als „--“ |

> Tipp: **Zeitraffer „360-fach“** spielt einen ganzen Tag in 4 Minuten durch – gut, um Tag/Nacht, Tageskurve
> (Verlauf → Tageskurve) und LED-Muster zu sehen. Die simulierte Uhrzeit steht auf der Infoseite des Displays.

2. Zum Schluss Szenario **wechselhaft** wählen → „Änderungen übernehmen“.

---

## Teil G: Firmware-Update über das Webinterface

Ein Update geht ohne USB, also auch später beim Nutzer. Das Gerät hat zwei Speicherplätze (`app0`/`app1`):
Die neue Version kommt in den freien Platz. Erst wenn sie **60 Sekunden stabil** läuft, wird sie als gut markiert.
Stürzt sie vorher ab, startet automatisch wieder die alte Version.

> **Grenze:** Ein Update über das Webinterface tauscht nur die Firmware. Die **Speicheraufteilung** (Partitionstabelle)
> ändert sich nur beim Flashen per USB. Einmal nötig war das für Version 0.9.4 (Datenarchiv), siehe
> [Flashen.md](../Flashen.md). Ohne USB-Flashen läuft das Gerät trotzdem, nur der Verlauf bleibt aus.

### G1. Update-Datei besorgen

**Weg A – selbst bauen (empfohlen, immer der neueste Stand):**

1. In VS Code den neuesten Stand holen: links **Quellcodeverwaltung** (Verzweigungs-Symbol) → **…** → **Pull**
   (oder im Terminal `git pull`).
2. VS Code → PlatformIO → **esp32c3 → General → Build** → `[SUCCESS]`.
   Wichtig: **esp32c3**, nicht `esp32c3_demo`.
3. Die Datei liegt jetzt unter `C:\PV-Monitor\.pio\build\esp32c3\firmware.bin`.
   (Im Explorer: Ordner `.pio` ist evtl. versteckt → im Explorer **Ansicht → Einblenden → Ausgeblendete Elemente**.)

**Weg B – fertig von GitHub (ohne PlatformIO):**

1. Im Browser beim GitHub-Projekt anmelden → Reiter **Actions** → oben den neuesten grünen Lauf „CI“ auf `main`
   anklicken.
2. Ganz unten unter **Artifacts** auf **firmware** klicken → `firmware.zip` wird heruntergeladen.
3. ZIP entpacken. Darin: `esp32c3/firmware.bin` (normale Firmware) und `esp32c3_demo/firmware.bin`.
   Für das Update **`esp32c3/firmware.bin`** nehmen. (GitHub hält diese Dateien 90 Tage bereit.)

> **Demo → normale Firmware:** Ein Update behält alle Einstellungen (WLAN, Zugangsdaten, Helligkeit …). Die
> Simulation wird **nie** gespeichert: Nach dem Update (= Neustart) ist sie aus. Der einzige Unterschied der beiden
> Firmware-Dateien: Die Demo-Firmware schaltet die Simulation bei jedem Start ein.

### G2. Normales Update

1. Webinterface → **Diagnose → Gerät**: Notieren Sie die Zeile **Version**, z. B. `0.9.0 (app0)`.
2. **Diagnose → Update → Datei auswählen** → `firmware.bin` aus G1 → **Update starten**.
3. Warten (ca. 30 s Upload).

> **Erwartet:** „Update erfolgreich. Das Gerät startet neu (ca. 20 s).“ Das LCD zeigt kurz „PV Monitor … startet“.
> Nach dem Neuladen der Seite (ggf. neu anmelden) unter **Diagnose → Gerät**:
> * in den ersten 60 s: `0.9.0 (app1, auf Probe)`
> * danach: `0.9.0 (app1)` ← „auf Probe“ ist verschwunden
>
> Im seriellen Monitor (falls angeschlossen): `Neue Firmware 0.9.0 als gut markiert`.
>
> **Wenn nicht:**
>
> | Meldung | Lösung |
> |---|---|
> | „Datei ungültig …“ | Falsche Datei (z. B. `bootloader.bin` oder `firmware.elf`). Es muss `firmware.bin` sein. |
> | Upload bricht ab | WLAN schwach? Handy/PC näher an den Router; noch einmal versuchen. Die alte Version läuft weiter. |

### G3. Defektes Update – Rückkehr zur alten Version prüfen

Für diesen Test gibt es eine **absichtlich defekte** Firmware: Sie stürzt 10 Sekunden nach dem Start ab.

> ⚠️ **Die Absturztest-Firmware NUR über das Webinterface einspielen, NIE per USB (Upload)!**
> Per USB gibt es keine alte Version, zu der das Gerät zurückkehren kann – es würde dann ständig abstürzen.
> (Falls es doch passiert: einfach per USB die normale Firmware `esp32c3` aufspielen, siehe Teil A.)

1. VS Code → PlatformIO → **esp32c3_absturztest → General → Build** (nur **Build**, **nicht** Upload!).
2. Datei: `C:\PV-Monitor\.pio\build\esp32c3_absturztest\firmware.bin`.
3. Webinterface → **Diagnose → Gerät**: Version notieren, z. B. `0.9.0 (app1)`.
4. **Diagnose → Update → Datei auswählen** → die Absturztest-Datei (aus dem Ordner `esp32c3_absturztest`!) → **Update starten**.

> **Erwartet:**
> 1. „Update erfolgreich …“, Neustart.
> 2. Ca. 10 s nach dem Start stürzt die Testversion ab (Im Monitor: `abort() was called …`, danach `Rebooting…`).
> 3. Das Gerät startet erneut – jetzt **mit der alten Version**.
> 4. Webinterface → Diagnose → Gerät:
>    * **Version: `0.9.0 (app1)`** – also **nicht** „0.9.0-ABSTURZ“, und derselbe Platz wie vorher.
>    * **Letzter Neustart: „Absturz (Panic)“**.
>
> Das Gerät funktioniert danach ganz normal weiter.
>
> **Wenn** die Version `0.9.0-ABSTURZ` angezeigt wird und das Gerät alle paar Sekunden neu startet: Die Rückkehr
> hat nicht funktioniert. Bitte das Protokoll aus dem seriellen Monitor kopieren (alles markieren, Rechtsklick →
> Kopieren), mir schicken und per USB die normale Firmware aufspielen (Teil A).

Ergebnis in die Protokollvorlage.

### G4. Stromausfall während des Updates (optional, aber empfohlen)

1. Update mit der **normalen** `firmware.bin` (G1) starten.
2. Während der Upload läuft (nach etwa 10 s), den **USB-Stecker ziehen**. 10 s warten, wieder einstecken.

> **Erwartet:** Das Gerät startet mit der bisherigen Version und funktioniert normal. Ein halb übertragenes
> Update wird nie gestartet.

---

## Teil H: Simulation beenden

1. Ist oben noch der lila Hinweis „Simulation“ zu sehen: dort auf **„Beenden“** tippen. (Nach dem Update in Teil G
   ist sie schon aus.)

> **Erwartet:** Das LCD zeigt „--“ (noch keine Datenquelle). Das ist bis Phase 3 richtig. Die simulierten
> Tageswerte und Kurven sind verworfen; im Verlauf ist nichts davon gespeichert.

---

## Abschluss-Checkliste Phase 2

- [ ] Normale Firmware per USB aufgespielt
- [ ] WLAN über den Hotspot eingerichtet, `pvmonitor.local` oder IP funktioniert
- [ ] Webpasswort vergeben und notiert, Anmeldung klappt
- [ ] Zeichensatz (A00/A02) und Lichtsensor-Richtung eingestellt
- [ ] Einstellung überlebt Stecker ziehen; „Letzter Neustart: Einschalten“
- [ ] Sicherung enthält **keine** Passwörter; Wiederherstellen funktioniert
- [ ] Simulations-Szenarien angesehen
- [ ] Normales Update: „auf Probe“ verschwindet nach 60 s
- [ ] **Absturztest per Webinterface: Gerät kehrt zur alten Version zurück**
- [ ] Optional: Stecker ziehen während des Updates überstanden
- [ ] Simulation beendet
- [ ] Alles in der [Protokollvorlage](Protokollvorlage.md) eingetragen

Weiter mit [Phase 3](Phase3_EcoFlow_Geraet.md).
