# Phase 5 – Fehlertests und Dauerlauf

**Ziel:** Alle Abnahmetests aus dem Lastenheft (Kapitel 12) sind durchgeführt und dokumentiert, und das Gerät
läuft **30 Tage** ohne Eingriff (Anforderung S1).

**Voraussetzung:** [Phase 4](Phase4_Shelly_Berechnung.md) abgeschlossen. EcoFlow und (falls vorhanden) Shelly sind
eingerichtet und „verbunden“.

Einige Tests haben Sie in früheren Phasen schon gemacht – dann reicht hier ein Haken mit Verweis. Tragen Sie für
jeden Test **Datum, Ergebnis (ok / nicht ok) und Auffälligkeiten** in die [Protokollvorlage](Protokollvorlage.md) ein.

---

## Übersicht der Abnahmetests

| Nr. | Test (Lastenheft 12) | Wo beschrieben |
|---|---|---|
| T1 | Vergleich mit der EcoFlow-App über einen sonnigen Tag | Teil A |
| T2 | Router 30 Minuten aus | Teil B |
| T3 | Stecker ziehen, auch während des Speicherns | Teil C |
| T4 | Internet aus, WLAN an → Shelly-Wert läuft weiter | Phase 4, D3 (wiederholen, falls schon länger her) |
| T5 | Shelly aus / Stream offline → nur betroffene Werte fehlen | Teil D |
| T6 | Falsches EcoFlow-Passwort → klare Meldung, keine Login-Schleife | Teil E |
| T7 | Defektes Update → Rückfall auf die alte Version | Phase 2, G3 (mit der aktuellen Version wiederholen) |
| T8 | EcoFlow-App und Home Assistant parallel | Phase 3, D3 |
| T9 | Raum hell, dämmrig, dunkel → Dimmen ohne Flackern | Teil F |
| T10 | Ältere Testperson: in 5 s ablesen | Teil G |
| T11 | Einrichtung mit Kurzanleitung unter 10 min | Teil H |
| T12 | Dauerlauf 30 Tage | Teil I |

---

## Teil A (T1): Vergleich über einen sonnigen Tag

1. Einen sonnigen Tag wählen, an dem Sie öfter zu Hause sind.
2. **5-mal über den Tag verteilt** (z. B. 9, 11, 13, 15, 18 Uhr) bei **ruhiger Last** (keine Waschmaschine,
   kein Wasserkocher gerade an) gleichzeitig ablesen und notieren:

| Uhrzeit | Sonne LCD | Sonne App | Akku % LCD | Akku % App | Haus LCD | Haus App | Netz LCD | Netz App/Shelly |
|---|---|---|---|---|---|---|---|---|
| 09:00 | | | | | | | | |

3. **Bewertung:** Abweichung je Wert höchstens **5 % oder 20 W** (das Größere gilt).
   Beispiele: App 600 W → 5 % sind 30 W (mehr als 20 W) → erlaubt 570–630 W.
   App 200 W → 5 % sind nur 10 W, also gelten 20 W → erlaubt 180–220 W.

> Kleine Abweichungen sind normal, weil App und Gerät nicht im selben Moment abfragen. Vergleichen Sie im Zweifel
> zwei-, dreimal kurz hintereinander.

---

## Teil B (T2): Router 30 Minuten aus

1. Uhrzeit notieren. **Router ausschalten** (Netzstecker ziehen).
2. Beobachten und notieren:

> **Erwartet:**
> | Zeit nach Abschalten | LCD |
> |---|---|
> | ca. 30 s | Im Wechsel: „Kein WLAN. Bitte Router prüfen. Ich versuche weiter“ **E01** |
> | 90 s | Sanduhr vor den Werten |
> | 5 min | „-- seit hh:mm“; das Gerät öffnet zusätzlich den Hotspot `PV-Monitor-XXXX` |
> | bis 30 min | unverändert, **kein** Neustart, Anzeige bleibt ruhig |

3. Nach 30 min Router wieder einschalten. Warten, bis der Router komplett hochgefahren ist (2–5 min).

> **Erwartet:** Ohne Zutun verbindet sich das Gerät wieder (spätestens ca. 1 min nachdem das WLAN da ist),
> die Meldung verschwindet, die Werte werden aktuell, der Hotspot schließt sich.
> **Diagnose → Gerät:** Laufzeit läuft weiter (kein Neustart), Starts gesamt unverändert.

---

## Teil C (T3): Stecker ziehen – auch während des Speicherns

### C1. Normal

1. USB-Stecker ziehen, 10 s warten, einstecken.

> **Erwartet:** Start, nach ≤ 60 s Werte. Einstellungen unverändert. **Letzter Neustart: „Einschalten“**.

