# Änderungsverlauf

Kurzfassung der Entwicklung. Einzelheiten stehen in den Commit-Nachrichten.

## 1.3.0 – 26.12.2026

- Tageskurve im Webinterface: Ein Finger zieht jetzt eine Messlinie über die Kurve, die Werte zu dieser Uhrzeit stehen fest
  darüber. Zwei Finger zoomen und verschieben. Am Rand wandert der gezoomte Ausschnitt mit, „+“ zoomt zur Messlinie.
- Bei Datenlücken steht „keine Daten“. Seitenscrollen über dem Diagramm verstellt die Linie nicht. Pfeiltasten gehen auch.

## 1.2.0 – 26.12.2026

- Übersicht im Webinterface: Die Grafik zeigt neben den Momentwerten jetzt auch die Energie von heute in kWh, bei Sonne,
  Haus, Netz (Bezug und Einspeisung) und Akku (geladen und geliefert).

## 1.1.0 – 25.12.2026

- **Werte mit 0 verschwinden vom Display**, zum Beispiel die Sonne bei Nacht. Das gilt für die Zeilen auf „Hauptwerte“ und
  „Heute“ (die übrigen rücken nach oben) und für Großansichten, auch wenn eine davon die Startseite ist: Dann zeigt das
  Display so lange die nächste Seite. Gegen Zappeln: ausgeblendet nach 1 Minute unter 10 W, wieder da nach 5 Sekunden ab
  20 W. Akkustand und fehlende Werte („--“) bleiben immer sichtbar.
- Abschaltbar unter Einstellungen → Anzeige → „Werte mit 0 ausblenden“ (vorher Experteneinstellung nur für Großansichten).

## 1.0.3 – 24.12.2026

- **„Angemeldet bleiben“ hielt nur 12 Stunden** statt 30 Tage, weil danach das kurze Sitzungs-Cookie fehlte und die Prüfung
  abbrach. Jetzt gelten die 30 Tage, auch nach Neustarts. Bestehende Anmeldungen gelten weiter.
- Eigenes Symbol für Startbildschirm, Lesezeichen und Browser-Tab (Anleitung in `docs/Installation.md`). Eine Installation
  als echte App erlaubt Android nur bei Seiten mit HTTPS, das Gerät im Heimnetz hat das nicht.

## 1.0.2 – 23.12.2026

Nur Kleinigkeiten, wer 1.0.1 benutzt, muss nicht aktualisieren.

- „Letztes Update: wurde nicht übernommen“ stand im Expertenmodus immer in der Diagnose, auch wenn alles in Ordnung war.
- Das Eingemessene des Lichtsensors wurde bis zu viermal am Tag gespeichert, obwohl sich an der Rechnung nichts änderte.

## 1.0.1 – 23.12.2026

- **Lichtsensor im Dunkeln:** Bei schummrigem Licht wurde aus dem Messwert glatt 0 Lux, das Display ging aus und die
  Schwellen ließen sich nicht einstellen. Außerdem galt nach jedem Neustart eine andere Lux-Skala. Jetzt bleibt immer ein
  brauchbarer Wert, der Übergang ist stufenlos, und das Eingemessene wird gespeichert. **Einmal nötig:** die Schwellen
  „Display aus“ und „Wieder an“ mit „Jetzt-Wert übernehmen“ neu setzen.
- **Taste am Gerät** hat unter Einstellungen einen eigenen Bereich: Doppelklick wählen, dazu alle festen Tastenfunktionen.
- Nach Update oder Neustart per Knopf erscheint das Startbild auch im dunklen Raum. Nur nach dem täglichen oder einem
  selbst ausgelösten Neustart bleibt das Display dunkel.

## 1.0.0 – 23.12.2026

Erste endgültige Version. Gegenüber 0.9.30 ist am Programm nichts geändert.

**Was das Gerät kann**

- Zeigt Sonne, Hausverbrauch, Akku und Netz auf einem vierzeiligen Display, dazu Tageswerte, Großansichten mit genau
  einem Wert und einen Tipp bei viel Sonne.
- Liest den EcoFlow-Speicher über die Cloud und auf Wunsch einen Shelly-Stromzähler. Es liest nur und verstellt nichts.
- Webinterface fürs Handy, hell oder dunkel: Übersicht, Verlauf mit Tageskurve, Monaten und Jahren, Einstellungen mit
  Hilfetexten, Diagnose, Sicherung und Update.
- Dimmt nach dem Raumlicht, meldet Störungen in Klartext und verbindet sich nach Ausfällen von selbst wieder.
- Einrichtung ohne Computer: Hotspot am Gerät, auf Wunsch mit gedrucktem QR-Zettel.

