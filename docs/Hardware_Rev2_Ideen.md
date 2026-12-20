# Ideen für eine Hardware-Revision 2 (nicht geplant)

Die aktuelle Hardware ist fertig und wird **nicht** geändert (Lastenheft §3). Diese Liste sammelt, was man bei einem
späteren Neubau besser oder zusätzlich machen würde. Alles hier ist Information und Vorschlag, keine Aufgabe.

> Bauteilnamen und Boards stammen aus dem Wissensstand der Entwicklung (Ende 2026). **Vor dem Kauf** prüfen, ob sie
> lieferbar sind, und die Pinbelegung mit dem Datenblatt des gekauften Boards abgleichen. Nichts davon ist aufgebaut
> oder getestet.

## 1. Wo der jetzige ESP32-C3 Super Mini an seine Grenze kommt

| Ressource | Stand 0.9.5 | Bewertung |
|---|---|---|
| Firmware-Platz (1,81 MB je Platz) | ca. 86 % | **Engpass.** Bis zur Warngrenze bei 90 % bleiben etwa 78 KB. |
| Arbeitsspeicher (ca. 320 KB, kein PSRAM) | ausreichend | TLS zu EcoFlow braucht ~40 KB am Stück; große Zusatzbibliotheken werden eng |
| Rechenleistung (1 Kern, 160 MHz) | wenig ausgelastet | viel Luft |
| Datenarchiv (256 KB) | reicht für 10 Jahre Tages-/Monatswerte | keine langen Kurvenarchive möglich |
| Pins | alle sinnvollen belegt | keine Erweiterung ohne Neubau |

Auf dem C3 gehen also weiterhin kleinere Funktionen (Seiten, Auswertungen, LED-Bedingungen). Große Erweiterungen
gehören in Rev 2, etwa eine Home-Assistant-Anbindung, ein Grafikdisplay, ein langes Kurvenarchiv, ein LED-Streifen
oder Töne.

## 2. Mikrocontroller: ESP32-S3 mit 8–16 MB Flash und 8 MB PSRAM (Empfehlung)

| Board | Flash / PSRAM | Vorteile | Nachteile |
|---|---|---|---|
| **Seeed Studio XIAO ESP32-S3** | 8 MB / 8 MB | so klein wie der Super Mini; Buchse für externe Antenne (U.FL); sauber aufgebaut | nur 11 nutzbare Pins (reicht, siehe unten) |
| **ESP32-S3-DevKitC-1 N16R8** bzw. Board mit Modul **ESP32-S3-WROOM-1-N16R8** | 16 MB / 8 MB | Original-Modul von Espressif, sehr viel Platz, viele Pins | deutlich größer |

Was das bringt:
- **2 Kerne mit 240 MHz.** Netzwerk/TLS und Anzeige laufen getrennt, nichts ruckelt.
- **8 MB PSRAM.** Genug Arbeitsspeicher für TLS, große Webseiten, Grafikdisplay und LED-Animationen.
- **8–16 MB Flash.** Größere Firmware-Plätze und ein Archiv im MB-Bereich (siehe Aufteilung).
- **Software:** Gleiche Plattform (Arduino/ESP-IDF). Der Code lässt sich weitgehend übernehmen; anzupassen sind
  `pins.h`, `partitions.csv` und `platformio.ini` (Board, PSRAM).
- Die Bezeichnung **N16R8** bzw. **N8R8** gibt den Speicher an: Flash 16 bzw. 8 MB, PSRAM 8 MB. Varianten ohne „R“
  haben kein PSRAM und sind nicht empfehlenswert.

Nicht empfohlen für „mehr Power“: **ESP32-C6** (WLAN 6/Zigbee, aber kaum schneller als der C3). Interessant nur bei
Bedarf an **5-GHz-WLAN**: **ESP32-C5** (neu, Bibliotheken weniger ausgereift).

### Speicheraufteilung für 8 MB (Vorschlag)

| Bereich | Adresse | Größe | Inhalt |
|---|---|---|---|
| nvs | 0x9000 | 64 KB | wie bisher (Adresse gleich lassen) |
| otadata | 0x19000 | 8 KB | wie bisher (`boot_app0` hierhin!) |
| app0 | 0x20000 | 3 MB | Firmware |
| app1 | 0x320000 | 3 MB | Firmware (Update mit Rückfall) |
| log | 0x620000 | 1,875 MB | Archiv (LittleFS) |

Ein 1,875-MB-Archiv fasst z. B. Tageswerte für Jahrzehnte **und** die 5-Minuten-Kurven eines ganzen Jahres
(2,9 KB pro Tag ≈ 1 MB pro Jahr). Bei 16 MB: Firmware-Plätze je 4 MB, Archiv ca. 7,8 MB. Die Lebensdauer-Rechnung
aus [Datenhaltung.md](Datenhaltung.md) wird mit mehr freien Blöcken entsprechend besser.

### Pinvorschlag für den XIAO ESP32-S3

Startpins des S3 (GPIO0, 3, 45, 46) nur für Unkritisches nutzen.

