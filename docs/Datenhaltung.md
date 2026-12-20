# Datenhaltung und Flash-Lebensdauer

Ziel: **mindestens 5 Jahre, angestrebt über 10 Jahre** Dauerbetrieb ohne Flash-Verschleiß, mit der vorhandenen
Hardware (ESP32-C3 Super Mini, 4 MB Flash im Chip). Gleichzeitig sollen Daten aufgezeichnet werden: Tage, Monate,
Jahre und Tageskurven.

> Kurz: Ja, das geht. Schreibzugriffe sind gebündelt und begrenzt. Nach 10 Jahren sind auch bei vorsichtiger
> Rechnung weniger als ein Viertel der zugesicherten Schreibzyklen des Archivbereichs verbraucht. Beim
> Einstellungsbereich (NVS) ist es ein winziger Bruchteil.

## Was „Flash 74 %“ bedeutet und was nicht

Die Zeile `Flash: [=======   ] 74.4%` beim Bauen ist die **Größe der Firmware** im Verhältnis zum Firmware-Platz.
Mit Verschleiß hat sie nichts zu tun. Flash nutzt sich nur durch **Löschen und Neuschreiben** ab. Lesen und das
Ausführen der Firmware verschleißen nichts.

Der Flash verträgt laut Herstellerangaben typischerweise **100 000 Lösch-/Schreibzyklen je 4-KB-Sektor**. Die
Rechnungen unten gehen von diesem Wert aus.

## Speicheraufteilung (ab Version 0.9.4)

| Bereich | Adresse | Größe | Inhalt | Wird beschrieben |
|---|---|---|---|---|
| Bootloader + Tabelle | 0x0 / 0x8000 | – | Start | nur beim USB-Flashen |
| `nvs` | 0x9000 | 64 KB | Einstellungen, heutige Tageswerte, 31-Tage-Liste, Zähler | siehe unten |
| `otadata` | 0x19000 | 8 KB | welcher Firmware-Platz startet | bei Update |
| `app0` / `app1` | 0x20000 / 0x1F0000 | je 1,81 MB | zwei Firmware-Plätze (Update mit Rückfall) | nur bei Update |
| `log` | 0x3C0000 | 256 KB | **Datenarchiv** (LittleFS) | gebündelt, siehe unten |

Änderungen gegenüber der ersten Fassung, mit Begründung:
- **Neuer Bereich `log`:** Das Archiv braucht ein Dateisystem mit Verschleißausgleich. NVS ist für kleine Werte
  gedacht, nicht für Jahreslisten.
- **Kein `coredump` mehr:** Das Absturzabbild wurde nirgends ausgewertet. Sein Platz geht an Firmware und Archiv.
- **Firmware-Plätze 1,81 MB statt 1,875 MB:** Die Firmware 0.9.4 belegt etwa 84 %. Damit bleiben rund 290 KB
  Reserve für spätere Funktionen.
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
| Startzähler | NVS | 1× pro Start, **erst nach 60 s stabilem Lauf** | 4 Byte |
| letzte Störung, MQTT-Client-ID | NVS | selten, nur bei Änderung | klein |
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

LittleFS verteilt Schreibvorgänge auf freie Blöcke (dynamischer Verschleißausgleich) und ist stromausfallsicher:
Eine Änderung gilt erst als geschrieben, wenn sie vollständig im Flash steht.

- Vorsichtig angenommen kostet jedes Anhängen bis zu 3 Blocklöschungen (Daten und Verwaltungsdaten).
- Kurve 48× pro Tag, dazu Tag und Monat: ≈ **150 Blocklöschungen pro Tag**
- Verteilt auf etwa 25–40 freie Blöcke: ≈ 4–6 Zyklen je Block und Tag
- **10 Jahre ≈ 15 000–23 000 Zyklen = 15–23 % von 100 000**

### Firmware-Plätze

Ein Update löscht einen Platz einmal. Auch 1000 Updates sind 1 % der Haltbarkeit.

### Schutz gegen Fehler: Schreibbremse

Ein Programmfehler, der in einer Schleife schreibt, könnte den Flash in Tagen verschleißen. Deshalb begrenzt eine
**Schreibbremse** die automatischen Schreibvorgänge:

| Bereich | Normalbetrieb | Grenze | schlimmster Fall bei Dauerfehler |
|---|---|---|---|
| NVS | ~4 pro Stunde | 30 pro Stunde | immer noch > 15 Jahre |
| Archiv | ~2–4 pro Stunde | 12 pro Stunde | immer noch ≈ 8 Jahre |

Was darüber hinausgeht, wird verworfen und einmal protokolliert („Schreibbremse“). Die Zähler stehen im
Webinterface unter **Verlauf → Datenspeicher** („Schreibvorgänge seit Start … gebremst …“). Steht dort im
Normalbetrieb „gebremst“, liegt ein Fehler vor: Protokoll an den Entwickler.

Der Startzähler wird erst nach 60 s stabilem Lauf gespeichert. So schreibt auch eine Neustart-Schleife, etwa durch
ein schwaches Netzteil, nicht in den Flash.

## Was im Archiv liegt und wie lange

| Inhalt | Aufbewahrung | Platzbedarf |
|---|---|---|
| Tageswerte (Sonne, Verbrauch, Bezug, Einspeisung, Akku geladen/geliefert, Spitzen, Akku min/max, Lücken) | alle Jahre, solange Platz ist (> 10 Jahre) | ~16 KB pro Jahr |
| Monatssummen (Jahre werden daraus berechnet) | **dauerhaft** | 36 Byte pro Monat |
| Tageskurve im 5-Minuten-Raster (Sonne, Haus, Netz, Akku-Leistung, Akkustand) | mindestens 7, höchstens 60 Tage, je nach freiem Platz | 4 KB pro Tag |

Aufräumregeln:
- Ab 70 % Belegung werden die ältesten Tageskurven gelöscht, mindestens 7 Tage bleiben.
- Erst ab 85 % Belegung wird das älteste Jahr der Tageswerte gelöscht, frühestens nach etwa 12 Jahren. Die
  Monats- und Jahressummen bleiben erhalten.

Stromausfall:
- Tageswerte: höchstens 15 min gehen verloren (NVS, wie bisher).
- Tageskurve: höchstens 30 min gehen verloren.
- Der Tag ist danach als „mit Lücke“ markiert.

## Regeln für jede Weiterentwicklung

Diese Regeln stehen auch in `CLAUDE.md` und im Lastenheft (S8, S14–S16):

1. **Nie im festen Takt schreiben, der kürzer als 15 min ist.** Werte im Arbeitsspeicher sammeln und gebündelt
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

## Erkannter und behobener Fehler (Dezember 2026)

PlatformIO schreibt beim USB-Flashen die Startauswahl `boot_app0.bin` standardmäßig an **0xE000**. In unserer
Tabelle liegt dort der NVS-Bereich (0x9000–0x18FFF).

Folgen:
- Jedes USB-Flashen konnte zwei NVS-Seiten überschreiben.
- Die eigentliche Startauswahl bei 0x19000 wurde nicht zurückgesetzt. Nach einem Update auf `app1` konnte ein
  USB-Flash weiter die alte Firmware starten.

Behoben durch `board_upload.arduino.boot_app0 = 0x19000` in `platformio.ini`, geprüft an der Liste der
geschriebenen Abbilder. Vorsorglich vor dem nächsten USB-Flashen eine Sicherung der Einstellungen herunterladen.
