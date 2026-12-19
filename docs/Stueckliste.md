# Stückliste

| # | Bauteil | Anzahl | Hinweis |
|---|---|---|---|
| 1 | ESP32-C3 Super Mini (4 MB Flash) | 1 | vorhanden |
| 2 | LCD 2004 (HD44780) mit I²C-Adapter PCF8574 | 1 | vorhanden; Zeichensatz A00 oder A02 (im Webinterface wählbar) |
| 3 | Pegelwandler 4 Kanäle, BSS138 (bidirektional) | 1 | für SDA/SCL, siehe Schaltplan |
| 4 | Lichtsensor-Modul KY-018 (LDR + 10 kΩ) | 1 | vorhanden |
| 5 | Taster, gut erreichbar (z. B. 12 mm, rastend NICHT) | 1 | Druckpunkt deutlich, ggf. mit Kappe |
| 6 | Transistor BC327-25 (PNP) – oder BC556B | 1 | High-Side-Schalter Beleuchtung. BC556B nur bis ca. 90 mA Beleuchtungsstrom (vorher messen, siehe Schaltplan) |
| 7 | Transistor BC337-25 oder BC547 (NPN) | 1 | Treiber |
| 8 | Widerstand 1 kΩ | 2 | R1, R2 |
| 9 | Widerstand 10 kΩ | 2 | R3, R4 |
| 10 | Elko 470 µF / 10 V | 1 | C1 |
| 10a | LED weiß (3 oder 5 mm) | 1 | LED1, Status-LED an GPIO0 |
| 10b | Transistor BC337-25 oder BC547 (NPN) | 1 | Q3, schaltet die Status-LED |
| 10c | Widerstand 1 kΩ / ca. 100 Ω / 10 kΩ (optional) | je 1 | R5 (Basis), R7 (LED-Strom), R6 (Pull-down) |
| 11 | Keramik-Kondensator 100 nF | 2 | C2, optional am Taster |
| 12 | USB-Netzteil 5 V ≥ 1 A, CE, + USB-C-Kabel (kurz, ≥ AWG 24) | 1 | |
| 13 | Lochrasterplatine / Steckleisten / Litze | – | |
| 14 | Gehäuse (Standfuß oder Wandhalter), Zugentlastung, Sensorfenster | 1 | z. B. 3D-Druck |

Ungefähre Kosten der Zusatzteile (3, 6–11): unter 3 €.
