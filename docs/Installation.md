# Einrichtung und Übergabe

Für die Person, die das Gerät einrichtet. Vor Ort dauert es etwa 30 Minuten, davon 10 für die Einrichtung selbst.

## 1. Zu Hause vorbereiten

### Kurztest (10 Minuten)

- [ ] Neueste Firmware eingespielt (Diagnose → Gerät → Version), siehe [Flashen.md](Flashen.md)
- [ ] Stecker ziehen, 10 s warten, einstecken: Das Gerät verbindet sich allein, die Einstellungen sind noch da
- [ ] Startbild mit Ladebalken erscheint etwa 10 s
- [ ] Taste kurz: nächste Seite bzw. Display geht an; zweimal kurz: Info-Seite
- [ ] Taste 5 s halten: Adresse und Hotspot-Daten wechseln sich ab. Taste kurz: zurück zu den Werten
- [ ] Raum abdunkeln: Display dimmt und geht nach der Wartezeit aus

### QR-Zettel drucken

- [ ] **Diagnose → QR-Zettel für die Einrichtung** → anzeigen → **Drucken**, einmal mit dem Handy ausprobieren und zum Gerät
      legen. Er gilt auch nach den Werkseinstellungen und später bei einem Routertausch.

### Gerät leeren

- [ ] **Werkseinstellungen** (Taste 15 s halten, bis der Countdown abgelaufen ist). Damit sind WLAN, alle Passwörter,
      Einstellungen und der gesamte Verlauf gelöscht.

### Vorab klären

- [ ] **Zustimmung** der Kontoinhaberin oder des Kontoinhabers, dass die EcoFlow-Zugangsdaten verschlüsselt auf dem
      Gerät liegen