### C2. Während des Speicherns (5 Durchgänge)

1. **Einstellungen → Helligkeit → Mindesthelligkeit** ändern (z. B. abwechselnd 8 und 9).
2. **Speichern** antippen und **sofort** (innerhalb 1 s) den USB-Stecker ziehen. Am besten zu zweit.
3. Einstecken, warten, anmelden.
4. 5-mal wiederholen.

> **Erwartet** bei jedem Durchgang:
> * Das Gerät startet normal (kein Hotspot, kein abgesicherter Modus).
> * Mindesthelligkeit hat **entweder den alten oder den neuen** Wert – nie Unsinn.
> * Alle anderen Einstellungen (WLAN, EcoFlow, Shelly) sind erhalten.

### C3. Kurz nach Mitternacht (Tageswerte)

Optional: Stecker um ca. 00:05 Uhr ziehen und wieder einstecken. **Tageswerte → Letzte Tage**: Der Vortag ist vorhanden.

---

## Teil D (T5): Shelly aus / Stream offline

### D1. Shelly aus

Siehe Phase 4, D1. Kurz wiederholen.

> **Erwartet:** Nur der Netzwert ist betroffen (Sanduhr/„--“ bzw. Ersatz durch den EcoFlow-Wert), Hinweis E05,
> **keine** Vollbildmeldung. Sonne/Akku/Haus laufen normal.

### D2. Stream offline

1. Die Stream vom WLAN trennen – je nach Möglichkeit:
   * in der EcoFlow-App die WLAN-Verbindung der Stream trennen, **oder**
   * am Router der Stream das Internet sperren (Kindersicherung → Gerät der Stream → „gesperrt“).
2. 10 Minuten beobachten.

> **Erwartet:**
> * Nach einigen Minuten Meldung **„Akku meldet sich nicht. Speicher prüfen“ E04** im Wechsel mit den Werten.
> * EcoFlow-Werte mit Sanduhr, später „-- seit hh:mm“.
> * Der **Shelly-Netzwert** bleibt aktuell.
> * Kein Neustart des PV Monitors.
3. Stream wieder verbinden → Meldung verschwindet, Werte kommen wieder.

---

## Teil E (T6): Falsches EcoFlow-Passwort / falscher Schlüssel

1. Vorher die richtigen Zugangsdaten bereithalten (Sie müssen sie danach neu eintippen).
2. **Einstellungen → EcoFlow**: einen falschen Secret Key (bzw. ein falsches Passwort) eintragen → **Speichern**.
3. Beobachten (LCD, **Übersicht → Verbindungen**, ggf. Diagnose → Protokoll herunterladen).

> **Erwartet:**
> * Meldung **„EcoFlow-Zugang abgelehnt. Passwort prüfen“ E03** im Wechsel.
> * Im Protokoll: `Login abgelehnt …, Versuch 1 von 3` bzw. `Open API: Schlüssel abgelehnt, Versuch 1 von 3`,
>   dann Versuch 2 und 3 mit **zunehmenden Pausen** – danach **keine weiteren Versuche für 6 Stunden**.
> * Also **keine** Login-Schleife, das EcoFlow-Konto wird nicht gesperrt.
> * Das Protokoll enthält **nicht** das falsche Passwort/den Schlüssel (mit Strg+F prüfen).
4. Richtige Zugangsdaten eintragen → Speichern.

> **Erwartet:** Die Sperre ist sofort aufgehoben, nach kurzer Zeit „verbunden“.

---

## Teil F (T9): Hell, dämmrig, dunkel

Das Gerät steht dafür am besten schon am späteren Aufstellort (oder in einem ähnlichen Raum).

| Situation | Erwartet | ok? |
|---|---|---|
| Tageslicht, Sonne im Raum | Beleuchtung hell, gut lesbar | |
| Abends mit Deckenlampe | mittel, gut lesbar, nicht blendend | |
| Dämmerung / nur kleine Lampe | gedämpft, noch lesbar | |
| Raum dunkel | nach ca. 2 min aus | |
| Licht wird eingeschaltet | geht nach kurzer Zeit (wenige Sekunden) wieder an | |
| Licht schwankt (Person läuft vorbei, Wolken) | **kein Flackern**, kein ständiges Hoch/Runter | |
| Im Dunkeln Taster kurz drücken | 30 s gedämpft an (einstellbar) | |

Passt etwas nicht, **Einstellungen → Helligkeit und Lichtsensor** anpassen:

