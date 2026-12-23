# Datenhaltung und Flash-Lebensdauer

Ziel (MUSS, Lastenheft S8): **10 Jahre Dauerbetrieb** ohne Flash-Verschleiß, mit der vorhandenen Hardware
(ESP32-C3 Super Mini, 4 MB Flash im Chip). **Der Speicher wird nie voll, das Gerät läuft immer weiter**, auch wenn
das Archiv ausfällt. Gleichzeitig werden Daten aufgezeichnet: Tage, Monate, Jahre und Tageskurven.

> Kurz: Ja, das geht. Schreibzugriffe sind gebündelt und je Stunde **und** je Tag begrenzt. Selbst wenn ein
> Programmfehler dauernd schreiben wollte, hält der Flash rechnerisch noch über 14 Jahre. Im Normalbetrieb ist
> nach 10 Jahren nur ein Bruchteil der zugesicherten Schreibzyklen verbraucht.

## Was „Flash 74 %“ bedeutet und was nicht

Die Zeile `Flash: [=======   ] 74.4%` beim Bauen ist die **Größe der Firmware** im Verhältnis zum Firmware-Platz.
Mit Verschleiß hat sie nichts zu tun. Flash nutzt sich nur durch **Löschen und Neuschreiben** ab. Lesen und das
Ausführen der Firmware verschleißen nichts.

Der Flash verträgt laut Herstellerangaben typischerweise **100 000 Lösch-/Schreibzyklen je 4-KB-Sektor**. Die
Rechnungen unten gehen von diesem Wert aus.

## Speicheraufteilung

| Bereich | Adresse | Größe | Inhalt | Wird beschrieben |
|---|---|---|---|---|
| Bootloader + Tabelle | 0x0 / 0x8000 | – | Start | nur beim USB-Flashen |
| `nvs` | 0x9000 | 64 KB | Einstellungen, heutige Tageswerte, 31-Tage-Liste, Zähler | siehe unten |
| `otadata` | 0x19000 | 8 KB | welcher Firmware-Platz startet | bei Update |
| `app0` / `app1` | 0x20000 / 0x1F0000 | je 1,81 MB | zwei Firmware-Plätze (Update mit Rückfall) | nur bei Update |
| `log` | 0x3C0000 | 256 KB | **Datenarchiv** (LittleFS) | gebündelt, siehe unten |

Begründung:
- **Eigener Bereich `log`:** Das Archiv braucht ein Dateisystem mit Verschleißausgleich. NVS ist für kleine Werte
  gedacht, nicht für Jahreslisten.
- **Kein `coredump`:** Das Absturzabbild würde nirgends ausgewertet; den Bericht liefert der RTC-Speicher.
- **Firmware-Plätze 1,81 MB:** Die Firmware belegt etwa 87 %, damit bleiben rund 230 KB Reserve.
- **`nvs` und `otadata` bleiben an derselben Stelle:** Beim USB-Flashen bleiben die Einstellungen erhalten.

**Wichtig:** Eine geänderte Partitionstabelle lässt sich **nur per USB** aufspielen, nie per Update im
Webinterface. Bis dahin läuft eine neue Firmware auch mit der alten Tabelle, nur das Archiv bleibt dann aus.
Diagnose und Verlauf zeigen dann „Datenbereich fehlt – einmal per USB flashen“.

## Was wann geschrieben wird

| Daten | Wo | Wie oft | Größe |
|---|---|---|---|
| Einstellungen | NVS | nur beim Speichern im Webinterface und nur bei Änderung | ~1–2 KB |
| heutige Tageswerte | NVS | alle 15 min, nur bei Änderung | 44 Byte |
| 31-Tage-Liste | NVS | 1× pro Tag (Mitternacht) | 1,4 KB |
| „Angemeldet bleiben“ | NVS | nur beim Anmelden mit Häkchen, Abmelden, „Überall abmelden“, Passwortwechsel (Schreibbremse) | 144 Byte |
| Eingemessenes des Lichtsensors | NVS | nur bei Änderung über 3 %, höchstens alle 6 h (normal einmal am ersten Abend; Schreibbremse) | 12 Byte |
| Startzähler | NVS | 1× pro Start, **erst nach 60 s stabilem Lauf** (mit täglichem Neustart 1× pro Tag; dazu je 1× Tageswerte und Kurve vor dem Neustart, beides nur bei Änderung) | 4 Byte |
| letzte Störung, MQTT-Client-ID | NVS | selten, nur bei Änderung (Gesundheitswächter: höchstens 1 Bericht je Start; Störung mit Absturzbericht, bis 240 Zeichen, nur nach Absturz; Schreibbremse) | klein |
| Tageskurve (5-min-Mittelwerte) | Archiv | **alle 30 min** angehängt, dazu am Tagesende und vor Neustart/Update | 10 Byte je Punkt, 2,9 KB je Tag |
| Tageswerte | Archiv `/d/JJJJ.bin` | 1× pro Tag | 44 Byte |
| Monatssumme | Archiv `/m.bin` | 1× pro Monat | 36 Byte |

