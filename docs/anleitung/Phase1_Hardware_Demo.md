# Phase 1 – Hardware aufbauen und im Demo-Modus testen

**Ziel:** Das Gerät steht vollständig verdrahtet auf dem Tisch. LCD, Taster, Lichtsensor und Dimmen
funktionieren – mit **simulierten** Werten, ganz ohne WLAN, EcoFlow-Konto und Shelly.

**Grundprinzip:** Wir bauen **in Stufen** auf und testen **nach jeder Stufe**. Tritt ein Fehler auf, liegt er
dann fast sicher an der zuletzt eingebauten Stufe.

**Voraussetzung:** [Vorbereitung am PC](Vorbereitung_PC.md) erledigt (der Build für `esp32c3` endet mit SUCCESS).
Phase 0 muss nicht fertig sein.

**Werkzeug:** Lötkolben (ca. 330 °C, bleihaltiges oder bleifreies Lot), Seitenschneider, Abisolierzange,
**Multimeter**, Lochrasterplatine oder Steckbrett (Breadboard) für den ersten Test, Litze in mehreren Farben.

**Teile:** siehe [Stückliste](../Stueckliste.md). Den **gezeichneten Schaltplan** beim Aufbau daneben legen:
[Schaltplan.pdf](../Schaltplan.pdf) zum Ausdrucken (eine Seite quer) oder [Schaltplan.png](../Schaltplan.png).

> **Empfehlung:** Erst alles auf einem **Steckbrett** aufbauen und testen, **danach** auf Lochraster löten.
> Die Stufen unten gelten für beides.

> **Sicherheit:** Es wird nur mit 5 V aus dem USB gearbeitet – ungefährlich. Trotzdem: **Umbauen nur ohne USB-Kabel.**
> Ein Kurzschluss zwischen 5 V und GND kann den USB-Anschluss des PCs oder das Board beschädigen.

---

## Farbcode-Vorschlag für die Litze

| Farbe | Leitung |
|---|---|
| rot | 5 V |
| orange | 3,3 V |
| schwarz | GND (Masse) |
| blau | SDA |
| gelb | SCL |
| grün | Taster |
| weiß | Lichtsensor |
| violett | Beleuchtung (PWM) |

---

## Stufe 1: Nur das ESP32-Board – Firmware aufspielen

### 1.1 Stiftleisten anlöten (falls nicht schon dran)

1. Die beiden Stiftleisten in ein Steckbrett stecken (lange Seite nach unten).
2. Das Board von oben auflegen – **USB-Buchse nach außen**, Beschriftung nach oben.
3. Je einen Eckpin anlöten, prüfen, dass das Board gerade sitzt, dann die übrigen Pins.
4. Sichtprüfung mit Lupe/Handykamera: keine Lotbrücken zwischen Nachbarpins.

### 1.2 Board mit dem PC verbinden

1. USB-C-**Datenkabel** verwenden (manche Kabel können nur laden – dann passiert gar nichts).
2. Board in den PC stecken. Eine kleine LED auf dem Board leuchtet (rot = Strom).
3. **Windows:** Windows-Taste → `Geräte-Manager` → öffnen → **Anschlüsse (COM & LPT)** aufklappen.

> **Erwartet:** Ein Eintrag wie **„USB Serial Device (COM5)“** oder **„USB JTAG/serial debug unit“**. Die Nummer
> (hier COM5) notieren.
>
> **Wenn nicht** (kein neuer Eintrag):
> 1. Anderes Kabel probieren (häufigste Ursache!).
> 2. Anderen USB-Anschluss am PC (direkt am PC, nicht am Hub).
> 3. **Download-Modus erzwingen:** Kabel ziehen → auf dem Board die Taste **BOOT** (auch „B“ oder „9“) gedrückt
>    halten → Kabel einstecken → BOOT loslassen. Jetzt sollte ein COM-Port erscheinen.

macOS: Im Terminal `ls /dev/cu.usbmodem*` → es erscheint z. B. `/dev/cu.usbmodem1101`.
Linux: `ls /dev/ttyACM*` → `/dev/ttyACM0`. Falls „Permission denied“ beim Hochladen:
`sudo usermod -a -G dialout $USER`, danach ab- und wieder anmelden.

