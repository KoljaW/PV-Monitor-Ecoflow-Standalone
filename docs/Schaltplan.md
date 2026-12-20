# Schaltplan

> Stand: geschrieben, **noch nicht aufgebaut und nicht gemessen**. Bitte beim ersten
> Aufbau die mit ⚠ markierten Punkte mit dem Multimeter prüfen.

## Schaltplan als Zeichnung

![Schaltplan](Schaltplan.svg)

Zum Ausdrucken: [Schaltplan.pdf](Schaltplan.pdf) (eine Seite, quer) · Bild: [Schaltplan.png](Schaltplan.png).
Erzeugt mit `python tools/schaltplan/make_schaltplan.py` (danach PNG/PDF neu erzeugen, siehe Skript-Kopf).

Die Textfassung unten enthält dieselben Verbindungen.

## Übersicht

```
                    USB-Netzteil 5 V / ≥1 A (CE)
                              │
                     USB-C am ESP32-C3 Super Mini
                              │
     ┌────────────────────────┼───────────────────────────────────┐
     │ 5V-Pin                 │ 3V3-Pin                     GND   │
     │                        │                                   │
     │  C1 470 µF + C2 100 nF zwischen 5V und GND (nahe am LCD)   │
     │                        │                                   │
     ├──► HV  Pegelwandler LV ◄┤  (BSS138, 4 Kanäle)               │
     │    HV1 ◄──────────────► LV1 ◄──── GPIO6 (SDA)              │
     │    HV2 ◄──────────────► LV2 ◄──── GPIO7 (SCL)              │
     │     │                                                      │
     │     ├── SDA ┐                                              │
     │     └── SCL ┤  PCF8574-I²C-Adapter am 2004-LCD             │
     ├──────── VCC ┤                                              │
     │      GND ───┘──────────────────────────────────────────────┤
     │                                                            │
     │  Hintergrundbeleuchtung (Jumper „LED“ am Adapter ENTFERNEN) │
     │                                                            │
     │   5V ──┬──────────── E  Q1 BC327 (PNP)                     │
     │        R3 10k        B ──── R2 1k ──── C  Q2 BC337 (NPN)   │
     │        │             │                     B ── R1 1k ── GPIO4
     │        └─────────────┘                     E ── GND        │
     │                      C ──► Jumper-Pin „LCD-Seite“ (Anode)  │
     │                                    GPIO4 ── R4 10k ── GND  │
     │                                                            │
     │  Lichtsensor KY-018:  + ── 3V3,  - ── GND,  S ── GPIO3     │
     │  Taster:  GPIO10 ── Taster ── GND  (interner Pull-up)      │
     │           optional 100 nF parallel zum Taster              │
     │                                                            │
     │  Weiße Status-LED (im beleuchteten Taster eingebaut):      │
     │   GPIO0 ── R5 1k ── B  Q3 BC337/BC547 (NPN)   E ── GND      │
     │   5V ── R7 100 Ω ── LED1 (weiß) ── C  Q3                   │
     │   optional: GPIO0 ── R6 10k ── GND                         │
     └────────────────────────────────────────────────────────────┘
```

## Anschlusstabelle

| ESP32-C3 Super Mini | Ziel | Bemerkung |
|---|---|---|
| 5V | LCD-Adapter VCC, Pegelwandler HV, Emitter Q1, C1/C2 | 5 V direkt vom USB |
| 3V3 | Pegelwandler LV, KY-018 „+“ | |
| GND | alle Massen | sternförmig, kurz |
| GPIO6 | Pegelwandler LV1 → HV1 → LCD SDA | I²C, 100 kHz |
| GPIO7 | Pegelwandler LV2 → HV2 → LCD SCL | |
| GPIO4 | R1 1 kΩ → Basis Q2; R4 10 kΩ nach GND | PWM 5 kHz für die Beleuchtung |
| GPIO3 | KY-018 „S“ | ADC1, 0–2,5 V gut auswertbar |
| GPIO10 | Taster nach GND | interner Pull-up |
| GPIO9 | (BOOT-Taste auf dem Board) | dient nach dem Start als Ersatz-Taster |
| GPIO0 | R5 1 kΩ → Basis Q3 (NPN); optional R6 10 kΩ nach GND | weiße Status-LED im Taster, PWM 5 kHz (dimmbar) |

Gemiedene Pins: GPIO2/8/9 (Startverhalten, GPIO8 = blaue LED, GPIO9 = BOOT-Taste), GPIO18/19 (USB), GPIO20/21 (serielle Konsole).

**Hinweis zu Pinout-Bildern:** Dort steht oft „SDA = GPIO8, SCL = GPIO9“. Das ist nur die Arduino-Voreinstellung;
der ESP32-C3 kann I²C auf jeden freien Pin legen. Hier bewusst **GPIO6/GPIO7**, weil GPIO9 an der BOOT-Taste hängt
(ein Druck würde SCL kurzschließen) und GPIO8 die blaue LED treibt; beide sind außerdem Startpins.
Lage am Board (USB-C oben): links Pin 2 = GPIO6, Pin 3 = GPIO7, Pin 6 = GPIO10; rechts Pin 1–3 = 5V/GND/3,3V,
Pin 4 = GPIO4, Pin 5 = GPIO3.

## Warum ein Pegelwandler nötig ist (Prüfung aus dem Lastenheft)

* Der PCF8574 läuft am LCD mit 5 V. Laut Datenblatt erkennt er „High“ erst ab 0,7 × VDD = **3,5 V**.
  Der ESP32-C3 liefert 3,3 V – das liegt außerhalb der Spezifikation (funktioniert oft, aber nicht sicher).
