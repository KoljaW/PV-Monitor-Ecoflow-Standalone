# Ideen für eine Hardware-Revision 2 (nicht geplant)

Die aktuelle Hardware ist fertig und wird **nicht** geändert (Lastenheft §3). Diese Liste sammelt nur, was man bei
einem späteren Neubau besser machen würde. Alles hier ist Information, keine Aufgabe.

## Lichtsensor

**Problem der jetzigen Lösung:** Der KY-018 ist ein Spannungsteiler aus Fotowiderstand (LDR) und 10 kΩ. Der
Messeingang des ESP32-C3 misst bei voller Abschwächung nur bis etwa 2,5 V genau und ist bei etwa 2,9 V am Ende. Im
Dunkeln wird der LDR sehr hochohmig, die Spannung steigt Richtung 3,3 V. Bei Abendlicht (ca. 1 Lux) ist der
Eingang deshalb schon am Anschlag. Die Firmware gleicht das ab 0.9.5 mit dem eingebauten Pull-Widerstand des Chips
aus („Dunkelbereich erweitern“). Ein LDR bleibt aber ungenau, temperaturabhängig und von Exemplar zu Exemplar
verschieden.

**Bessere Sensoren** (alle per I²C am vorhandenen Bus auf der 3,3-V-Seite des Pegelwandlers, keine weiteren Pins):

| Sensor | Bereich | Vorteile | Hinweise |
|---|---|---|---|
| **VEML7700** (Vishay) | ca. 0,004 – 120 000 Lux | sehr gute Auflösung im Dunkeln, augenähnliche Empfindlichkeit, günstige Module | **Empfehlung**; Adresse 0x10, kollidiert nicht mit dem LCD (0x20–0x27/0x38–0x3F) |
| **OPT3001** (TI) | 0,01 – 83 000 Lux | augengerecht (Infrarot wird unterdrückt), automatischer Messbereich | Adresse 0x44–0x47 |
| **TSL2591** (ams) | ca. 0,0002 – 88 000 Lux | größter Dynamikbereich | teurer, Adresse 0x29 |
| BH1750 | 1 – 65 000 Lux (feiner im Hochauflösungsmodus) | sehr verbreitet, billig | im Dunkeln schwächer als VEML7700 |
| TEMT6000 (analog) | linear | einfach | gleiches ADC-Problem wie der LDR, nur in kleinerem Maß |

**Wenn es beim LDR bleiben soll:**
- LDR an 3,3 V und Festwiderstand an Masse. Dann bedeutet Dunkelheit eine kleine Spannung, und der ADC misst dort
  gut.
- Festwiderstand ungefähr so groß wählen wie der LDR an der Schaltschwelle, z. B. 47–100 kΩ für etwa 1 Lux.
- 100 nF vom Messeingang nach Masse beruhigt die Messung.

## Weitere Punkte

- **Taster:** Ein zweiter Taster für „zurück“ würde das Blättern am Gerät erleichtern. Im Webinterface gibt es dafür
  ab 0.9.5 die Pfeile am Display-Spiegel.
- **Flash:** Ein Modul mit 8 MB Flash (z. B. ESP32-C3 mit externem 8-MB-Flash oder ESP32-S3) hätte viel mehr Platz
  für Archiv und Firmware. Die Lebensdauer-Rechnung (docs/Datenhaltung.md) gilt für die vorhandenen 4 MB und reicht
  dort für über 10 Jahre.
- **Antenne:** Bei einem C3 Super Mini mit externer Antenne auf festen Sitz des Steckers achten. Viele Boards
  senden bei voller Leistung unsauber; 8,5 dBm hilft oft (Einstellung in der Firmware vorhanden).
- **Uhr:** Ein RTC-Baustein (z. B. DS3231, ebenfalls I²C) hielte die Uhrzeit auch ohne Internet. Im Moment kommt
  die Zeit per NTP.