### 1.3 Demo-Firmware aufspielen

Die Demo-Firmware zeigt simulierte Werte, ohne dass ein Konto eingerichtet ist.

1. VS Code öffnen. Falls das Projekt nicht schon offen ist: **File → Open Folder…** → `C:\PV-Monitor` → **Ordner auswählen**.
2. Links auf das **PlatformIO-Symbol** (Ameisenkopf) klicken.
3. Unter **PROJECT TASKS** den Eintrag **esp32c3_demo** aufklappen (**nicht** `esp32c3_absturztest`!).
4. **Beim allerersten Aufspielen** (fabrikneues Board) das Board in den Download-Modus bringen – sonst findet das
   Hochladen das Board meist nicht:
   1. USB-Kabel abziehen.
   2. Die Taste **BOOT** (auch „B“ oder „9“) auf dem Board **gedrückt halten**.
   3. USB-Kabel einstecken, dann BOOT **loslassen**.
   > Später (wenn unsere Firmware schon läuft) ist das in der Regel nicht mehr nötig.
5. **General → Upload** anklicken.
6. Im Terminal unten läuft der Bau, danach das Hochladen:

> **Erwartet** am Ende:
> ```
> Writing at 0x000f0000... (100 %)
> Wrote ... bytes ...
> Hash of data verified.
> Leaving...
> Hard resetting via RTS pin...
> ========== [SUCCESS] Took ... seconds ==========
> ```
>
> Nach dem Hochladen im Download-Modus einmal die Taste **RESET** („R“/„RST“) drücken (oder USB kurz abziehen),
> damit die neue Firmware startet.
>
> **Wenn nicht:**
>
> | Meldung | Lösung |
> |---|---|
> | `Failed to connect to ESP32-C3: No serial data received` | Download-Modus erzwingen (Schritt 4), dann erneut **Upload**. |
> | `could not open port 'COM5': PermissionError` | Ein anderes Programm (z. B. ein offener Monitor, Arduino IDE, Cura) belegt den Port → schließen. Im VS-Code-Terminal mit dem Mülleimer-Symbol alte Monitor-Fenster beenden. |
> | mehrere COM-Ports, falscher gewählt | In `platformio.ini` unter `[env]` die Zeile `upload_port = COM5` ergänzen (Ihre Nummer). |

### 1.4 Seriellen Monitor öffnen

Der serielle Monitor zeigt, was das Gerät gerade tut (das Protokoll).

1. Unter **esp32c3_demo → General → Monitor** anklicken.
2. Einmal **RESET** auf dem Board drücken, damit der Start von Anfang an zu sehen ist.

> **Erwartet** (vorne steht die Laufzeit in Sekunden, `I` = Info, `W` = Warnung):
> ```
> +0s I sys    PV Monitor 0.9.0, Start #1, Grund: Einschalten, Partition app0
> +0s I cfg    Keine Einstellungen gefunden - Einrichtung nötig
> +0s W lcd    Kein LCD am I2C-Bus gefunden
> +0s I wifi   Hotspot PV-Monitor-133C geöffnet (Ersteinrichtung)
> +10s W lcd   Kein LCD gefunden (SDA GPIO6 / SCL GPIO7, Pegelwandler, 5 V am LCD prüfen)
> ```
> „Kein LCD“ ist **richtig** – es ist ja noch keins angeschlossen. Die Meldung wiederholt sich alle 10 Minuten;
> das Gerät sucht im Hintergrund weiter. Fehlen die ersten Zeilen (der USB-Anschluss meldet sich nach dem Start
> erst neu an), ist das ebenfalls normal.
>
> **Wenn nichts erscheint:** Nach einem RESET dauert es 1–2 s, bis der USB-Port wieder da ist; die ersten Zeilen
> können fehlen. Dann im Monitor-Fenster **Strg+T** und danach **Strg+R** drücken oder das Monitor-Terminal
> schließen und neu öffnen. Der Monitor beendet sich mit **Strg+C**.

3. Monitor beenden (**Strg+C**) und **USB-Kabel ziehen**, bevor Sie weiterbauen.

