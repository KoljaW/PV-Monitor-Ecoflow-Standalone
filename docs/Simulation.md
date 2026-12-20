# Simulation („freies Spiel“)

Ab Version 0.9.6 ersetzt die **Simulation** den früheren Demo-Modus. Sie spielt mit erfundenen, sich ständig
bewegenden Werten einen Tag durch. So lassen sich alle Funktionen ausprobieren, ohne echte Anlage: Anzeige,
Seiten, Großanzeige, Tipp, Status-LED, Fehlermeldungen, Tageswerte, Tageskurve und Webinterface.

> **Kurz:** Diagnose → Expertenmodus an → Karte „Simulation (freies Spiel)“ → „Simulation starten“.
> Beenden über den lila Hinweis oben im Webinterface („Beenden“) oder in derselben Karte.

## Was die Simulation tut

| Bereich | Simuliert |
|---|---|
| Sonne | 4 Eingänge (2 × Süd, 1 × Ost, 1 × West), Tagesgang nach Uhrzeit **und Jahreszeit** (Winter: kurzer Tag, wenig Leistung), ziehende Wolken, trübe und sonnige Tage. Höchstens 500 W je Eingang. |
| Haus | Grundlast, Kühlschrank im Takt, Licht am Abend, zufällig startende Geräte je nach Tageszeit: Wasserkocher, Kaffeemaschine, Mikrowelle, Herd (taktet), Waschmaschine (heizt am Anfang), Spülmaschine, Staubsauger, Föhn, Fernseher, Computer. |
| Akku | Ladestand mit 1,92 kWh, Laden bis 1200 W, Entladegrenze 10 %, Wirkungsgrad 95 %. Voll: Sonne wird abgeregelt bzw. eingespeist. Leer: nur noch Sonne, das Netz übernimmt. |
| Stream | regelt auf ca. 10 W Netzbezug, höchstens 800 W ins Hausnetz, mit kurzer Verzögerung (Lastsprünge sieht man kurz am Netz). |
| Steckdosen | Steckdose 1 der Stream: Gefriertruhe (70 W im Takt). |
| Netz / Shelly | Bezug oder Einspeisung am Zähler, jede Sekunde (wie der Shelly); EcoFlow-Werte alle 3 s. |
| Sonstiges | Haupt-/Nebengerät, Anzahl Geräte, WLAN-Stärke der Stream (schwankt leicht). |

**Wichtig:** Das ist ein vereinfachtes Modell für Tests. Es ist **kein** Abbild des echten Regelverhaltens der
Stream. Die Zahlen oben (Ladeleistung, Entladegrenze, Regelziel, Modulleistung) sind Annahmen für glaubhafte Werte,
keine gemessenen Gerätedaten.

## Szenarien

| Nr. | Szenario | wozu |
|---|---|---|
| 0 | wechselhaft | Normalfall: Wolken, Geräte, Akku puffert |
| 1 | sonniger Tag | viel Überschuss, Tipp „Viel Sonne“, LED-Muster |
| 2 | trüber Tag | wenig Sonne, Akku leert sich |
| 3 | Akku fast leer | Start bei 12 %, Netzbezug |
| 4 | Akku voll | Start bei 97 %, Einspeisung |
| 5 | viel Verbrauch | dreimal so viele Geräte, „Hoher Verbrauch“ |
| 6 | Störung: EcoFlow-Werte veralten | nach 30 s keine neuen Werte → Sanduhr, E04, „--“ |
| 7 | Störung: Stream offline | E04 |
| 8 | Störung: EcoFlow-Zugang abgelehnt | E03 |
| 9 | Störung: Shelly antwortet nicht | Shelly-Meldung, Netz von EcoFlow |
| 10 | Stream als Nebengerät | Nebengerät-Hinweis |

## Einstellungen der Simulation

| Einstellung | Bedeutung |
|---|---|
| Zeitraffer | Echtzeit, 10-, 60- oder 360-fach (4 min = 1 Tag). Die Tageswerte (kWh) zählen nach simulierter Zeit; die Tageskurve folgt der simulierten Uhrzeit. Die Uhr des Geräts bleibt echt. |
| Startuhrzeit | jetzt (echte Uhrzeit) oder fest (z. B. 06:00, um einen ganzen Tag zu sehen). |
| Selbst beenden nach | 15 min bis 4 h oder nie. Schützt davor, die Simulation zu vergessen. |

Änderungen wirken sofort („Änderungen übernehmen“); Szenario, Zeitraffer oder Startzeit beginnen den simulierten Tag
neu. Die Selbstabschaltung zählt ab der letzten Änderung.

## Woran man sie erkennt

- **Webinterface:** lila Hinweis oben auf jeder Seite, mit Szenario und Restzeit. Die Quellen heißen „Simulation“.
- **LCD:** alle 10 Sekunden steht 1 Sekunde lang „** SIMULATION **“ in der ersten Zeile. Die Infoseite zeigt
  „SIMULATION hh:mm“ mit der simulierten Uhrzeit.