Gelesen wird beliebig oft, etwa für das Webinterface. Das kostet keinen Verschleiß.

## Lebensdauer-Rechnung

### NVS (Einstellungen und Tageswerte)

NVS schreibt Einträge zu je 32 Byte der Reihe nach in 4-KB-Seiten (126 Einträge je Seite) und löscht eine Seite
erst, wenn sie aufgeräumt wird. Der Verschleiß verteilt sich also von selbst auf alle 16 Seiten.

- Tageswerte: 96 × 4 Einträge = 384 Einträge pro Tag
- 31-Tage-Liste: 45 Einträge pro Tag
- Zusammen ≈ 430 Einträge ≈ **3,4 Seiten pro Tag**
- Je Seite ≈ 1 Löschvorgang alle 4,7 Tage ≈ **78 pro Jahr**
- **10 Jahre ≈ 780 Zyklen = 0,8 % von 100 000**

### Archiv (LittleFS, 256 KB = 64 Blöcke)

LittleFS verteilt Schreibvorgänge auf die **freien** Blöcke (dynamischer Verschleißausgleich) und ist
stromausfallsicher: Eine Änderung gilt erst als geschrieben, wenn sie vollständig im Flash steht. Weil sich der
Verschleiß nur auf freie Blöcke verteilt, ist **freier Platz zugleich Lebensdauer**. Deshalb hält das Gerät die
Belegung bei höchstens etwa 75 % (mindestens 16 freie Blöcke, siehe Aufräumregeln).

- Vorsichtig angenommen kostet jedes Anhängen bis zu 3 Blocklöschungen (Daten und Verwaltungsdaten).
- Normal: Kurve 48× pro Tag, dazu Tag und Monat ≈ 52 Schreibvorgänge ≈ **höchstens 156 Blocklöschungen pro Tag**.
- Schlechtester Fall (Archiv dauerhaft zu 75 % voll, nur 16 freie Blöcke): ≈ 10 Zyklen je Block und Tag ≈ 3 600 pro
  Jahr. **10 Jahre ≈ 36 % von 100 000.** In den ersten Jahren ist viel mehr frei; realistisch sind es 10–20 %.

### Firmware-Plätze

Ein Update löscht einen Platz einmal. Auch 1000 Updates sind 1 % der Haltbarkeit.

### Schutz gegen Fehler: Schreibbremse

Ein Programmfehler, der in einer Schleife schreibt, könnte den Flash in Tagen verschleißen. Deshalb begrenzt eine
**Schreibbremse** die automatischen Schreibvorgänge:

| Bereich | Normalbetrieb | Grenze je Stunde | Grenze je Tag | schlimmster Fall bei Dauerfehler |
|---|---|---|---|---|
| NVS | ~4 pro Stunde, ~100 pro Tag | 30 | 200 | 200 × 47 Einträge (größter Datensatz) ≈ 75 Seiten/Tag auf 16 Seiten → **≈ 58 Jahre** |
| Archiv | ~2 pro Stunde, ~52 pro Tag | 12 | 100 | 100 × 3 Löschungen auf 16 freie Blöcke ≈ 19/Tag → **≈ 14 Jahre** |

Ohne die Tagesgrenze, nur mit der Stundengrenze, wären es im schlimmsten Fall beim Archiv
nur etwa 5–8 Jahre.

Was darüber hinausgeht, wird verworfen und einmal protokolliert („Schreibbremse“). Die Zähler stehen im
Webinterface unter **Verlauf → Datenspeicher** („Schreibvorgänge seit Start … gebremst …“). Steht dort im
Normalbetrieb „gebremst“, liegt ein Fehler vor: Protokoll an den Entwickler.

Der Startzähler wird erst nach 60 s stabilem Lauf gespeichert. So schreibt auch eine Neustart-Schleife, etwa durch
ein schwaches Netzteil, nicht in den Flash.

### Ausführliches Protokoll