✅ **Stufe 1 fertig**, wenn Upload SUCCESS meldet und die Startzeilen im Monitor erscheinen.

---

## Stufe 2: Strom verteilen, Pegelwandler und LCD

In dieser Stufe bleibt der **Jumper „LED“ auf dem LCD-Adapter noch gesteckt** – die Beleuchtung ist dann
einfach immer an. Gedimmt wird erst in Stufe 5.

### 2.1 Den LCD-Adapter kennenlernen

Auf der Rückseite des LCD sitzt die kleine Platine mit dem Chip **PCF8574**. Sie hat:

* 4 Anschlüsse: **GND, VCC, SDA, SCL**
* einen blauen **Drehregler** (Kontrast)
* einen **Jumper** (2 Stifte mit Steckbrücke), beschriftet „LED“ oder ohne Beschriftung, an der Schmalseite

### 2.2 Stromschienen

1. Auf dem Steckbrett: Board-Pin **5V** → rote Schiene, Board-Pin **GND** → schwarze Schiene.
2. Board-Pin **3V3** → eine zweite, getrennte Schiene (orange).
3. **C1 (470 µF Elko)** zwischen 5-V-Schiene und GND stecken. **Polung beachten:** Der Elko hat auf einer Seite
   einen hellen Streifen mit „–“ – diese Seite an **GND**. Falsch herum kann ein Elko platzen.
4. **C2 (100 nF, Keramik, ohne Polung)** ebenfalls zwischen 5 V und GND, möglichst nah an der Stelle, an der später das LCD angeschlossen wird.

### 2.2b Wo welcher Pin am Board ist

Board so hinlegen, dass die **USB-C-Buchse oben** ist und die Bauteile zu Ihnen zeigen:

| Linke Reihe (von oben) | genutzt für | | Rechte Reihe (von oben) | genutzt für |
|---|---|---|---|---|
| GPIO5 | – | | **5V** | 5-V-Schiene |
| **GPIO6** | **SDA** → Pegelwandler LV1 | | **GND** | GND-Schiene |
| **GPIO7** | **SCL** → Pegelwandler LV2 | | **3,3V** | 3V3-Schiene |
| GPIO8 | – (nicht benutzen) | | **GPIO4** | Beleuchtung (R1) |
| GPIO9 | – (nicht benutzen) | | **GPIO3** | Lichtsensor „S“ |
| **GPIO10** | **Taster** | | GPIO2 | – |
| GPIO20 | – | | GPIO1 | – |
| GPIO21 | – | | GPIO0 | – |

> **Warum nicht GPIO8/GPIO9 für SDA/SCL, wie es auf vielen Pinout-Bildern steht?** Diese Beschriftung ist nur die
> Arduino-Voreinstellung. Beim ESP32-C3 kann I²C auf **jeden** freien Pin gelegt werden. GPIO8 und GPIO9 sind
> schlecht geeignet:
> * **GPIO9** hängt an der **BOOT-Taste**: Ein Druck darauf würde die SCL-Leitung kurzschließen. Außerdem nutzt die
>   Firmware die BOOT-Taste als Ersatz-Taster.
> * **GPIO8** treibt auf dem Board die **blaue LED**. Sie belastet die Leitung und würde bei jedem Datenbit flackern.
> * Beide sind **Startpins**: Ihr Pegel beim Einschalten entscheidet, ob der Chip normal startet oder auf ein Update
>   wartet.
>
> GPIO6 und GPIO7 sind frei von all dem und liegen direkt nebeneinander. Die Firmware ist darauf eingestellt
> (`src/pins.h`). Die Aufdrucke MISO/MOSI/SS auf dem Bild betreffen SPI, das hier nicht benutzt wird.

### 2.3 Pegelwandler (BSS138-Modul)

Das Modul hat eine Seite **LV** (low voltage, 3,3 V) und eine Seite **HV** (high voltage, 5 V).

| Modul-Pin | Verbinden mit |
|---|---|
| LV | 3V3-Schiene (orange) |
| HV | 5V-Schiene (rot) |
| GND (beide Seiten, falls zwei vorhanden) | GND-Schiene |
| LV1 | ESP **GPIO6** (blau) |
| LV2 | ESP **GPIO7** (gelb) |
| HV1 | LCD-Adapter **SDA** (blau) |
| HV2 | LCD-Adapter **SCL** (gelb) |