* Die üblichen Adapter haben **Pull-up-Widerstände nach 5 V** auf SDA/SCL. Ohne Pegelwandler liegen dann
  5 V an den ESP-Pins; der ESP32-C3 ist **nicht 5-V-tolerant**.
* Ergebnis: **Pegelwandler (BSS138-Modul) einbauen.** Er kostet unter 1 € und beseitigt beide Probleme.
  Die Pull-ups auf dem LCD-Adapter (HV-Seite) und auf dem Pegelwandler-Modul reichen; keine zusätzlichen nötig.

## Beleuchtung dimmen

Der Adapter kann die Beleuchtung nur ein-/ausschalten (Transistor an P3). Deshalb:

1. Jumper „LED“ abziehen. ⚠ Mit dem Multimeter prüfen, welcher der beiden Jumper-Pins mit VCC (5 V) verbunden ist –
   der **andere** Pin geht zur Anode (LCD-Pin 15) und wird an den Kollektor von Q1 angeschlossen.
   Der VCC-Pin des Jumpers bleibt frei.
2. Q1 (PNP, BC327) schaltet 5 V auf die Anode („High-Side“). Q2 (NPN, BC337/BC547) übersetzt die 3,3-V-PWM.
3. R4 hält GPIO4 beim Start auf GND → Beleuchtung aus, bis die Firmware übernimmt. R3 sperrt Q1 sicher.
4. Die Firmware lässt P3 am PCF8574 dauerhaft an (der Transistor auf dem Adapter bleibt leitend).

⚠ Strom der Beleuchtung messen (typisch 60–130 mA bei 2004-LCDs mit eingebautem Vorwiderstand). BC327 verträgt 800 mA.

**Ersatz für Q1: BC556B** (PNP, gleiche Beinbelegung C-B-E). Verträgt nur **100 mA** Dauerstrom. Deshalb vorher
messen (Steckbrücke „LED“ ab, Multimeter im mA-Bereich zwischen die beiden Jumper-Stifte, USB an):
bis ca. 90 mA ist der BC556B in Ordnung. Darüber 10 Ω (¼ W) in Reihe zwischen Q1-Kollektor und LED-Stift,
oder BC327-25 / BC807 / 2N2907A verwenden. Die Basisansteuerung (R2 = 1 kΩ, ca. 4 mA) reicht für beide.
Falls das LCD **keinen** Vorwiderstand für die LED hat (selten): 10 Ω in Reihe zum Kollektor von Q1.

## Weiße Status-LED (GPIO0)

Nachträglich eingebaut: Die weiße LED sitzt **im Taster** (beleuchteter Taster). Schaltkontakt und LED sind dabei
getrennte Anschlüsse: Der Kontakt liegt wie bisher an GPIO10/GND, die LED ist über einen NPN-Transistor an GPIO0
geschaltet (Low-Side-Schalter).
**Hinweis:** Viele beleuchtete Taster für 5 V oder 12 V haben den LED-Vorwiderstand schon eingebaut. Dann ist R7
überflüssig oder kann kleiner sein (Datenblatt bzw. Aufdruck des Tasters prüfen).
GPIO0 ist beim ESP32-C3 **kein** Startpin (das sind GPIO2/8/9) – er darf beim Einschalten beliebig liegen.
Die Werte im Schaltplan sind **Empfehlungen**, die tatsächlich verbauten Widerstände kenne ich nicht:

* **R5 1 kΩ** in der Basisleitung: ca. 2,6 mA Basisstrom, reicht für bis zu ca. 100 mA Kollektorstrom.
* **R7 ≈ 100 Ω** begrenzt den LED-Strom: (5 V − ca. 3 V LED − 0,1 V) / 100 Ω ≈ 19 mA.
  Bei einer 3,3-V-Versorgung der LED statt 5 V: ca. 15–22 Ω.
* **R6 10 kΩ** (optional) hält die LED aus, solange GPIO0 beim Start noch offen ist.
  Ohne R6 kann die LED beim Einstecken kurz glimmen – das ist harmlos.

Die Firmware schaltet GPIO0 per PWM (5 kHz, gleiche Kennlinie wie die Beleuchtung). Was die LED anzeigt, wird im
Webinterface unter **Einstellungen → Weiße Status-LED** gewählt (siehe [Wartungsanleitung](Wartungsanleitung.md#weiße-status-led)).

## Lichtsensor

Das KY-018-Modul enthält LDR und 10-kΩ-Widerstand als Spannungsteiler. Je nach Modul liegt der LDR oben oder unten.
**Prüfen:** Webinterface → Einstellungen → Helligkeit zeigt den ca.-Lux-Wert. Hand über den Sensor → der Wert muss
**sinken**. Steigt er, Haken bei „Sensor umgekehrt angeschlossen“ setzen.

Gehäuse: Sensorfenster so setzen, dass kein Licht vom Display auf den LDR fällt (eigener Kanal, schwarz ausgekleidet).

## Stromversorgung

* Netzteil mit CE-Zeichen, 5 V, mindestens 1 A, kurzes gutes USB-C-Kabel (dünne Kabel → Spannungseinbruch beim
  WLAN-Senden → Neustart mit Grund „Unterspannung“ in der Diagnose).
* C1 470 µF/10 V (Elko) und C2 100 nF nahe am LCD-Anschluss puffern die WLAN-Stromspitzen.