Nur auf Knopfdruck (Fernhilfe), höchstens 30 min am Stück, nie automatisch. Die Zeilen sammeln sich im Arbeitsspeicher
(2 × 4 KB, nur solange es läuft) und werden gebündelt an `/trace.txt` angehängt: **ab 3 KB, spätestens nach 30 s**.
Wichtig für die Rechnung: LittleFS kopiert beim Anhängen an eine Datei den angefangenen letzten Block. **Jedes Anhängen
kostet also eine Block-Löschung**, egal wie wenig angehängt wird. Darum wird nicht alle paar Sekunden geschrieben.

Eigene Grenzen statt der Schreibbremse des Archivs:
- höchstens **128 KB je Datei**,
- höchstens **128 KB und 80 Schreibvorgänge je Betriebstag**,
- nie in die 24-KB-Reserve, dazu 16 KB Luft.

Für die Aufräumregeln des Archivs zählt die Datei nicht mit, sie verdrängt also nie Kurven oder Tageswerte. Braucht
das Archiv Platz, wird zuerst `/trace.txt` gelöscht.

Schlimmster Fall: Jemand nimmt jeden Tag bis zur Grenze auf. Das sind 80 Anhänge plus ca. 32 neue Blöcke für 128 KB,
also ≈ 112 Löschungen am Tag. Verteilt auf mindestens 16 freie Blöcke sind das ≈ 7 je Block und Tag, in 10 Jahren
≈ 25 500 (26 % von 100 000). Zusammen mit dem schlimmsten Fall des Archivs (≈ 69 000 in 10 Jahren, siehe oben) bleibt
es unter 100 000, auch wenn beides gleichzeitig zehn Jahre lang passiert. Realistisch sind ein paar Aufzeichnungen im
Jahr, also unter 1 %.

## Was im Archiv liegt und wie lange

| Inhalt | Aufbewahrung | Platzbedarf |
|---|---|---|
| Tageswerte (Sonne, Verbrauch, Bezug, Einspeisung, Akku geladen/geliefert, Spitzen, Akku min/max, Lücken) | solange Platz ist, rund 8–9 Jahre; danach wird jeweils das älteste Jahr gelöscht | ~16 KB pro Jahr |
| Monatssummen (Jahre werden daraus berechnet) | **dauerhaft** | 36 Byte pro Monat |
| Tageskurve im 5-Minuten-Raster (Sonne, Haus, Netz, Akku-Leistung, Akkustand) | anfangs rund 30 Tage, mit wachsendem Archiv weniger (nach 5 Jahren rund 10), mindestens 7 | 4 KB pro Tag |

Belegung über die Zeit (am PC mit LittleFS und denselben Regeln durchgespielt, Tag 3 stimmt mit dem Gerät überein):
leer 24 KB (feste Verwaltung), Tag 3 36 KB, nach 1 Monat 152 KB (59 %), danach jahrelang gleich, höchstens 192 KB (75 %).

Aufräumregeln (`src/datalog_store.cpp`), damit der Speicher **nie voll** wird:
- Ab 60 % Belegung werden die ältesten Tageskurven gelöscht, mindestens 7 Tage bleiben.
- Ab 75 % Belegung wird das älteste Jahr der Tageswerte gelöscht. Die Monats- und Jahressummen bleiben immer
  erhalten.
- Vor jedem Schreiben müssen mindestens 24 KB plus der neue Datensatz frei sein. Sonst wird zuerst aufgeräumt,
  notfalls bis auf eine Kurve. Ist dann immer noch zu wenig frei, wird das Schreiben übersprungen und einmal
  protokolliert. Das Gerät läuft normal weiter, nur das Archiv pausiert.
- Lässt sich der Bereich gar nicht einbinden (defekt), wird er einmal neu formatiert. Gelingt auch das nicht, bleibt
  das Archiv aus und das Gerät läuft ohne.

Wer alle Tageswerte über viele Jahre behalten möchte, lädt **einmal im Jahr die Archivsicherung** herunter
(Diagnose → „Archiv sichern“, eine Datei). Sie lässt sich auf demselben oder einem Ersatzgerät wieder einspielen.
Jede Datei darin hat eine Prüfsumme, und nur gültige Archivpfade werden angenommen.

Stromausfall:
- Tageswerte: höchstens 15 min gehen verloren (NVS, wie bisher).
- Tageskurve: höchstens 30 min gehen verloren.
- Der Tag ist danach als „mit Lücke“ markiert.

## Regeln für jede Weiterentwicklung

Diese Regeln stehen auch in `CLAUDE.md` und im Lastenheft (S8, S14–S16):

1. **Nie in einem festen Takt schreiben, der kürzer als 15 min ist.** Werte im Arbeitsspeicher sammeln und gebündelt
   schreiben.