> Die Kanäle 3 und 4 bleiben frei.

### 2.4 LCD anschließen

| LCD-Adapter | Verbinden mit |
|---|---|
| GND | GND-Schiene |
| VCC | 5V-Schiene |
| SDA | Pegelwandler HV1 |
| SCL | Pegelwandler HV2 |

### 2.5 Kontrolle mit dem Multimeter – **vor** dem Einstecken

Multimeter auf **Durchgang** (Piepser) stellen, USB ist **nicht** eingesteckt:

1. Eine Messspitze an **5V**, die andere an **GND** → darf **nicht** piepen (sonst Kurzschluss – suchen!).
   Kurzes Piepen beim Berühren ist normal (der Elko lädt sich auf), Dauerton nicht.
2. **3V3** gegen **GND** → darf nicht dauerhaft piepen.
3. **5V** gegen **3V3** → darf nicht piepen.
4. ESP-**GPIO6** gegen LCD-**SDA** → darf **nicht** piepen (der Pegelwandler liegt dazwischen). ESP-GPIO6 gegen
   Pegelwandler-**LV1** → muss piepen.

### 2.6 Einschalten und testen

1. USB einstecken.
2. Seriellen Monitor öffnen (**esp32c3_demo → General → Monitor**), RESET drücken.

> **Erwartet** im Monitor:
> ```
> +0s I lcd    LCD an Adresse 0x27
> ```
> (oder `0x3F` – beides ist richtig, die Firmware sucht selbst).
>
> **Erwartet** auf dem LCD: Zuerst „PV Monitor … startet …“, danach für **eine Minute** die Hotspot-Daten:
> ```
> Einrichtung: WLAN
> PV-Monitor-A1B2
> Passwort: k7mq2xpr
> dann 192.168.4.1
> ```
> Nach einer Minute (oder sofort nach einem **kurzen** Druck auf BOOT) erscheinen die **simulierten Werte** (die
> Demo-Firmware startet die Simulation bei jedem Einschalten), z. B.
> ```
> Sonne:         640 W
> Haus:          310 W
> Akku:   87 %    lädt
> Netzbezug:       0 W
> ```
> Im Wechsel (5 s) kann die Meldung „Bitte einrichten“ erscheinen – das ist richtig, WLAN ist noch nicht eingerichtet.

**Kontrast einstellen:** Mit einem kleinen Schraubendreher den blauen Drehregler langsam drehen, bis die Schrift
klar und der Hintergrund der Zeichen nicht mehr als graue Kästchen zu sehen ist.

**Wenn nicht:**

| Beobachtung | Ursache / Lösung |
|---|---|
| Beleuchtung an, aber nichts zu sehen | **Kontrast** drehen (häufigste Ursache!). In beide Richtungen probieren. |
| Obere Zeilen voller Kästchen, sonst nichts | Kontrast passt, aber das LCD bekommt keine Daten → Monitor prüfen: „Kein LCD am I2C-Bus“? Dann SDA/SCL vertauscht oder Pegelwandler LV/HV verwechselt. |
| Monitor: `Kein LCD am I2C-Bus gefunden` bzw. `Kein LCD gefunden …` | USB ziehen. SDA ↔ SCL vertauscht? LV an 3V3 und HV an 5V? GND am Pegelwandler verbunden? |
| Monitor: `I2C-Fehler beim Schreiben (Verkabelung/Pegelwandler prüfen)` | Wackelkontakt; Steckbrett-Kontakte, Litze zu lang (über 30 cm)? |
| Umlaute (ä, ö, ü) sehen falsch aus | Normal möglich, wird in Phase 2 über den Zeichensatz (A00/A02) eingestellt. Notieren. |
| Board startet ständig neu | Netzteil/USB-Port zu schwach oder Kurzschluss → Multimeter-Prüfung 2.5 wiederholen. |

✅ **Stufe 2 fertig**, wenn die Demo-Werte gut lesbar auf dem LCD stehen. Ergebnis (Adresse 0x27/0x3F, Umlaute ok?)
in die [Protokollvorlage](Protokollvorlage.md).

