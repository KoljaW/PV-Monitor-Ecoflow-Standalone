# Protokollvorlage – PV Monitor

Zum Ausdrucken oder als Kopie ausfüllen (z. B. `Protokoll_ausgefuellt.md`).
**Keine Passwörter, Schlüssel oder E-Mail-Adressen eintragen.**

Firmware-Version: ____________  Datum Beginn: ____________

---

## Phase 0 – EcoFlow am PC

| Punkt | Eintrag |
|---|---|
| Seriennummer (nur erste 4 Zeichen + letzte 2, z. B. `BK11…34`) | |
| Gerätetyp laut Skript (`productName`) | |
| Mehrere Stream-Geräte? Welches ist Hauptgerät? | |
| Open API funktioniert? (ja / nein / nicht getestet) Server: | |
| App-Zugang funktioniert? (ja / nein / nicht getestet) | |
| Erste Werte nach (Sekunden) | |
| Felder, die **fehlen** | |
| Meldungen „Unlesbare Nachricht“ (keine / einzelne / ständig) | |

**Vergleich Situation 1 – Sonne, Akku lädt** (Uhrzeit: ______)

| Wert | App | Skript-Feld | Skript-Wert | passt? |
|---|---|---|---|---|
| Solar gesamt | | powGetPvSum | | |
| PV1 / PV2 / PV3 / PV4 | | powGetPv / Pv2 / Pv3 / Pv4 | | |
| Akkustand % | | cmsBattSoc / bmsBattSoc | | |
| Akku lädt mit … W | | powGetBpCms (Vorzeichen!) | | |
| Akku-Status | lädt | cmsChgDsgState | | |
| Leistung ans Haus | | gridConnectionPower (Vorzeichen!) | | |
| Netz | | powGetSysGrid | | |
| Hausverbrauch | | powGetSysLoad | | |

**Vergleich Situation 2 – Akku liefert** (Uhrzeit: ______)

| Wert | App | Skript-Feld | Skript-Wert | passt? |
|---|---|---|---|---|
| Solar gesamt | | powGetPvSum | | |
| Akkustand % | | cmsBattSoc | | |
| Akku liefert … W | | powGetBpCms (Vorzeichen!) | | |
| Akku-Status | liefert | cmsChgDsgState | | |
| Leistung ans Haus | | gridConnectionPower | | |
| Netz | | powGetSysGrid | | |
| Hausverbrauch | | powGetSysLoad | | |

**Ergebnis Vorzeichen**

| Feld | wie erwartet (+ = laden / + = ans Haus / + = Bezug)? |
|---|---|
| powGetBpCms | ja / nein |
| gridConnectionPower | ja / nein |
| powGetSysGrid | ja / nein / kein Meter in EcoFlow |

| Punkt | Eintrag |
|---|---|
| Shelly-Vergleich (Modell, Wert, steigt bei Wasserkocher?) | |
| Parallelbetrieb: EcoFlow-App lief weiter? | |
| Parallelbetrieb: Home Assistant lief weiter? | |
| captures-ZIP geschickt am | |

---

## Phase 1 – Hardware / Demo

| Punkt | Eintrag |
|---|---|
| COM-Port | |
| LCD-Adresse (0x27 / 0x3F / …) | |
| Umlaute auf Anhieb korrekt? | |
| Taster: kurz / 5 s / 15 s ok? BOOT-Taste ok? | |
| Lichtsensor GPIO3: Spannung hell ____ V, zugehalten ____ V | |
| Beleuchtung: Strom bei voller Helligkeit ____ mA | |
| Dimmen weich? Aus bei Dunkelheit? Flackern/Pfeifen? | |
| 2-Stunden-Lauf ohne Neustart? | |
| Auffälligkeiten | |

---

## Phase 2 – WLAN, Webinterface, Update

| Punkt | Eintrag |
|---|---|
| Hotspot-Seite öffnete sich von selbst? (ja / nur mit 192.168.4.1) | |
| `pvmonitor.local` funktioniert? (PC / Handy) | |
| IP-Adresse (fest im Router?) | |
| Zeichensatz A00 / A02 | |
| Sensor umgekehrt? | |
| Einstellung nach Stecker ziehen erhalten? Letzter Neustart = „Einschalten“? | |
| Sicherung enthält **kein** Passwort? (geprüft mit Strg+F) | |
| Wiederherstellen ok? | |
| Normales Update: „auf Probe“ nach 60 s weg? Platz vorher/nachher | |
| **Absturztest:** Version danach / Platz / Letzter Neustart | |
| Stecker ziehen während Update (optional) | |