2. **Nur bei Änderung schreiben:** vorher vergleichen.
3. **Jeder automatische Schreibvorgang läuft über die Schreibbremse** (`store::` bzw. `dlog::`). Kein direktes
   `Preferences.put…` oder `LittleFS.open(…, "w")` an anderer Stelle.
4. **Gespeicherte Strukturen** (`DayTotals`, `CurveSample`, `PeriodTotals`, `DayHistory`) **nur hinten erweitern.**
   Beim Laden ältere Größen übernehmen (Beispiel: `store::loadToday`).
5. **Flash-Zugriffe nie in der Anzeige-Aufgabe**, wenn sie länger dauern können. Das Archiv schreibt die eigene
   Aufgabe `log` mit niedriger Priorität.
6. **Neue Speicherwünsche zuerst hier durchrechnen:** Schreibhäufigkeit, Größe, Lebensdauer. Erst danach umsetzen.
7. **Firmware-Größe:** höchstens 90 % eines Firmware-Platzes. Die CI warnt ab 90 % und bricht ab 95 % ab
   (`tools/check_size.py`).
8. **Partitionstabelle** nur ändern, wenn es nicht anders geht. `nvs` und `otadata` bleiben an ihrer Stelle.
   `board_upload.arduino.boot_app0` muss auf `otadata` zeigen (0x19000).
9. **Speicher nie voll, Gerät läuft immer:** Neue Dateiarten bekommen eine Obergrenze und eine Aufräumregel. Vor dem
   Schreiben wird der Freiraum geprüft (`writeOk(bytes)`). Ein Fehler im Archiv darf Anzeige, Messung und
   Webinterface nie aufhalten.
10. **Schreibbremse mit Stunden- und Tagesgrenze:** Neue automatische Schreiber werden in die Rechnung oben
    aufgenommen. Der schlimmste Fall muss über 10 Jahre ergeben.
11. **Simulierte Werte nie in den Flash**: Während der Simulation schreiben weder `saveEnergy` noch
    `flushCurve` noch der Tageswechsel. Einziger Schreibvorgang ist das Sichern der echten Tageswerte beim Start
    (über die Schreibbremse). Neue Schreiber müssen `g.sim.active` bzw. `g.curveSim` beachten.

## Daten löschen

Webinterface → Verlauf → „Verlauf löschen“. Löschen verschleißt den Flash praktisch nicht (LittleFS gibt Blöcke frei,
NVS markiert Einträge als ungültig); es läuft darum ohne Schreibbremse, aber nur auf Knopfdruck mit Bestätigung.

| Auswahl | gelöscht | ausgeführt von |
|---|---|---|
| Tageskurven | alle `/c/*.bin`; die heutige Kurve beginnt neu | Aufgabe `log` |
| Tageswerte, Monate und Jahre | `/d/*.bin` und `/m.bin` | Aufgabe `log` |
| Heutige Werte und 31-Tage-Liste | NVS-Schlüssel `today` und `hist`; Tageswerte zählen neu (mit Lücken-Vermerk) | Aufgabe `ui` |
| Alles | alle drei | beide |

Einstellungen, WLAN, Passwörter und Zähler bleiben. Werkseinstellungen löschen zusätzlich alles andere.

**Tag oder Zeitraum:** `dlog::wipeRange` entfernt die Kurven, schreibt die betroffenen Jahresdateien ohne diese Tage neu
(Datensatz für Datensatz, dann umbenennen: auch bei Stromausfall ganz oder gar nicht) und bildet die Monatssummen aus den
verbliebenen Tagen neu. Die Aufgabe `ui` entfernt dieselben Tage aus der 31-Tage-Liste und setzt heute zurück, wenn er
dabei ist.

## Erkannter und behobener Fehler (Dezember 2026)

PlatformIO schreibt beim USB-Flashen die Startauswahl `boot_app0.bin` standardmäßig an **0xE000**. In unserer
Tabelle liegt dort der NVS-Bereich (0x9000–0x18FFF).

Folgen:
- Jedes USB-Flashen konnte zwei NVS-Seiten überschreiben.
- Die eigentliche Startauswahl bei 0x19000 wurde nicht zurückgesetzt. Nach einem Update auf `app1` konnte ein
  USB-Flash weiter die alte Firmware starten.

Behoben durch `board_upload.arduino.boot_app0 = 0x19000` in `platformio.ini`, geprüft an der Liste der
geschriebenen Abbilder. Vorsorglich vor dem nächsten USB-Flashen eine Sicherung der Einstellungen herunterladen.
