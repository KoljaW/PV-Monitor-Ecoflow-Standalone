# Installation beim Nutzer (für den Einrichter)

Ziel: unter 10 Minuten. Vorher zu Hause erledigen: Firmware flashen, EcoFlow-Zugang testen (Phase 0).

## 0. Vorab klären

* **Zustimmung** der Kontoinhaberin/des Kontoinhabers einholen, dass Zugangsdaten auf dem Gerät liegen.
  Standard ist der **EcoFlow-Login** (E-Mail + Passwort wie in der App) – sofort nutzbar; das Passwort liegt dann
  verschlüsselt auf dem Gerät (nie im Protokoll oder in der Sicherung).
  Optional: **Open API** (Access-/Secret-Key), dann liegt das Kontopasswort nicht auf dem Gerät.
  Schlüssel erzeugen: <https://developer-eu.ecoflow.com> → mit dem EcoFlow-Konto anmelden → Entwickler-Zugang
  beantragen (Freischaltung kann einige Tage dauern) → Access Key / Secret Key.
* WLAN-Name und -Passwort (2,4 GHz!), Seriennummer der Stream (**Hauptgerät**, steht in der App unter Geräteinfo).
* Im Router feste IP für den Shelly vergeben.

## 1. Einrichtung

1. Netzteil einstecken. Das LCD zeigt Hotspot-Name `PV-Monitor-XXXX` und Passwort.
2. Mit dem Handy verbinden. Die Einrichtungsseite öffnet sich selbst (sonst `http://192.168.4.1`).
3. WLAN aus der Liste wählen, Passwort eingeben → „Verbinden“. Das LCD zeigt `pvmonitor.local` und die IP.
4. Webpasswort vergeben (notieren, z. B. in der Kurzanleitung beim Einrichter).
5. EcoFlow: Zugang wählen, Daten + Seriennummer → „Speichern und testen“. Es müssen echte Werte erscheinen;
   mit der EcoFlow-App vergleichen.
6. Shelly: „Im Netz suchen“ oder IP eintragen → „Testen“ → Speichern. Oder überspringen.
7. Anzeige wählen (werksseitig nur die Seite „Hauptwerte“; Seiten und Reihenfolge frei wählbar) → Fertig.

## 2. Prüfen am Shelly 3EM (Lastenheft 4.2)

* **Misst er am Hausanschluss?** Großen Verbraucher (Wasserkocher) einschalten: Netzbezug muss um ~2 kW steigen.
  Steigt er nicht, misst der Shelly an einem Unterverteiler → „Netzwert: nur EcoFlow“ wählen.
* **Stimmt die Richtung?** Bei Sonnenüberschuss muss der Shelly **negativ** (Einspeisung) zeigen.
  Diagnose → Vergleich: „Netz laut Shelly (roh)“. Falls falsch: Einstellungen → Berechnung → „Shelly-Vorzeichen umkehren“.
* **Alle drei Phasen**: Der Monitor nutzt die Summe (saldierend wie der Zähler).

## 3. Hausverbrauch festlegen

Diagnose → Vergleich bei ruhiger Last (nichts schaltet gerade):

* „Haus laut EcoFlow“ ≈ „Haus berechnet (Netz + Stream)“? → Einstellung „Automatisch“ lassen.
* Weichen sie ab, ist meist der EcoFlow-Wert falsch (z. B. Smart Meter nicht in EcoFlow eingebunden) →
  „Berechnet: Netz + Stream“.
* Weitere PV-Anlagen (Balkonkraftwerk) oder Verbraucher an den Stream-Steckdosen verfälschen die Rechnung:
  Steckdosen ggf. über „Steckdosen der Stream zum Hausverbrauch zählen“ berücksichtigen; eine zweite PV-Anlage
  ohne Messung kann der Monitor nicht kennen (dann EcoFlow-Wert oder Shelly-Rechnung bewusst wählen).

## 4. Vorzeichen der Stream (einmalig, Phase 0)

Die Vorzeichen sind aus Referenzdaten abgeleitet (siehe `docs/Protokoll.md`) und müssen am echten Gerät bestätigt
werden: Bei Sonne und ladendem Akku muss das LCD „lädt“ zeigen und „Stream ans Hausnetz: liefert …“.
Falls nicht: Einstellungen → Berechnung → passendes Vorzeichen umkehren, und bitte dem Entwickler melden.

## 5. Gehäuse und Aufstellung

Lichtsensor nicht direkt in eine Lampe zeigen lassen; Display gut lesbar auf Augenhöhe. Kabel mit Zugentlastung.
Kurzanleitung (`docs/Kurzanleitung.html`, ausdrucken) neben das Gerät legen und Telefonnummer eintragen.