---

## Stufe 3: Taster

1. USB ziehen.
2. Ein Beinchen des Tasters an **GPIO10**, das andere an **GND**. Mehr nicht – der Widerstand (Pull-up) ist im Chip.
   (4-beinige Taster: Die jeweils gegenüberliegenden Beinchen sind meist intern verbunden. Mit dem Multimeter
   prüfen: Zwei Beinchen wählen, die **nur beim Drücken** piepen.)
3. Optional: 100-nF-Kondensator parallel zum Taster (entprellt zusätzlich).
4. USB einstecken, warten, bis die Demo-Werte erscheinen.

**Tests:**

| Aktion | Erwartet |
|---|---|
| Taster **kurz** drücken | Die Anzeige springt zur nächsten Seite. Werksseitig ist nur die Seite „Hauptwerte“ eingestellt – dann bleibt sie einfach stehen (weitere Seiten schalten Sie in Phase 6 zu). Ist die Anzeige dunkel/aus, weckt der kurze Druck sie nur für 30 s auf. |
| Taster **5 s halten** | Ab 5 s erscheint: „Jetzt loslassen: Einrichtung öffnen / Weiter halten: Werkseinst. in 10“ mit Countdown. |
| … dann **loslassen** (vor 15 s) | Die Hotspot-Daten erscheinen für 10 Minuten (kurzer Druck kehrt zurück). Im Monitor: `Taster 5 s: Einrichtungs-Hotspot geöffnet`. |
| Taster **15 s halten** | „Werkseinstellungen werden geladen“ → Neustart. Im Demo-Build danach wieder simulierte Werte. *(Nur einmal testen.)* |
| Die **BOOT**-Taste auf dem Board | macht nach dem Start dasselbe wie der Taster (Ersatz, falls der Taster ausfällt). |

**Wenn der Taster nichts tut:** Mit dem Multimeter (Durchgang) GPIO10-Pin gegen GND messen und dabei drücken →
muss piepen. Sonst falsche Beinchen des Tasters gewählt.

✅ **Stufe 3 fertig**, wenn kurz/5 s/15 s wie beschrieben funktionieren.

---

## Stufe 4: Lichtsensor (KY-018)

1. USB ziehen.
2. Anschlüsse am Modul (Beschriftung auf der Platine, manchmal winzig):

   | KY-018 | Verbinden mit |
   |---|---|
   | `S` (Signal) | **GPIO3** (weiß) |
   | `+` bzw. mittlerer Pin | **3V3** – **nicht** 5 V! |
   | `–` | GND |

   > **Wichtig:** 3V3, nicht 5V. Mit 5 V könnte der Eingang des ESP32 mehr als 3,3 V sehen.

3. USB einstecken, warten bis Demo-Werte erscheinen (Beleuchtung regelt sich jetzt nach Licht – mit gestecktem
   Jumper sehen Sie die Regelung aber noch **nicht**, das kommt in Stufe 5).

**Messung mit dem Multimeter** (auf **Gleichspannung 20 V**, schwarz an GND, rot an GPIO3):

| Licht | typischer Wert |
|---|---|
| Zimmer hell / Lampe darauf | 0,3 – 1,5 V **oder** 2 – 3 V (je nach Modul) |
| Sensor mit dem Finger zuhalten | deutlich **anderer** Wert als hell |

Notieren Sie beide Werte in die Protokollvorlage. Wird die Spannung bei Dunkelheit **größer**, ist bei vielen
KY-018 der Fotowiderstand auf der Masseseite: dann in Phase 2 den Haken „Sensor umgekehrt angeschlossen“ setzen.
Die Schwellen für Ein/Aus stellen Sie in Phase 2, C3 per Knopfdruck am Aufstellort ein.

✅ **Stufe 4 fertig**, wenn sich die Spannung an GPIO3 zwischen hell und zugehalten deutlich (mindestens 0,5 V) ändert.

---

## Stufe 5: Dimmbare Beleuchtung

Hier wird die Beleuchtung vom Adapter abgetrennt und über zwei Transistoren regelbar gemacht.

### 5.1 Jumper untersuchen (mit dem Multimeter)