| Board-Pin | GPIO | Funktion |
|---|---|---|
| D4 / D5 | 5 / 6 | I²C SDA / SCL (Standard des XIAO): LCD, Lichtsensor, Uhr |
| D0 | 1 | Display-Beleuchtung (PWM, über Transistor wie bisher) |
| D1 | 2 | Datenleitung LED-Streifen (über Pegelwandler, siehe 4) |
| D3 | 4 | Summer (PWM, über Transistor) |
| D8 | 7 | LED in Taster 1 (PWM, über Transistor) |
| D9 | 8 | LED in Taster 2 (PWM, über Transistor) |
| D10 | 9 | Taster 1 (gegen GND, interner Pull-up) |
| D6 | 43 | Taster 2 (gegen GND, interner Pull-up); Serielle Ausgabe dann über USB |
| D2 / D7 | 3 / 44 | frei (GPIO3 ist Startpin, nur unkritisch nutzen) |

Ein analoger Lichtsensor ist nicht mehr nötig, wenn ein I²C-Lichtsensor (siehe 6) verbaut wird.

## 3. Summer für Töne

**Empfehlung: passiver Summer**, also ein Magnet-Summer ohne eingebauten Tongenerator. Ein Beispiel ist das Modul
**KY-006** (passt zur KY-Reihe) oder ein einzelner 12-mm-Magnet-Summer für 3–5 V.

- **Passiv statt aktiv:** Ein aktiver Summer kann nur *einen* festen Piepton. Ein passiver Summer spielt jede Tonhöhe,
  die die Firmware per PWM erzeugt. Damit gehen kurze Melodien wie „Gong“, „Hinweis“ oder „Störung“.
- **Ansteuerung:** über einen NPN-Transistor (z. B. BC337) mit 1 kΩ an der Basis und einer **Freilaufdiode**
  (1N4148) parallel zum Summer. Die Diode schützt vor der Spannungsspitze der Spule. Strom ca. 20–40 mA an 5 V.
  Eine reine Piezoscheibe ginge direkt am Pin, ist aber leiser.
- **Software:** Töne über die eingebaute PWM des ESP32 (`ledc`). Keine zusätzliche Bibliothek nötig, wenige KB Code.
  Lautstärke grob über das Tastverhältnis einstellbar.
- **Regeln:** Töne nur bei Ereignissen, die sich lohnen, z. B. „viel Sonne, jetzt waschen“ oder eine Störung. Eine
  **Ruhezeit** (Nacht) ist Pflicht. Ton im Webinterface abschaltbar und pro Ereignis wählbar, wie die LED-Matrix.

## 4. LED-Streifen mit 8 adressierbaren LEDs

**Empfehlung:** fertiger Streifen bzw. „Stick“ mit 8 × **WS2812B** (5050) oder **SK6812**. SK6812 gibt es auch als
**RGBW** mit echtem Weiß, was für eine Wohnung angenehmer ist.

**Strom (wichtig für das Netzteil):**
- Eine WS2812B braucht bei vollem Weiß bis ca. **60 mA**, also 8 LEDs bis ca. **480 mA**.
- Die Firmware begrenzt die Gesamthelligkeit, z. B. auf 25 % (8 LEDs dann höchstens ca. 120 mA). Für Anzeigen in
  der Wohnung ist das mehr als hell genug. Die Grenze rechnet die Firmware fest ein und lässt sie nicht über eine
  Einstellung aufheben.
- Rechnung für das ganze Gerät: ESP32-S3 mit WLAN bis ca. 350 mA (Spitzen), LCD-Beleuchtung ca. 50–150 mA,
  Streifen bei 25 % ca. 120 mA, Summer ca. 30 mA, zusammen **ca. 0,7 A Spitze**. Für Rev 2 darum ein
  **geprüftes 5-V-Netzteil mit 2 A** vorsehen statt 1 A.

**Anschluss:**
- Streifen an **5 V**, **470–1000 µF** Elko direkt an der Einspeisung des Streifens.
- **330 Ω** in der Datenleitung.
- **Pegelwandler für die Datenleitung:** Der ESP liefert 3,3 V, der Streifen erwartet bei 5 V etwa 3,5 V für „High“.
  Empfehlung **74AHCT1G125** (ein Gatter) oder **74AHCT125**. Der vorhandene BSS138-Wandler ist für die schnellen
  800-kHz-Signale ungeeignet.

**Software, sparsam:** Espressifs Komponente **`led_strip`** (ESP-IDF, nutzt die RMT-Hardware, Lizenz Apache-2.0).
Sie ist klein, die CPU ist während der Übertragung frei, und die Lizenz ist unproblematisch. Nicht empfohlen:
Adafruit NeoPixel (Lizenz LGPL, siehe Regeln in `CLAUDE.md`) und FastLED (MIT, aber deutlich größer). Arbeitsspeicher
pro LED: 3–4 Byte, also praktisch nichts.