**Noch nicht am Gerät erprobt**

- Werte mit angeschlossenen PV-Modulen und der Shelly direkt am Hausanschluss: am Einsatzort prüfen (`docs/Installation.md`).
- Rückkehr zur alten Version nach einem defekten Update, Zugang über die offizielle Open API.

## 0.9.30 – 23.12.2026

- Der per Taste geöffnete Einrichtungs-Hotspot schloss sich seit 0.9.23 nie von selbst und kostete dauerhaft Speicher und
  Funkzeit. Jetzt schließt er nach 5 Minuten ohne verbundenes Gerät, spätestens nach 20 Minuten.
- War der Arbeitsspeicher dauerhaft knapp, wartete der Webserver bei jeder Antwort bis zu 2,5 Sekunden (beim Laden der
  Seite bis zu 10 Sekunden). Jetzt nur noch einmal.
- Ein offener Hotspot steht in der Übersicht unter „Verbindungen“, sein Speicherbedarf im Protokoll.

## 0.9.29 – 23.12.2026

- Nach einem Update zeigte eine schon offene Webseite oben weiter die alte Version. Jetzt steht dort immer die Version,
  die das Gerät meldet, und eine veraltete Seite lädt sich einmal selbst neu (nicht bei ungespeicherten Änderungen).
- Nach Update und Neustart wartet die Seite, bis das Gerät wirklich wieder antwortet, statt blind nach 25 Sekunden neu zu
  laden. War es noch nicht im WLAN, hing der Browser und zeigte so lange die alte Seite.
- Hinweis auf die Probeminute nach einem Update. Verworfene Updates stehen in der Diagnose und im Protokoll.
- Langsames Ausliefern der Webseite steht mit Ursache im Protokoll, die Ladezeit im Browser in der Diagnose (Experte).

## 0.9.28 – 23.12.2026

- Aussehen der Webseite wählbar: hell, dunkel oder automatisch (Einstellungen → Aussehen), je Browser. Bisher folgte die
  Seite immer dem Handy oder Computer.

## 0.9.27 – 23.12.2026

- Einstellungen und Diagnose neu geordnet: Jeder Bereich ist ein Eintrag mit Kurzbeschreibung und klappt beim Antippen
  auf. Die Seite ist am Handy damit etwa einen Bildschirm lang statt acht.
- Jede Einstellung neu als „normal“ oder „Experte“ eingestuft. Zum Experten gewandert: Verhalten nach dem Blättern von
  Hand, Zeichensatz, Pfeile am Display-Bild, Feinheiten der LED, täglicher Neustart. „System“ steht jetzt unter Einstellungen.
- Hilfetexte überarbeitet und ergänzt, Fachwörter und lange Beschriftungen entfernt. Felder, die gerade nicht gelten,
  sind ausgeblendet (Nachtzeiten, Shelly, Lichtsensor).
- Größere Schrift (nichts unter 13 px), größere Tippflächen, deutliche Ränder an Feldern und Schaltern.
- Farben neu gerechnet: Haus und Netz waren sich zu ähnlich, vor allem bei Farbsehschwäche. Netz ist jetzt Magenta. Im
  dunklen Modus war weiße Schrift auf hellgrünen Knöpfen kaum lesbar.
- Tageskurve: Der Akkustand hat ein eigenes Feld unter der Leistung (vorher zweite Skala rechts), Zahlen am Handy lesbar.
- Energiefluss: Jede Linie zeigt die richtige Richtung, die Netzlinie lief bisher optisch bis ins Haus.
- Behoben: „Speichern“ in einem Bereich verwarf ungespeicherte Änderungen in anderen. Geänderte Bereiche sind jetzt mit
  „nicht gespeichert“ markiert, beim Verlassen der Seite kommt eine Rückfrage.
- Passwörter lassen sich beim Eintippen anzeigen; das neue Webpasswort wird zur Sicherheit zweimal abgefragt.
- „Abmelden“ ist am Handy aus der unteren Leiste zu Einstellungen → Webpasswort und Abmelden gewandert.
- Tabelle der letzten 31 Tage passt aufs Handy; ein Schatten zeigt, wo eine Tabelle seitlich weitergeht.

## 0.9.26 – 23.12.2026

- Einrichtungsseite blieb auf dem Display hängen, solange der Hotspot offen war – behoben. Ein kurzer Tastendruck oder ein
  Pfeil im Webinterface führt zurück zum Normalbetrieb, spätestens nach 5 Minuten geht es von selbst weiter. Ein
  unbenutzter Hotspot wird dabei gleich geschlossen.