1. USB ziehen. **Jumper „LED“ abziehen** (gut aufheben).
2. Multimeter auf **Durchgang**.
3. Messspitze 1 an den Adapter-Pin **VCC**. Mit Messspitze 2 nacheinander die beiden Jumper-Stifte antippen.
   * Der Stift, der **piept**, ist der **VCC-Stift** → bleibt **frei**, nichts anschließen.
   * Der andere ist der **LED-Stift** (geht zur Anode der Beleuchtung, LCD-Pin 15).
4. Mit einem Stück Klebeband oder Edding markieren, welcher Stift der LED-Stift ist.

> Piept **keiner**: Multimeter auf Spannungsmessung, USB einstecken, je Stift gegen GND messen. Der Stift mit 5 V ist
> der VCC-Stift. USB wieder ziehen.

### 5.1b Strom der Beleuchtung messen (wichtig, wenn Sie einen BC556B als Q1 nehmen)

Der BC556B verträgt dauerhaft nur 100 mA, der BC327 dagegen 800 mA. Darum vorher messen:

1. USB gezogen, Steckbrücke „LED“ ist ab.
2. Multimeter auf **mA** (200-mA-Bereich), rote Messleitung in die **mA-Buchse** stecken.
3. Je eine Messspitze an einen der beiden Jumper-Stifte halten (oder mit Krokodilklemmen festklemmen).
   Das Multimeter ersetzt jetzt die Steckbrücke.
4. USB einstecken. Die Beleuchtung leuchtet, das Multimeter zeigt den Strom. Wert notieren.
5. USB ziehen, rote Messleitung zurück in die **V-Buchse**.

| Gemessen | Was tun |
|---|---|
| bis ca. 90 mA | BC556B ist in Ordnung |
| über 90 mA | entweder **10 Ω (¼ W)** zwischen Q1-Kollektor und LED-Stift einfügen (Beleuchtung wird etwas dunkler, danach erneut messen), oder einen **BC327-25 / BC807 / 2N2907A** besorgen |

### 5.2 Transistoren erkennen

Beide Transistoren (TO-92-Gehäuse, halbrund) haben 3 Beine. Mit der **flachen, beschrifteten Seite zu Ihnen**,
Beine nach unten, gilt für **BC327, BC556, BC337 und BC547** von links nach rechts:

```
   ┌───────┐
   │ BC327 │   flache Seite zu Ihnen
   └┬──┬──┬┘
    C  B  E    (Kollektor, Basis, Emitter)
```

> Bitte trotzdem kurz im Datenblatt Ihres Herstellers nachsehen (Suche „BC327 datasheet pinout“) – sehr selten
> gibt es abweichende Belegungen.

### 5.3 Aufbau

Q1 = **BC327** oder **BC556B** (PNP, siehe 5.1b), Q2 = **BC337** oder **BC547** (NPN). Nicht verwechseln – die
Aufschrift lesen (PNP und NPN sehen gleich aus).

| Von | Nach |
|---|---|
| Q1 **E** (Emitter) | 5V-Schiene |
| R3 10 kΩ | zwischen Q1 **E** und Q1 **B** |
| R2 1 kΩ | zwischen Q1 **B** und Q2 **C** |
| Q1 **C** (Kollektor) | markierter **LED-Stift** am LCD-Adapter (violett) |
| Q2 **E** | GND |
| R1 1 kΩ | zwischen ESP **GPIO4** und Q2 **B** |
| R4 10 kΩ | zwischen ESP **GPIO4** und GND |

Widerstandswerte erkennen: 1 kΩ = braun-schwarz-rot(-gold), 10 kΩ = braun-schwarz-orange(-gold). Im Zweifel mit dem
Multimeter (Ohm-Bereich) messen.

### 5.4 Prüfen vor dem Einschalten

Multimeter auf Durchgang, USB gezogen:

1. Q1-Emitter gegen 5V → piept.
2. Q2-Emitter gegen GND → piept.
3. Q1-Kollektor gegen LED-Stift → piept.
4. 5V gegen GND → kein Dauerton.

### 5.5 Testen

1. USB einstecken.