---

## Phase 3 – EcoFlow auf dem Gerät

| Punkt | Eintrag |
|---|---|
| Zugang (Open API / App) | |
| Status „verbunden“ nach ____ s | |
| Werte nach Neustart nach ____ s | |
| Umkehrungen gesetzt? (Akku / Stream / EcoFlow-Netz) | |
| WLAN-Ausfall: E01 / Sanduhr / „-- seit“ wie beschrieben? Rückkehr ohne Neustart? | |
| Ganztägig ohne Neustart? Freier Speicher morgens ______ abends ______ | |

**Vergleich LCD ↔ App**

| Situation | Sonne LCD/App | Akku % LCD/App | Richtung LCD/App | Stream ans Haus Web/App | Haus LCD/App |
|---|---|---|---|---|---|
| 1 – lädt | | | | | |
| 2 – liefert | | | | | |

---

## Phase 4 – Shelly und Berechnung

| Punkt | Eintrag |
|---|---|
| Shelly-Modell / Generation (laut „Testen“) | |
| „Im Netz suchen“ hat ihn gefunden? | |
| Wasserkocher-Test: Anstieg um ____ W (nur Hausanschluss) | |
| Richtung richtig / umgekehrt? | |
| Haus laut EcoFlow ____ W / Haus berechnet ____ W (ruhige Last) | |
| Gewählt: Netzwert ______ / Hausverbrauch ______ / Steckdosen zählen ja/nein | |
| Zweite PV-Anlage im Haus? | |
| Shelly aus: nur E05? | |
| Falsches Shelly-Passwort: E06? | |
| Internet aus: Shelly-Wert aktuell, E02, kein Neustart? | |

---

## Phase 5 – Abnahmetests

| Nr. | Test | Datum | ok / nicht ok | Bemerkung |
|---|---|---|---|---|
| T1 | Vergleich sonniger Tag | | | |
| T2 | Router 30 min aus | | | |
| T3 | Stecker ziehen (auch beim Speichern, 5×) | | | |
| T4 | Internet aus, WLAN an | | | |
| T5 | Shelly aus / Stream offline | | | |
| T6 | Falsches Passwort / Schlüssel | | | |
| T7 | Defektes Update | | | |
| T8 | App / HA parallel | | | |
| T9 | Hell / dämmrig / dunkel | | | |
| T10 | Testperson 5 s | | | |
| T11 | Einrichtung < 10 min (Zeit: ____) | | | |
| T12 | Dauerlauf 30 Tage | | | |

**T1 – Messpunkte**

| Uhrzeit | Sonne LCD | Sonne App | Akku LCD | Akku App | Haus LCD | Haus App | Netz LCD | Netz App/Shelly |
|---|---|---|---|---|---|---|---|---|
| | | | | | | | | |
| | | | | | | | | |
| | | | | | | | | |
| | | | | | | | | |
| | | | | | | | | |

**T12 – Dauerlauf**

| Tag | Datum | Starts gesamt | Freier Speicher (min) | Letzter Neustart | Bemerkung |
|---|---|---|---|---|---|
| 0 | | | | | |
| 7 | | | | | |
| 14 | | | | | |
| 21 | | | | | |
| 28 | | | | | |
| 30 | | | | | |

---

## Phase 6 – Zusatzseiten, Tageswerte, Übergabe

| Punkt | Eintrag |
|---|---|
| Eingeschaltete Seiten / Weiterblättern (s) | |
| Tipp-Schwelle (W) / Minuten | |
| Tageswerte Tag 1: Sonne Gerät ____ / App ____ kWh | |
| Tageswerte Tag 2: Sonne Gerät ____ / App ____ kWh | |
| Bezug/Einspeisung Gerät vs. Shelly | |
| Beim Nutzer: Zustimmung eingeholt am | |
| Beim Nutzer: WLAN-Stärke ____ dBm | |
| Beim Nutzer: Hausverbrauch-Einstellung | |
| Übergabe am / Nutzer konnte ablesen? | |

---

## Sonstige Beobachtungen / Wünsche

&nbsp;

&nbsp;

&nbsp;