- Taste 5 s halten zeigt abwechselnd die Adresse und die Hotspot-Daten.
- Startbild mit kleiner Geschichte zum Ladebalken: „Die Sonne geht auf“, „Sonne tanken ...“, „Gleich geht's los!“.
- Zeitzone als Auswahl in Klartext.
- „Verlauf löschen“ steht jetzt auf der Seite Verlauf, dazu „Diesen Tag löschen“ direkt unter der Tageskurve.

## 0.9.25 – 23.12.2026

- Startbild für 10 Sekunden: Name, Version und ein Ladebalken (eine Sonne lädt einen Akku). Ein Tastendruck
  überspringt es.
- Großansichten zeigen genau einen Wert, nie Watt und kWh gemischt. Neu: „Akku als Bild“, „Akku geladen heute“, „Akku
  geliefert heute“. „Großanzeige im Wechsel“ entfällt; die gewählten Werte werden beim Update zu einzelnen Seiten.
- Taster zweimal kurz drücken: Info-Seite für 30 Sekunden (einstellbar: Tageswerte, Startseite oder nichts).
- QR-Zettel zum Ausdrucken: Handy verbindet sich ohne Tippen mit dem Einrichtungs-Hotspot. Dafür bleibt das
  Hotspot-Passwort jetzt fest (je Gerät zufällig).
- Verlauf gezielt löschen: einen Tag oder einen Zeitraum, Monats- und Jahressummen werden neu berechnet.
- Nach einem Neustart in der Nacht bleibt das Display dunkel.
- Energiefluss-Grafik ohne das Wort „Speicher“.

## 0.9.24 – 22.12.2026

- Werkseinstellungen löschen jetzt auch den gesamten Verlauf und die Fernhilfe-Aufzeichnung. Bisher blieben sie im Gerät.
- Repository aufgeräumt: eine Firmware, eine Anleitung zur Einrichtung und Übergabe statt neun Phasen, Lastenheft final.

## 0.9.23 – 22.12.2026

- Webinterface nach Stunden träge oder tot, zwei Ursachen behoben: Abgebrochene Webverbindungen hielten bis zu 38 min
  Arbeitsspeicher fest (mit dem Netzwerkcode von Espressif nachgestellt: vier Abbrüche = 32 KB), und eine halb
  angekommene Antwort legte die Seite im Browser für immer lahm.
- Antworten gehen als ganze Pakete hinaus, Neuladen überträgt die Seite nur bei Änderung.
- Hotspot per Taster schloss sich sofort wieder – behoben.
- Einzelne Shelly-Aussetzer sind keine Störung mehr; eine Stundenzeile im Protokoll fasst sie zusammen.
- 50 KB Firmware-Platz frei gemacht.

## 0.9.20 bis 0.9.22 – 21./22.12.2026

- Gesundheitswächter: Ist das Gerät nicht mehr erreichbar, heilt es sich stufenweise selbst.
- WLAN-Trennung mit „Anmeldung abgelaufen“ wird erkannt (die Bibliothek meldete weiter „verbunden“).
- Kein unnötiger Neustart nach längerem Router-Ausfall, WLAN-Puffer begrenzt, keine doppelten Browser-Abfragen.

## 0.9.17 bis 0.9.19 – 20.12.2026

- Fehlercodes mit Erklärung im Webinterface, täglicher Neustart (Standard aus).

## 0.9.13 bis 0.9.16 – 20.12.2026

- Seiten des Displays frei wählbar und sortierbar, jeder Großwert als eigene Seite.
- Tageskurve zum Zoomen, Netz-Kachel mit Richtung, „Angemeldet bleiben“ für 30 Tage.
- Falsche Neustarts „Netz-Aufgabe hängt“ behoben (Rechenfehler), Zeitzone sofort beim Start.

## 0.9.8 bis 0.9.12 – 20.12.2026

- Speichermangel führt nie mehr zum Absturz: Puffer nur bei Bedarf, Prüfung vor jedem TLS-Aufbau, Absturzbericht.
- Ausführliches Protokoll für die Fernhilfe, Verbindungs-Lämpchen, geordnete Einstellungen, wählbare Display-Farbe.

## 0.9.4 bis 0.9.7 – 20.12.2026

- Datenarchiv (Tage, Monate, Jahre, Tageskurven), Auslegung auf 10 Jahre, neue Speicheraufteilung.
- Neuer Webserver, Expertenmodus, Handy-Ansicht, Simulation, Daten löschen, Nachtlicht im Taster.
- Shelly-Anbindung mit allen Messwerten und weiteren Geräten.

## 0.9.0 bis 0.9.3 – 19./20.12.2026

- Erste Fassung: EcoFlow (App-Zugang und Open API), Shelly, LCD-Seiten, Lichtsensor, Taster, Webinterface, Status-LED.
