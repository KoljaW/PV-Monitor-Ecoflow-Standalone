# Phase 6 – Zusatzseiten, Tageswerte und Übergabe

**Ziel:** Die gewünschten Zusatzseiten sind eingestellt, die Tageswerte (kWh) stimmen, und das Gerät ist beim Nutzer
installiert und übergeben.

**Voraussetzung:** [Phase 4](Phase4_Shelly_Berechnung.md) abgeschlossen. Die Teile A–C können Sie schon vor dem
Dauerlauf (Phase 5, Teil I) erledigen, die Übergabe (Teil E) erst danach.

---

## Teil A: Seiten und Reihenfolge festlegen

Werksseitig zeigt das LCD **nur die Seite „Hauptwerte“** (Sonne, Haus, Akku, Netz) – so ist es für ältere Nutzer am
einfachsten. Ab 0.9.13 stellen Sie selbst zusammen, **welche** Seiten erscheinen und in **welcher Reihenfolge**:

| Seite | Inhalt | Empfehlung |
|---|---|---|
| Hauptwerte | Sonne, Haus, Akku, Netz | die übliche Startseite |
| Heute | Sonne heute, Verbrauch, Bezug, Einspeisung des laufenden Tages (kWh) | sinnvoll, wenn die Nutzer sich für den Tag interessieren |
| Großanzeige im Wechsel | eine Seite, die mehrere Werte nacheinander in großen Ziffern zeigt | für schlechte Augen, wenn die Folge kurz bleiben soll |
| Groß: … (z. B. „Groß: Akkustand mit Balken“) | genau **ein** Wert in großen Ziffern als eigene Seite | gezielt die wichtigsten Werte groß |
| Tipp bei viel Sonne | „Viel Sonne! Jetzt waschen oder spülen lohnt sich.“ – erscheint **nur** bei Überschuss | sehr empfehlenswert |
| Info | Uhrzeit, Datum, IP, WLAN-Stärke, Version, Fehlercodes | für Fernhilfe; muss nicht im Wechsel laufen |

1. Webinterface → **Einstellungen → Anzeige → Seiten und Reihenfolge**.
2. Die Liste zeigt die Seiten **nummeriert** in der Reihenfolge, in der das Display sie zeigt.
   * **Nummer 1 ist die Startseite** (grüne Nummer): Hier beginnt das Display, und hierhin kehrt es zurück, wenn
     nicht automatisch geblättert wird. Das kann jede Seite sein, z. B. „Groß: Akkustand mit Balken“. Nur der Tipp
     kann nicht Startseite sein, weil er nur bei Überschuss erscheint.
   * **Hinzufügen:** unter der Liste auf eine Seite tippen (z. B. „+ Heute“ oder bei „Großanzeige mit einem Wert“
     auf „+ Uhrzeit“).
   * **Reihenfolge ändern:** am Griff ⠿ links ziehen (Maus oder Finger) oder mit den Pfeilen ↑ ↓.
   * **Entfernen:** ✕ rechts. Eine Seite bleibt immer übrig.
   * Die Nummern stehen nur im Webinterface (und am Live-Bild in der Übersicht), **nicht** auf dem Display.
3. **Automatisch weiterblättern alle … Sekunden:**
   * `0` = nicht blättern; das Display zeigt die Startseite. Der Nutzer wechselt mit **kurzem Tastendruck**, nach der
     Zeit unter „Nach dem Blättern von Hand“ kehrt die Anzeige zur Startseite zurück.
   * z. B. `10` = alle 10 s die nächste Seite der Liste.
   > Empfehlung für ältere Nutzer: **0** (ruhige Anzeige), Hauptwerte als Startseite und dazu nur der Tipp. Der Tipp
   > erscheint dann bei Überschuss **von selbst**, im Wechsel mit der Startseite (je 10 s), und verschwindet, wenn
   > der Überschuss vorbei ist.