| Problem | Einstellung |
|---|---|
| tagsüber zu dunkel | „Höchsthelligkeit“ ↑ oder „Höchsthelligkeit ab (Lux)“ ↓ |
| abends zu hell/blendend | „Mindesthelligkeit“ ↓ oder „Mindesthelligkeit bis (Lux)“ ↑ |
| geht zu früh aus | „Aus, wenn dunkler als“ ↓ oder dessen Wartezeit ↑ |
| geht nachts nicht aus | im dunklen Raum bei „Aus, wenn dunkler als“ **„Jetzt-Wert übernehmen“** drücken, Speichern |
| geht morgens zu spät / zu früh wieder an | „Wieder an, wenn heller als“ (ebenfalls per „Jetzt-Wert übernehmen“) |
| geht in der Dämmerung ständig an und aus | Abstand zwischen „aus“ und „wieder an“ vergrößern, Wartezeiten ↑ |
| Helligkeit „pumpt“ | Feineinstellung: Glättung ↑, „Helligkeit erst ändern ab“ ↑ |
| soll nachts unabhängig vom Licht aus sein | „Zusätzlich Nachtzeit nach Uhr“ anhaken und Zeiten eintragen |

---

## Teil G (T10): Ältere Testperson

1. Eine Person bitten, die das Gerät **nicht** kennt (idealerweise im Alter der späteren Nutzer).
2. Gerät zeigen, **nichts erklären**. Stoppuhr starten.
3. Zwei Fragen stellen:
   * „Liefert die Sonne gerade Strom?“
   * „Wird gerade Strom gekauft (aus dem Netz bezogen)?“

> **Erwartet:** Beide Antworten richtig innerhalb von **5 Sekunden**.

4. Danach fragen: Was war schwer zu lesen? Was war unklar? → notieren (z. B. Schrift zu klein, Wort unverständlich,
   Blickwinkel). Das ist sehr wertvoll für die Feinabstimmung.

---

## Teil H (T11): Einrichtung mit Kurzanleitung unter 10 Minuten

Probe der späteren Installation.

1. **Vorher:** Sicherung herunterladen (Diagnose → Sichern). Alle Zugangsdaten bereitlegen (WLAN, EcoFlow-Schlüssel,
   Seriennummer, Shelly-IP und -Passwort). [Installation.md](../Installation.md) ausdrucken oder öffnen.
2. **Werkseinstellungen:** Taster 15 s halten (Countdown abwarten).
3. Stoppuhr starten.
4. Nach [Installation.md](../Installation.md), Abschnitt 1 einrichten (Hotspot → WLAN → Webpasswort → EcoFlow → Shelly → Anzeige).
5. Stoppuhr stoppen, wenn auf dem LCD echte Werte stehen.

> **Erwartet:** unter 10 Minuten. Notieren, wo es gehakt hat.

6. Danach die Sicherung einspielen (Diagnose → Wiederherstellen), um Ihre Feineinstellungen (Helligkeit, Berechnung)
   zurückzuholen. Zugangsdaten sind darin nicht enthalten – die haben Sie in Schritt 4 ja neu eingegeben.

---

## Teil I (T12): Dauerlauf 30 Tage

**Anforderung S1:** 30 Tage ohne Eingriff, ohne ungeklärte Neustarts, freier Speicher ohne Abwärtstrend.

> Während des Dauerlaufs **nichts** an den Einstellungen ändern und **kein** Update einspielen – sonst beginnt die
> Zählung neu. (Lesen im Webinterface ist erlaubt.)

### I1. Startwerte notieren (Tag 0)

**Diagnose → Gerät** öffnen und in die Protokollvorlage eintragen:

* Version, Starts gesamt, Freier Speicher (aktuell und min), Datum/Uhrzeit.

### I2. Wöchentlich nachsehen (Tag 7, 14, 21, 28)

Wieder **Diagnose → Gerät** ablesen und eintragen. Prüfen:

- [ ] **Starts gesamt** unverändert? („Täglicher Neustart“ unter Diagnose → System für den Dauerlauf auf „aus“ lassen.) (Wenn nicht: „Letzter Neustart“ und „Letzte Störung“ notieren, Protokoll herunterladen.)
- [ ] **Freier Speicher (min)** etwa gleich wie in Woche 1? (Schwankungen von einigen KB sind normal; stetiges Abnehmen nicht.)
- [ ] LCD zeigt aktuelle Werte, keine Zeichenfehler.

### I3. Optional: Automatische Aufzeichnung am PC

Wenn ein PC/Laptop dauerhaft im selben Netz laufen kann, zeichnet das Skript `tools/dauerlauf_monitor.py` jede
Minute die wichtigsten Werte in eine Tabelle (CSV) auf. Es **liest nur** (meldet sich mit dem Webpasswort an und fragt
den Status ab).