> **Erwartet:** Gleich nach dem Einstecken geht die Beleuchtung auf mittlere Helligkeit und regelt sich dann
> innerhalb weniger Sekunden auf das Raumlicht ein. Vor dem Start (die ersten Bruchteile einer Sekunde) bleibt sie aus – dafür sorgt R4.

| Test | Erwartet |
|---|---|
| Normales Zimmerlicht | Beleuchtung mittel bis hell |
| Taschenlampe/Handylicht direkt auf den Sensor | Beleuchtung wird über einige Sekunden **heller** (weich, nicht springend) |
| Sensor mit der Hand abdecken | Beleuchtung wird langsam **dunkler** |
| Sensor ganz abdunkeln (z. B. schwarze Kappe/Dose) und **2 min** warten | Anzeige geht **aus** (Nacht) |
| … dann kurz Taster drücken | Beleuchtung geht für 30 s gedämpft an |
| Kappe wieder abnehmen | Anzeige geht nach kurzer Zeit wieder an |

**Wenn nicht:**

| Beobachtung | Ursache / Lösung |
|---|---|
| Beleuchtung bleibt **immer aus** | Q1/Q2 vertauscht? Beine C/B/E falsch? LED-Stift und VCC-Stift verwechselt? Mit gestecktem Jumper testen: Leuchtet es dann, liegt der Fehler in der Transistorschaltung. |
| Beleuchtung **immer voll an**, regelt nicht | Q2 C-E kurzgeschlossen? R4 vergessen und GPIO4 nicht verbunden? Ist der Jumper noch gesteckt? |
| Wird **heller**, wenn man den Sensor abdeckt | Sensor ist umgekehrt → in Phase 2: Einstellungen → Helligkeit → „Sensor umgekehrt angeschlossen“. Notieren. |
| Leises Pfeifen/Flimmern | Bei manchen LCDs normal bei kleiner Helligkeit. Notieren. |

### 5.6 Strom messen (für die Protokollvorlage)

1. USB ziehen. Die Verbindung Q1-Kollektor → LED-Stift auftrennen.
2. Multimeter auf **mA (200 mA-Bereich)**, rote Leitung in die mA-Buchse. Multimeter **in Reihe** dazwischen schalten.
3. USB einstecken, Taschenlampe auf den Sensor (volle Helligkeit).
4. Wert ablesen und notieren (typisch 60–130 mA). Über 200 mA: Bitte melden.
5. USB ziehen, Verbindung wiederherstellen, Multimeter-Leitung zurück in die V-Buchse stecken.

✅ **Stufe 5 fertig**, wenn die Beleuchtung weich dem Licht folgt und bei Dunkelheit ausgeht.

---

## Stufe 5b: Weiße Status-LED (GPIO0)

Die LED ist **im Taster eingebaut** (beleuchteter Taster) und hängt über einen NPN-Transistor an GPIO0
(Schaltplan: Bereich „WEISSE STATUS-LED“). Die LED-Anschlüsse des Tasters sind von seinem Schaltkontakt getrennt.
Den richtigen Anschluss erkennen Sie am Aufdruck „+“/„−“ oder am Datenblatt. Hat der Taster schon einen
eingebauten Vorwiderstand (häufig bei 5-V- oder 12-V-Ausführungen), entfällt R7.

### 5b.1 Aufbau prüfen (ohne Strom)

1. Transistor Q3 erkennen wie in 5.2 (flache Seite vorn, Beine unten: C – B – E bei BC337/BC547).
2. **Emitter** an GND, **Basis** über R5 (ca. 1 kΩ) an GPIO0.
3. **Kollektor** an die **Kathode** der LED im Taster („−“).
4. **Anode** („+“) über den Vorwiderstand R7 an 5 V (bzw. direkt, wenn der Taster einen eingebauten Vorwiderstand hat).
5. Multimeter auf Ohm: GPIO0 ↔ GND darf **kein** Kurzschluss sein (mit R6: ca. 10 kΩ, sonst sehr hochohmig).

> Welchen Vorwiderstand haben Sie verbaut? Empfehlung: ca. 100 Ω an 5 V (≈ 19 mA). Ist die LED später auch bei
> „Helligkeit 100 %“ zu dunkel oder zu grell, lässt sich das im Webinterface ausgleichen – ein anderer Widerstand
> ist nur nötig, wenn die LED warm wird.