4. **Großanzeige:** Was rechts neben der großen Zahl steht:

   | Wert | rechts daneben |
   |---|---|
   | Sonne jetzt / Haus jetzt | „heute“ + kWh des Tages |
   | Netz | „Bezug“ oder „Einsp.“, darunter heute bezogen bzw. eingespeist |
   | Akkustand | „lädt“/„liefert“ und ein **Balken** |
   | Akku-Leistung | „lädt“/„liefert“, darunter der Akkustand |
   | Stream ans Haus, Überschuss | bei Überschuss mit aktivem Tipp: „Jetzt waschen!“ |
   | Uhrzeit | große Uhr über die ganze Breite (z. B. gut für die Nacht/den Flur) |
   | Sonne/Verbrauch/Bezug/Einspeisung heute | Tageswerte in kWh |
   | Autarkie heute | Anteil des Verbrauchs ohne Netzbezug, mit Balken |

   **Groß-Werte ohne Aussage überspringen** (Standard an): Sonne nachts, ruhender Akku oder kein Überschuss werden
   beim Blättern ausgelassen – das gilt für die einzelnen „Groß: …“-Seiten und für die Großanzeige im Wechsel. Die
   Startseite wird nie übersprungen.
   Nur wenn „Großanzeige im Wechsel“ in der Liste steht, erscheinen darunter ihre Werte und **Wert wechseln alle …
   Sekunden** (Standard 8). Werkseinstellung: Sonne, Haus, Akkustand.
   > Was das LCD gerade zeigt, sieht man live unter **Übersicht → Display am Gerät**, mit Nummer und Name der Seite
   > (z. B. „Live-Bild des LCD – Seite 2: Heute“).
5. **Akkuleistung auf der Seite „Hauptwerte“ (wenn Platz):** zeigt z. B. „Akku: 87% lädt 210W“ statt „Akku: 87 % lädt“.
   Wird bei großen Zahlen automatisch weggelassen.
6. **Tipp bei viel Sonne:** **ab Überschuss (W)** (Standard 400 W) und **seit mindestens (Minuten)** (Standard 10):
   Der Tipp erscheint erst, wenn der Überschuss so lange anhält – das verhindert, dass er bei jeder Wolke kommt und geht.
7. **Speichern**.

Einstellungen aus älteren Versionen werden übernommen: Die früher angehakten Seiten stehen in der alten Reihenfolge in
der Liste, die frühere „Standardseite“ heißt jetzt „Hauptwerte“ und ist Nummer 1.

**Prüfen:**

- [ ] Kurzer Tastendruck wechselt durch die Seiten der Liste, in der eingestellten Reihenfolge.
- [ ] Großanzeige ist aus 2–3 m Entfernung lesbar.
- [ ] Tipp-Seite: Zum Testen kurz **Tipp ab Überschuss** auf `50` und „Tipp nach … Minuten“ auf `1` stellen, bei Sonne
      warten → Tipp erscheint im Wechsel mit der Startseite. Danach **zurückstellen**!
- [ ] Info-Seite zeigt Uhrzeit und „Fehler: keine“.

### Weiße Status-LED festlegen