- **Protokoll:** „Simulation an/geändert/aus“.

## Was mit echten Daten passiert (Regeln)

1. **Echte Werte werden nicht genommen**, auch wenn EcoFlow und Shelly erreichbar sind. Die EcoFlow-Verbindung wird
   getrennt, der Shelly nicht abgefragt.
2. **Nichts Simuliertes kommt in den Flash.** Keine Tageswerte, keine 31-Tage-Liste, keine Kurve, kein Archiv.
   Simulierte Tageswerte und die simulierte Tageskurve liegen nur im Arbeitsspeicher.
3. **Beim Start** sichert das Gerät die echten Tageswerte (über die Schreibbremse).
4. **Beim Beenden** (Knopf, Selbstabschaltung oder Neustart) sind alle simulierten Werte, Tageswerte und Kurven weg.
   Die echten Tageswerte laufen weiter und bekommen den Vermerk „Lücke“, weil für die Zeit der Simulation echte Werte
   fehlen. Die echte Tageskurve hat für diese Zeit keine Abschnitte.
5. **Ein abgeschlossener echter Tag** (Mitternacht während der Simulation) wird trotzdem ins Archiv geschrieben.
6. **Nach einem Neustart ist die Simulation immer aus** – sie wird nie gespeichert. Ausnahme: Die **Demo-Firmware**
   (`esp32c3_demo`) startet sie bei jedem Einschalten (ohne Selbstabschaltung), damit Phase 1 ohne Konto Werte zeigt.
7. Die Simulation sendet **nichts** an EcoFlow oder den Shelly.

## Verlauf während der Simulation

Die Simulation zeichnet eine **eigene Tageskurve** auf (nur im Arbeitsspeicher, ca. 3 KB, nur solange sie läuft). Unter
**Verlauf → Heute** sehen Sie während der Simulation diese Kurve mit dem Hinweis „Simulierte Kurve“ (ab 0.9.13) und können
sie auch als CSV laden (Dateiname endet auf `-simuliert`). Beim Beenden wird sie verworfen, und „Heute“ zeigt wieder die
echte Aufzeichnung (mit einer Lücke für die Zeit der Simulation). Frühere Tage, Monate und Jahre bleiben immer echt.

## Was die Simulation an Speicher kostet (gemessen 0.9.13)

| Speicher | Kosten | Bemerkung |
|---|---|---|
| Programmspeicher (Flash) | ca. 8 KB | 0,5 % der Firmware (Rechenmodell ca. 5,2 KB, Quelle ca. 2,8 KB) |
| Arbeitsspeicher, Simulation aus | unter 0,1 KB | nur Zustandsfelder |
| Arbeitsspeicher, Simulation läuft | ca. 4 KB Stapel der Aufgabe `sim` + ca. 3 KB Kurve | wird beim Beenden zurückgegeben |
| Rechenzeit | ein kurzer Rechenschritt je Sekunde | nur solange sie läuft |

Eine eigene Firmware ohne Simulation würde nur ca. 8 KB Programmspeicher sparen und im Normalbetrieb keinen
Arbeitsspeicher. Das lohnt den Aufwand (zweite Firmware, zweite Prüfung) nicht – die Simulation bleibt drin.

## Technik

| Teil | Datei |
|---|---|
| Rechenmodell (am PC getestet) | `lib/pvcore/src/simulator.h/.cpp`, Tests `simulator_*` und `lcd_shows_simulation_clearly` |
| Quelle in der Firmware (ersetzt EcoFlow und Shelly) | `src/sim_source.cpp` (`simStart`, `simStop`) |
| Zustand (nur Arbeitsspeicher) | `SimState` in `src/app_state.h` |
| Tageswerte/Kurve getrennt | `src/main.cpp` (`simEnergy`, `simRec`) |
| Webadresse | `POST /api/sim` `{on, scenario, speed, startMin, autoOffMin}`; Zustand in `/api/status` → `sim` |

Die Simulation läuft ab 0.9.9 in ihrer **eigenen Aufgabe `sim`** (4 KB Stapel, nur solange sie läuft). Bis 0.9.8 lief sie in
der EcoFlow-Aufgabe; hing diese gerade in einem Verbindungsaufbau (bis ca. 40 s) oder war der abgesicherte Modus an,
startete die Simulation nicht oder erst spät. Jetzt geht sie immer. Solange sie läuft, ruhen die echten Quellen, und
was eine echte Quelle noch zu Ende bringt, wird verworfen (`efSetState`/`efApplyUpdates` mit `fromSim`, `setShelly`).
Sie schreibt in denselben Datenspeicher wie echte Quellen. Berechnung, Anzeige, LED und Webinterface merken davon nichts – darum testet die Simulation die
echten Wege.