### 5b.2 Testen

1. USB einstecken. **Erwartung:** die LED leuchtet beim Start etwa 1 Sekunde schwach (Lebenszeichen),
   dann geht sie aus (ohne Überschuss bleibt sie aus).
2. Ab [Phase 2](Phase2_WLAN_Web_Update.md) (Webinterface): **Einstellungen → Weiße Status-LED → „LED testen“**.
   **Erwartung:** die LED blinkt 5 Sekunden schnell.
3. Simulation „sonniger Tag“ wählen (Phase 2, Teil F) → nach der Tipp-Wartezeit leuchtet die LED.
   Szenario mit Störung → die LED blitzt alle 2 Sekunden kurz auf.
4. Sensor abdecken, bis das Display ausgeht → die LED glimmt nur noch ganz schwach (**Nachtlicht im Taster**, ab
   0.9.6, Standard 3 %; unter Einstellungen → Status-LED änderbar, 0 = aus).

**Wenn die LED nie leuchtet:** LED verpolt (umdrehen), Q3 verdreht (C/E vertauscht), oder Basiswiderstand fehlt.
**Wenn die LED immer leuchtet:** Kollektor–Emitter kurzgeschlossen oder LED direkt an GND statt an den Kollektor.

✅ **Stufe 5b fertig**, wenn die LED beim Start kurz leuchtet und „LED testen“ sie blinken lässt.

---

## Stufe 6: Simulation und Dauertest

Das Gerät läuft jetzt komplett. Lassen Sie es **mindestens 2 Stunden** (ideal: über Nacht) laufen.

Die **Szenarien** der Simulation (Sonne, Wolken, Akku leer/voll, veraltete Werte, Zugang abgelehnt, Stream offline, …)
werden über das Webinterface umgeschaltet – das kommt in [Phase 2](Phase2_WLAN_Web_Update.md), Teil F.

Danach prüfen:

- [ ] Das Display zeigt noch Werte (keine Kästchen/Zeichensalat).
- [ ] Im seriellen Monitor steht etwa jede Stunde eine Zeile `Laufzeit … h, freier Speicher …`.
      Die Zahl „min“ darf sich nach der ersten Stunde nicht mehr deutlich verkleinern.
- [ ] Kein unerwarteter Neustart (im Monitor würde wieder „PV Monitor 0.9.0, Start #…“ erscheinen).

---

## Auf Lochraster übertragen (wenn auf dem Steckbrett alles läuft)

1. Bauteile so platzieren wie auf dem Steckbrett; das ESP-Board auf **Buchsenleisten** stecken (austauschbar).
2. Erst Stromschienen (5V, 3V3, GND) löten, Durchgangsprüfung wie in 2.5.
3. Dann Stufe für Stufe wie oben löten und **nach jeder Stufe** wieder testen.
4. Für das LCD eine 4-polige Steckverbindung (Dupont oder JST) verwenden – so kann das Gehäuse geöffnet werden.
5. Lichtsensor mit etwas Abstand zum LCD und mit eigenem, abgeschirmtem Fenster im Gehäuse.
6. Zugentlastung für das USB-Kabel (Kabelbinder durch zwei Löcher).

---

## Abschluss-Checkliste Phase 1

- [ ] Demo-Firmware per USB aufgespielt, Monitor zeigt Startzeilen
- [ ] LCD zeigt die Demo-Werte gut lesbar (Kontrast eingestellt), Adresse notiert
- [ ] Taster: kurz / 5 s / 15 s funktionieren, BOOT-Taste ebenfalls
- [ ] Lichtsensor: Spannung hell/dunkel gemessen und notiert
- [ ] Beleuchtung dimmt weich und geht bei Dunkelheit aus; Strom gemessen
- [ ] Weiße Status-LED: leuchtet beim Start kurz, „LED testen“ lässt sie blinken
- [ ] 2 Stunden ohne Neustart gelaufen
- [ ] Alles in der [Protokollvorlage](Protokollvorlage.md) eingetragen

Weiter mit [Phase 2](Phase2_WLAN_Web_Update.md).