1. **Energiesparmodus des PCs ausschalten** (Windows: **Einstellungen → System → Netzbetrieb und Energiesparen →
   Energiesparmodus: Nie**), sonst entstehen Lücken.
2. PowerShell öffnen:

   ```
   cd C:\PV-Monitor
   .\.venv\Scripts\Activate.ps1
   python tools\dauerlauf_monitor.py --host pvmonitor.local --datei dauerlauf.csv
   ```

   Klappt `pvmonitor.local` nicht, die IP verwenden: `--host 192.168.178.37`.
3. Bei `Webpasswort des PV Monitors:` das Webpasswort eingeben (es erscheint nichts) → Enter.

> **Erwartet:** Jede Minute eine Zeile:
> ```
> Schreibe nach dauerlauf.csv - beenden mit Strg+C
> 2027-01-10 14:00:00 Laufzeit 86400 s, Speicher 142336 B, EcoFlow verbunden
> 2027-01-10 14:01:00 Laufzeit 86460 s, Speicher 142208 B, EcoFlow verbunden
> ```
>
> **Wenn** „Anmeldung fehlgeschlagen“: Webpasswort falsch. **Wenn** „nicht erreichbar: ConnectionError“: Host/IP prüfen.

4. Fenster offen lassen. Wird es versehentlich geschlossen, einfach neu starten – die Datei wird **fortgesetzt**.
5. **Auswerten** (jederzeit, auch während die Aufzeichnung läuft, in einer **zweiten** PowerShell):

   ```
   cd C:\PV-Monitor
   .\.venv\Scripts\Activate.ps1
   python tools\dauerlauf_monitor.py --auswerten dauerlauf.csv
   ```

> **Erwartet** nach 30 Tagen z. B.:
> ```
> Zeitraum: 2027-01-10 14:00:00 bis 2027-02-09 14:00:00 (30.0 Tage), 43200 Messungen
> Nicht erreichbar: 12 Messungen
> Neustarts: 0
> Kleinster freier Speicher: Anfang Ø 128000 B, Ende Ø 127800 B, Differenz -200 B
>   -> kein Abwärtstrend erkennbar
> ```
> * „Nicht erreichbar“ einige wenige: normal (WLAN-Aussetzer, Router-Update in der Nacht).
> * **Neustarts > 0:** Es wird je Neustart Zeit und Grund angezeigt. Bitte mitschicken.
> * **„ACHTUNG: Speicher nimmt ab“:** bitte sofort melden (mögliches Speicherleck).

Die Datei `dauerlauf.csv` lässt sich auch mit Excel öffnen (Trennzeichen Semikolon) – z. B. um `min_free_heap` als
Diagramm anzusehen.

### I4. Abschluss nach 30 Tagen

1. **Diagnose → Protokoll herunterladen** und **Diagnose → Gerät** als Bildschirmfoto speichern.
2. Falls verwendet: `dauerlauf.csv` und die Ausgabe von `--auswerten`.
3. Beides mit der Protokollvorlage an mich.

**S1 erfüllt**, wenn: Starts gesamt unverändert (bzw. jeder Neustart erklärt, z. B. Stromausfall), Speicher ohne
Abwärtstrend, Werte die ganze Zeit aktuell.

---

## Abschluss-Checkliste Phase 5

- [ ] T1 Vergleich sonniger Tag (5 Messpunkte, ≤ 5 % / 20 W)
- [ ] T2 Router 30 min aus – selbst wieder verbunden, kein Neustart
- [ ] T3 Stecker ziehen (auch beim Speichern, 5×) – Einstellungen erhalten
- [ ] T4 Internet aus, WLAN an – Shelly-Wert läuft weiter
- [ ] T5 Shelly aus / Stream offline – nur betroffene Werte fehlen
- [ ] T6 Falscher Zugang – E03, höchstens 3 Versuche, dann Pause
- [ ] T7 Defektes Update – Rückfall (mit aktueller Version wiederholt)
- [ ] T8 App / Home Assistant parallel ungestört
- [ ] T9 Hell/dämmrig/dunkel ohne Flackern
- [ ] T10 Testperson: beide Fragen in 5 s richtig
- [ ] T11 Einrichtung unter 10 min
- [ ] T12 Dauerlauf 30 Tage bestanden
- [ ] Protokollvorlage vollständig, Unterlagen an mich geschickt

Weiter mit [Phase 6](Phase6_Zusatzseiten_Uebergabe.md) – die Zusatzseiten (Teil A–C dort) können Sie auch schon
**vor** dem Dauerlauf einstellen, damit sie im Dauerlauf mitgetestet werden.