- [ ] EcoFlow-E-Mail und -Passwort (wie in der App) – oder Access-/Secret-Key der Open API
      (<https://developer-eu.ecoflow.com>, Freischaltung dauert einige Tage)
- [ ] **Seriennummer** des Speichers (EcoFlow-App → Gerät → Geräteinfo). Bei mehreren Geräten die des **Hauptgeräts**
- [ ] WLAN-Name und -Passwort (2,4 GHz)
- [ ] Shelly: IP-Adresse (im Router fest vergeben) und Passwort, falls gesetzt
- [ ] Mitnehmen: Gerät, Netzteil mit Kabel, ausgedruckte [Kurzanleitung](Kurzanleitung.html) mit eingetragener
      Telefonnummer, Handy

## 2. Vor Ort einrichten

1. **Platz wählen:** Steckdose, gutes WLAN, Display auf Augenhöhe, Lichtsensor nicht direkt zu Lampe oder Fenster.
2. Netzteil einstecken. Das Display zeigt den Hotspot `PV-Monitor-XXXX` und sein Passwort.
3. Mit dem Handy verbinden: QR-Zettel scannen oder WLAN-Name und Passwort vom Display eingeben. Die Einrichtungsseite öffnet sich selbst (sonst `http://192.168.4.1`).
4. WLAN wählen, Passwort eingeben → **Verbinden**. Das Display zeigt `pvmonitor.local` und die IP-Adresse.
5. **Webpasswort** vergeben und beim Einrichter notieren (nicht in der Kurzanleitung).
6. **EcoFlow:** E-Mail, Passwort, Zustimmungs-Haken, Seriennummer → **Speichern und testen**. Es müssen echte Werte
   erscheinen.
7. **Shelly:** „Im Netz suchen“ oder IP eintragen → **Testen** → Speichern. Oder überspringen.
8. **Anzeige:** Werksseitig zeigt das Display nur die Hauptwerte. Das ist für ältere Nutzer am einfachsten. → Fertig.

## 3. Vor Ort prüfen (wichtig)

Die Testanlage hatte **keine PV-Module** und einen Shelly, der nicht am Hausanschluss misst. Deshalb hier einmal genau
hinsehen. Alles steht unter **Diagnose → Expertenmodus an → Vergleich**.

| Prüfen | So | Wenn es nicht stimmt |
|---|---|---|
| **Sonne** | Display und EcoFlow-App nebeneinander, 1–2 min | bitte melden (mit Protokoll) |
| **Akku lädt / liefert** | gleiche Richtung wie in der App | Einstellungen → Berechnung → „Akku-Vorzeichen umkehren“ |
| **Speicher ans Hausnetz** (Übersicht → Weitere Werte) | „liefert“, wenn der Speicher Strom ins Haus gibt | „Speicher-Vorzeichen umkehren“ |
| **Shelly misst am Hausanschluss** | Wasserkocher an: Netzbezug steigt um ca. 2 kW | „Netzwert: nur EcoFlow“ wählen |
| **Richtung des Shelly** | bei Überschuss steht „Einspeisung“, der Rohwert ist negativ | „Shelly-Vorzeichen umkehren“ |
| **Haus** | „Haus laut EcoFlow“ und „Haus berechnet“ bei ruhiger Last etwa gleich (± 30 W) | „Hausverbrauch: berechnet“ wählen, wenn der EcoFlow-Wert falsch ist |

Hinweise:

- Der Monitor rechnet mit der Summe aller drei Phasen, wie der Stromzähler.
- Verbraucher an den Steckdosen des Speichers: Haken „Steckdosen zum Hausverbrauch zählen“ setzen.
- Eine zweite PV-Anlage ohne Messung kann der Monitor nicht kennen. Dann ist „Haus laut EcoFlow“ meist besser.
- Faustregel: Haus ≈ Netzbezug + Lieferung des Speichers (bei Einspeisung: Lieferung − Einspeisung).

Danach:

- [ ] **Helligkeit** am Platz einstellen: Einstellungen → Helligkeit. Raum so dunkel machen, wie das Display ausgehen
      soll → „Jetzt-Wert übernehmen“ bei „Aus, wenn dunkler als“; dann das Licht, bei dem es angehen soll → dasselbe bei
      „Wieder an, wenn heller als“. Der zweite Messbereich für Dunkelheit misst sich beim ersten Dämmerlicht ein; am
      nächsten Abend also noch einmal prüfen.
- [ ] **WLAN-Stärke** (Diagnose → Gerät) besser als −75 dBm, sonst anderer Platz ([Hilfe](Wartungsanleitung.md#schwaches-wlan-signalstärke))
- [ ] **Sicherung** herunterladen (Diagnose → Einstellungen sichern) und beim Einrichter ablegen
- [ ] Am Handy des Nutzers `http://pvmonitor.local` öffnen, auf Wunsch mit „Angemeldet bleiben“ anmelden und als Symbol auf den
      Startbildschirm legen: **Android (Chrome)** Menü ⋮ → „Zum Startbildschirm hinzufügen“, **iPhone (Safari)** Teilen →
      „Zum Home-Bildschirm“. Unter Android öffnet das Symbol die Seite in Chrome; eine echte App lässt Android nur bei
      HTTPS-Seiten zu. Immer dieselbe Adresse benutzen, die Anmeldung gilt je Adresse (Name oder IP).

## 4. Seiten und Status-LED (nach Wunsch)

**Einstellungen → Anzeige → Seiten und Reihenfolge.** Nummer 1 ist die Startseite. Seiten hinzufügen, am Griff ziehen
oder mit ✕ entfernen. Empfehlung für ältere Nutzer: Hauptwerte als Startseite, dazu nur „Tipp bei viel Sonne“, und
„Automatisch weiterblättern“ auf 0. Der Tipp erscheint dann bei Überschuss von selbst.

Für schlechte Augen: „Groß: …“-Seiten zeigen je genau einen Wert über das ganze Display, z. B. „Akkustand (%)“ oder
„Akku als Bild“.

**Status-LED im Taster** (Einstellungen → Weiße Status-LED): am einfachsten eine Vorlage wählen. Standard: leuchtet bei viel
Sonne, blitzt bei einer Meldung. Andere Bedeutung bitte in die Kurzanleitung schreiben.

## 5. Übergabe (5 Minuten)

Mit der Kurzanleitung in der Hand, nur das Nötigste:

1. „**Sonne**: so viel machen die Module gerade. **Haus**: so viel verbrauchen Sie gerade.“
2. „**Akku**: wie voll der Speicher ist, und ob er lädt oder liefert.“
3. „**Netzbezug**: Sie kaufen Strom. **Einspeisung**: Sie geben Strom ab.“
4. „Eine **Sanduhr** heißt: der Wert ist etwas älter. **--** heißt: gerade kein Wert.“
5. „Steht eine **Meldung** da, zuerst den Router prüfen. Das Gerät versucht es selbst weiter.“
6. „Taste **kurz** drücken, nicht lange halten. Im Dunkeln geht das Display aus, das ist richtig.“

Zum Schluss den Nutzer selbst ablesen lassen, ob die Sonne liefert und ob Strom gekauft wird.

## 6. Danach beobachten

- Nach 1–2 Tagen nachfragen: Helligkeit angenehm? Kommt der Tipp zu oft?
- **Fernhilfe:** Am Telefon die Taste zweimal kurz drücken und die Info-Seite vorlesen lassen. Das Gerät ist nur im Heimnetz erreichbar (keine Portfreigabe). Protokoll herunterladen und schicken
  lassen, es enthält keine Passwörter: [Wartungsanleitung](Wartungsanleitung.md#fernhilfe--was-man-sich-schicken-lässt).
- Kommt ein viertes PV-Modul dazu, ist nichts einzustellen; der Eingang erscheint von selbst.
- Vor einer Weitergabe des Geräts: Werkseinstellungen (Abschnitt 1).