**Ideen für die Anzeige:**
- Akkustand als Balken (8 Stufen)
- Energiefluss in Farben: gelb = Sonne, grün = Einspeisung, rot = Netzbezug
- Störung als kurzes rotes Blinken

Die Belegung lässt sich wie die heutige LED-Matrix im Webinterface einstellen, mit Nachtabschaltung und Dimmen mit dem
Lichtsensor.

## 5. Zweiter Taster mit LED

Wie der jetzige Taster (siehe unten, Abschnitt 8): **beleuchteter Taster**, z. B. 12 oder 16 mm.

- Schaltkontakt: GPIO gegen GND, interner Pull-up, optional 100 nF parallel.
- LED: über NPN-Transistor per PWM (wie die jetzige weiße LED). Achtung: Viele beleuchtete Taster für 5 V oder 12 V
  haben den **Vorwiderstand schon eingebaut**. Datenblatt prüfen, sonst zusätzlich ca. 100 Ω an 5 V.
- Bedienidee: Taster 1 = vor/aufwecken, Taster 2 = zurück. Langes Drücken von Taster 2 könnte z. B. den Ton
  stummschalten. Seine LED zeigt eine eigene Bedingung, z. B. „Ton aus“ oder „Netzbezug“.

## 6. Lichtsensor

**Problem der jetzigen Lösung:** Der KY-018 ist ein Spannungsteiler aus Fotowiderstand (LDR) und 10 kΩ. Der
Messeingang des ESP32-C3 misst bei voller Abschwächung nur bis etwa 2,5 V genau und ist bei etwa 2,9 V am Ende. Im
Dunkeln wird der LDR sehr hochohmig, und die Spannung steigt Richtung 3,3 V. Bei Abendlicht (ca. 1 Lux) ist der
Eingang deshalb schon am Anschlag. Die Firmware gleicht das ab 0.9.5 mit dem eingebauten Pull-Widerstand des Chips
aus („Dunkelbereich erweitern“). Ein LDR bleibt aber ungenau, temperaturabhängig und von Exemplar zu Exemplar
verschieden.

**Bessere Sensoren.** Alle hängen am I²C-Bus auf der 3,3-V-Seite und brauchen keine weiteren Pins.

| Sensor | Bereich | Vorteile | Hinweise |
|---|---|---|---|
| **VEML7700** (Vishay) | ca. 0,004 – 120 000 Lux | sehr gute Auflösung im Dunkeln, augenähnliche Empfindlichkeit, günstige Module | **Empfehlung**; Adresse 0x10, keine Überschneidung mit dem LCD (0x20–0x27/0x38–0x3F) |
| **OPT3001** (TI) | 0,01 – 83 000 Lux | augengerecht (Infrarot wird unterdrückt), automatischer Messbereich | Adresse 0x44–0x47 |
| **TSL2591** (ams) | ca. 0,0002 – 88 000 Lux | größter Dynamikbereich | teurer, Adresse 0x29 |
| BH1750 | 1 – 65 000 Lux (feiner im Hochauflösungsmodus) | sehr verbreitet, billig | im Dunkeln schwächer als VEML7700 |
| TEMT6000 (analog) | linear | einfach | gleiches ADC-Problem wie der LDR, nur in kleinerem Maß |

**Falls es beim LDR bleibt:**
- LDR an 3,3 V und Festwiderstand an Masse. Dann bedeutet Dunkelheit eine *kleine* Spannung, und dort misst der ADC
  gut.
- Den Festwiderstand ungefähr so groß wählen wie den LDR an der Schaltschwelle, z. B. 47–100 kΩ für etwa 1 Lux.
- 100 nF vom Messeingang nach Masse beruhigt die Messung.

## 7. Weitere Punkte

- **Uhr:** Ein RTC-Baustein wie der DS3231 (I²C, Adresse 0x68, mit Knopfzelle) hält die Uhrzeit auch ohne Internet.
  Heute kommt die Zeit nur per NTP.
- **Display:** Mit PSRAM käme statt des 2004-LCD ein farbiges TFT in Frage, z. B. 3,5″ mit ST7796 oder ILI9488 über
  SPI. Darauf ließen sich Energiefluss und Tageskurve direkt am Gerät zeigen. Dafür werden einige Pins mehr gebraucht
  (beim XIAO knapp, eher mit dem DevKitC-1).
- **Antenne:** Bei externer Antenne auf festen Sitz des U.FL-Steckers achten. Den Antennenfuß nicht direkt am
  Metallgehäuse oder Netzteil platzieren.
- **Netzteil:** 5 V / 2 A, geprüft (CE), mit gutem Kabel (siehe Abschnitt 4).

## 8. Zur jetzigen Hardware (Rev 1, fertig)

- Die **weiße Status-LED sitzt im Taster** (beleuchteter Taster). Der Taster leuchtet also selbst. Dadurch ist er im
  Dunkeln leicht zu finden, wenn die LED mit „schwach“ oder einem ruhigen Lebenszeichen eingestellt ist.
- Rev 2 übernimmt dieses Prinzip für beide Taster.