Webinterface → **Einstellungen → Weiße Status-LED**. Am einfachsten eine **Vorlage** wählen (z. B. „Strombezug aus
dem Netz zeigen“) und speichern. Die Matrix für eigene Zuordnungen erscheint im **Expertenmodus** (Erklärung in der
[Wartungsanleitung](../Wartungsanleitung.md#weiße-status-led)). Überlegen Sie mit dem Nutzer, was die LED bedeuten soll –
**wenige, klar unterscheidbare** Zuordnungen, sonst wird es verwirrend. Bewährte Vorschläge:

| Zweck | Zuordnung |
|---|---|
| Waschmaschinen-Ampel (Standard) | Viel Sonne → **an**; Störung → **Blitz** |
| Strom sparen | Strombezug → **Pulsieren langsam**; Viel Sonne → **an**; Störung → **Blitz** |
| Akku im Blick | Akku fast leer → **Herzschlag**; Akku lädt → **schwach**; Störung → **Doppelblitz** |
| Nur Störungen | Störung → **Blinken langsam**, alles andere aus |

Mit dem Tipp auf ein Muster im Tabellenkopf zeigen Sie dem Nutzer, wie es aussieht. „Helligkeit“ so einstellen, dass die
LED tagsüber gut sichtbar, aber nicht grell ist. Bedeutung in die Kurzanleitung schreiben (Teil C).

---

## Teil B: Tageswerte (kWh) prüfen

Die Tageswerte werden aus den Leistungen aufaddiert (Leistung × Zeit) und um Mitternacht in die Liste der letzten Tage
übernommen (31 Tage). Dafür muss die **Uhr** gestellt sein (Info-Seite / Diagnose zeigt die Uhrzeit; sonst Hinweis E08).

1. Webinterface → **Verlauf** (früher „Tageswerte“).

> **Erwartet:** Oben „Heute“ mit Sonne, Verbrauch, Bezug, Einspeisung in kWh; darunter „Letzte Tage“ (am ersten Tag
> noch leer) sowie Summen für 7 und 30 Tage.

2. **Abends vergleichen** (für mindestens 2 Tage):

| Wert | Vergleich mit | Erwartung |
|---|---|---|
| Sonne heute | EcoFlow-App → Statistik/Energie → Solarertrag heute | ± 10 % |
| Bezug / Einspeisung | Shelly-Oberfläche → Energie (Tageswerte) bzw. Stromzähler | ± 10 % |

> Die Werte sind aus Momentwerten aufaddiert und deshalb **nicht** so genau wie ein Zähler. Fehlen Daten länger
> (z. B. WLAN weg), markiert das Gerät den Tag mit einem `*` hinter „Sonne heute“.

3. Am nächsten Morgen: **Letzte Tage** enthält den Vortag.
4. **Als CSV herunterladen** → Datei `pv-monitor-tageswerte.csv` lässt sich mit Excel öffnen.
5. Ab 0.9.4 (einmal per USB geflasht): Im **Verlauf** erscheinen zusätzlich die **Tageskurve** (5-Minuten-Werte,
   Datum wählbar), **Monate**, **Jahre** und „Alle Tage eines Jahres“, jeweils mit CSV-Knopf. Die Kurve von heute
   füllt sich im Laufe des Tages. Ganz unten zeigt „Datenspeicher“ Belegung und Schreibzähler. Dort darf im
   Normalbetrieb **nicht** „gebremst“ stehen (Datenspeicher nur im Expertenmodus sichtbar).
6. Ab 0.9.5: Auf der **Übersicht** mit den Pfeilen neben dem Display-Spiegel blättern (auf dem Handy auch wischen).
   Das LCD am Gerät blättert mit. Abschaltbar unter Einstellungen → Anzeige.

Ergebnisse in die Protokollvorlage.

---

## Teil C: Kurzanleitung vorbereiten

1. Die Datei `docs/Kurzanleitung.html` im Browser öffnen (Doppelklick im Explorer).
2. **Strg+P** → Drucker wählen → drucken (eine Seite, große Schrift).
3. Von Hand ergänzen: **Ihren Namen und Ihre Telefonnummer** für Fragen.
4. Optional laminieren.

> In der Kurzanleitung stehen **keine** Passwörter. Das Webpasswort behalten **Sie** (Einrichter) – z. B. in Ihrem
> Passwort-Manager.

---

## Teil D: Vor dem Termin beim Nutzer

- [ ] Phase 5 abgeschlossen (bzw. bewusst entschieden, den Dauerlauf beim Nutzer zu machen)
- [ ] Neueste Firmware-Version aufgespielt
- [ ] **Werkseinstellungen** am Gerät (Taster 15 s) – Ihre eigenen Zugangsdaten müssen weg
- [ ] Beim Nutzer geklärt (telefonisch, vorab):
  - [ ] **Zustimmung** zur Speicherung der Zugangsdaten auf dem Gerät
  - [ ] EcoFlow-Login des Nutzers (E-Mail + Passwort, Standard) – oder, falls gewünscht, Open-API-Schlüssel beantragt und erhalten
  - [ ] WLAN-Name und -Passwort (2,4 GHz)
  - [ ] Seriennummer der Stream (Hauptgerät)
  - [ ] Shelly-IP (feste IP im Router) und -Passwort
- [ ] Mitnehmen: Gerät, Netzteil + Kabel, Kurzanleitung, Laptop oder Handy, [Installation.md](../Installation.md),
      Protokollvorlage

> Den Phase-0-Test (Python-Skript) können Sie mit dem Konto des Nutzers vorab bei sich machen, wenn er Ihnen die
> Zugangsdaten gibt (und zustimmt) – dann wissen Sie vorher, dass der Zugang funktioniert.

---

## Teil E: Installation beim Nutzer

Folgen Sie [Installation.md](../Installation.md). Kurzfassung mit den Prüfungen:

1. **Aufstellort** wählen: Steckdose in der Nähe, gutes WLAN (auf dem Handy am Ort mindestens 2 von 3 Balken),
   Display auf Augenhöhe, Lichtsensor nicht direkt zu einer Lampe oder zum Fenster.
2. Netzteil einstecken → Einrichtung über den Hotspot (wie Phase 2, Teil B):
   WLAN → Webpasswort → EcoFlow (Zugang des Nutzers, Zustimmungshaken) → Shelly → Anzeige.
3. **EcoFlow prüfen** (Phase 3, Teil C): Werte mit der App des Nutzers vergleichen.
4. **Shelly am Hausanschluss prüfen** – das geht nur hier! Phase 4, **Teil C komplett**:
   - [ ] Wasserkocher-Test: Netzbezug steigt um ca. 2 kW
   - [ ] Richtung: Einspeisung negativ / „Einspeisung“ auf dem LCD
   - [ ] Hausverbrauch: „Haus laut EcoFlow“ vs. „Haus berechnet“ verglichen, Einstellung gewählt
5. **Helligkeit** am Aufstellort (Phase 5, Teil F): bei Tag und – wenn möglich – abends bei Lampenlicht.
6. **Zusatzseiten** nach Wunsch des Nutzers (Teil A).
7. **WLAN-Stärke** unter Diagnose → Gerät: besser als −75 dBm. Schlechter: anderen Platz wählen oder WLAN-Verstärker.
8. **Sicherung herunterladen** (Diagnose → Sichern) und bei sich ablegen.

---

## Teil F: Übergabe an den Nutzer (5 Minuten)

Erklären Sie **nur das Nötigste** – mit der Kurzanleitung in der Hand:

1. „**Sonne**: so viel Strom machen die Solarmodule gerade.“
2. „**Haus**: so viel verbrauchen Sie gerade.“
3. „**Akku**: wie voll der Speicher ist, und ob er **lädt** oder **liefert**.“
4. „**Netzbezug** heißt: Sie kaufen gerade Strom. **Einspeisung**: Sie geben Strom ab.“
5. „Wenn **‚Viel Sonne! Jetzt waschen‘** erscheint: guter Zeitpunkt für Waschmaschine/Spülmaschine.“
6. „Das **Sanduhr-Zeichen** heißt: Wert ist etwas älter. ‚**--**‘ heißt: gerade kein Wert.“
7. „Steht eine **Meldung** auf dem Display (z. B. ‚Kein WLAN‘): erst den Router prüfen. Das Gerät versucht selbst
   weiter. Hilft das nicht: mich anrufen.“
8. „Die **Taste** kurz drücken: Anzeige an / nächste Seite. **Nicht** lange gedrückt halten.“
9. „Nachts geht die Anzeige aus, wenn es dunkel ist – das ist richtig.“
10. „Das **Licht im Knopf** leuchtet, wenn … (gewählte Bedingung, z. B. viel Sonne). **Blitzt** sie kurz alle paar
    Sekunden, steht eine Meldung auf dem Display.“

Lassen Sie den Nutzer zum Schluss selbst sagen, ob gerade die Sonne liefert und ob Strom gekauft wird (wie Phase 5,
Teil G).

---

## Teil G: Nach der Übergabe

* **Erster Anruf nach 1–2 Tagen:** Läuft alles? Ist die Helligkeit angenehm? Kommt der Tipp zu oft/zu selten?
* **Fernhilfe:** Nutzer öffnet `http://pvmonitor.local` → Sie geben das Webpasswort durch oder sind vor Ort.
  Protokoll herunterladen lassen (Diagnose → Fernhilfe) – enthält keine Passwörter. Fehlercodes:
  [Wartungsanleitung](../Wartungsanleitung.md).
* **Updates:** Neue `firmware.bin` per Webinterface (Phase 2, Teil G2) – bei einem Besuch oder per Fernhilfe.
* **Weitergabe/Entsorgung des Geräts:** vorher **Werkseinstellungen** (Taster 15 s).

> **Dashboards** (Lastenheft Phase 6 „später“) sind noch nicht umgesetzt. Die Tageswerte lassen sich bis dahin als
> CSV herunterladen.

---

## Abschluss-Checkliste Phase 6

- [ ] Zusatzseiten nach Wunsch eingestellt und geprüft
- [ ] Tageswerte an 2 Tagen mit App/Shelly verglichen, Vortag erscheint in der Liste
- [ ] Kurzanleitung gedruckt, Telefonnummer eingetragen
- [ ] Gerät vor dem Termin auf Werkseinstellungen gesetzt
- [ ] Beim Nutzer: Zustimmung eingeholt, eingerichtet, EcoFlow und Shelly am Hausanschluss geprüft
- [ ] Hausverbrauch-Einstellung gewählt und notiert
- [ ] Helligkeit am Aufstellort passt, WLAN besser als −75 dBm
- [ ] Sicherung beim Einrichter abgelegt
- [ ] Übergabe: Nutzer kann Sonne / Netzbezug selbst ablesen
- [ ] Protokollvorlage vollständig

**Fertig!** 🎉
