# Phase 4 – Shelly und Berechnungen

**Ziel:** Der Netzwert (Bezug/Einspeisung) kommt vom Shelly Pro 3EM, der Hausverbrauch wird richtig ermittelt,
und ein Ausfall des Shelly stört den Rest nicht.

**Voraussetzung:** [Phase 3](Phase3_EcoFlow_Geraet.md) abgeschlossen.

> **Wichtig zu Hause vs. beim Nutzer:** Ihr eigener Shelly misst (laut Lastenheft) **nicht** am Hausanschluss.
> Zu Hause prüfen Sie deshalb nur: Verbindung, Passwort, Ausfallverhalten, Anzeige. Ob **Richtung und Hausverbrauch**
> stimmen, lässt sich nur dort prüfen, wo der Shelly am Netzanschlusspunkt sitzt – das ist Teil C und wird beim Nutzer
> wiederholt (Phase 6).

---

## Teil A: Shelly vorbereiten

1. **Feste IP-Adresse** für den Shelly im Router vergeben (FRITZ!Box: **Heimnetz → Netzwerk** → Shelly → Bearbeiten →
   „Diesem Netzwerkgerät immer die gleiche IPv4-Adresse zuweisen“). IP notieren.
2. Im Browser `http://<IP des Shelly>` öffnen.
   * Erscheint die Shelly-Oberfläche **ohne** Passwortabfrage: Der Shelly ist ungeschützt. Das funktioniert, besser ist
     ein Passwort (Shelly-Oberfläche → **Settings → Authentication**). Benutzername ist bei Gen2/Gen3 immer `admin`.
   * Haben Sie ein Passwort gesetzt: notieren.
3. In der Shelly-Oberfläche die **Gesamtleistung** ansehen (Summe der drei Phasen, z. B. „Total: 350 W“).

---

## Teil B: Shelly im PV Monitor eintragen

1. Webinterface → **Einstellungen → Shelly**.
2. **Im Netz suchen** antippen.

> **Erwartet:** Nach einigen Sekunden erscheint eine Liste mit Namen und IP, z. B. `shellypro3em-a8032ab12345  192.168.178.50`.
> Den richtigen Eintrag antippen – die Adresse wird übernommen und „Shelly benutzen“ angehakt.
>
> **Wenn** „Keinen Shelly gefunden“: Adresse von Hand eintragen (IP aus Teil A) und Haken **„Shelly benutzen“** setzen.

3. **Shelly-Passwort**: eintragen, falls gesetzt. Haben Sie bei einem älteren Shelly 3EM (1. Generation) einen
   anderen Benutzernamen als `admin` vergeben: Expertenmodus an → **Feineinstellungen → Benutzer**.
4. **Testen** antippen.

> **Erwartet** z. B.: `SPEM-003CEBEU (Gen 2): 350 W gesamt – positiv = Bezug. Stimmt die Richtung? …`
> Die Zahl muss zur Gesamtleistung in der Shelly-Oberfläche passen (Teil A, Schritt 3).
>
> **Wenn nicht:**
>
> | Meldung | Lösung |
> |---|---|
> | „Kein Shelly unter … gefunden“ | IP falsch, Shelly in einem anderen Netz (Gast-WLAN?) |
> | „… verlangt eine Anmeldung – Passwort prüfen“ | Passwort (bei Gen1 auch Benutzer) eintragen bzw. korrigieren |
> | „Adresse … nicht gefunden“ | IP-Adresse statt Namen eintragen (im Router nachsehen) |
> | „Kein Energiemesser-Kanal im Shelly gefunden“ | Das ist kein Energiemesser (z. B. Steckdose) – anderen Shelly wählen |
> | „Gerät ist kein 3-Phasen-Energiemesser“ | Das ist kein Pro 3EM / 3EM (z. B. ein Plug S) |

5. **Speichern**.
6. **Übersicht → Verbindungen**: Zeile **Shelly** wird grün **„verbunden“**, „vor 0 s“ … „vor 3 s“.

Der Shelly wird **alle 3 Sekunden** lokal abgefragt (kein Internet nötig).

---

## Teil C: Richtung und Hausverbrauch prüfen (nur mit Shelly am Hausanschluss)

> Zu Hause mit einem Shelly, der nicht am Hausanschluss sitzt: diesen Teil lesen und **in Phase 6 beim Nutzer**
> durchführen. Zu Hause nur C1 Punkt 1–2 ausprobieren, um die Anzeige kennenzulernen.

### C1. Misst der Shelly am Hausanschluss?

1. Webinterface → **Diagnose → Vergleich (für die Installation)** öffnen. Wert **„Netz laut Shelly (roh)“** merken.
2. Einen großen Verbraucher einschalten (Wasserkocher, ca. 2000 W).
3. Nach ca. 5 s neu ansehen.

> **Erwartet:** „Netz laut Shelly (roh)“ steigt um etwa die Leistung des Wasserkochers.
>
> **Wenn** er sich kaum ändert: Der Shelly misst nicht am Hausanschluss (sondern z. B. an einem Unterverteiler).
> Dann: **Einstellungen → Berechnung → Netzwert → „nur EcoFlow“**.

### C2. Stimmt die Richtung?

Bei Sonne, wenn der Hausverbrauch klein ist und eingespeist wird (in der Shelly-Oberfläche negative Werte):

> **Erwartet:** „Netz laut Shelly (roh)“ ist **negativ**, auf dem LCD steht **„Einspeisung: … W“**.
> Bei Bezug (abends, Wasserkocher an) steht **„Netzbezug: … W“**.
>
> **Wenn** es genau andersherum ist: **Einstellungen → Berechnung → „Shelly-Vorzeichen umkehren“** → Speichern.

### C3. Welcher Hausverbrauch ist richtig?

Bei **ruhiger Last** (nichts schaltet gerade, nicht gerade eine Wolke) unter **Diagnose → Vergleich**:

| Zeile | Bedeutung |
|---|---|
| Haus laut EcoFlow | was die Stream selbst als Hausverbrauch meldet |
| Haus berechnet (Netz + Stream) | Netzwert vom Shelly + Leistung der Stream ans Haus |

* Beide ungefähr gleich (± 30 W): **Hausverbrauch → „Automatisch“** lassen.
* Deutlich verschieden: Meist ist der EcoFlow-Wert falsch (z. B. kein Smart Meter in EcoFlow eingebunden) →
  **„Berechnet: Netz + Stream“** wählen.
* Hängen Verbraucher direkt an den **Steckdosen der Stream**: Haken **„Steckdosen der Stream zum Hausverbrauch
  zählen“** setzen.
* Gibt es im Haus **eine zweite PV-Anlage** (Balkonkraftwerk ohne eigene Messung), kann keine der Rechnungen sie kennen.
  Dann ist „Haus laut EcoFlow“ meist die bessere Wahl. Bitte notieren.

Die Werte und Ihre Wahl in die Protokollvorlage.

### C4. Plausibilität prüfen

Faustregel bei richtiger Einstellung: **Haus ≈ Netzbezug + Stream ans Haus** (bei Einspeisung: Haus ≈ Stream ans Haus − Einspeisung).
Beispiel: Stream liefert 400 W, Einspeisung 100 W → Haus ≈ 300 W.

---

## Teil D: Ausfall des Shelly prüfen

### D1. Shelly nicht erreichbar

1. Den Shelly kurz vom Netz trennen – oder einfacher: unter **Einstellungen → Shelly** eine falsche Adresse eintragen
   (z. B. letzte Zahl um 1 ändern) → **Speichern**. Alte Adresse vorher notieren!
2. Beobachten.

> **Erwartet:**
> * Nach 15 s: Sanduhr vor dem Netzwert, nach 60 s „--“ bzw. – bei Netzwert „Automatisch“ – der Netzwert von EcoFlow.
> * **Keine** Vollbildmeldung; nur auf der Info-Seite und im Webinterface der Hinweis **E05** „Shelly nicht erreichbar“.
> * Sonne, Akku und Haus (EcoFlow) laufen ganz normal weiter.
3. Richtige Adresse wieder eintragen → Speichern → nach wenigen Sekunden wieder „verbunden“.

### D2. Falsches Shelly-Passwort (nur wenn der Shelly ein Passwort hat)

1. Unter **Einstellungen → Shelly** ein falsches Passwort eintragen → Speichern.

> **Erwartet:** Hinweis **E06** „Shelly-Passwort falsch“. Das Gerät fragt dann nur noch **einmal pro Minute** nach
> (damit der Shelly es nicht sperrt).
2. Richtiges Passwort eintragen → Speichern → nach höchstens 1 min wieder „verbunden“.

### D3. EcoFlow fällt aus, Shelly läuft weiter

1. Am Router dem PV Monitor das Internet sperren (FRITZ!Box: **Internet → Filter → Kindersicherung** → Gerät
   „pvmonitor“ → Zugangsprofil **„gesperrt“**) – das WLAN bleibt dabei an.
2. 5 Minuten beobachten.

> **Erwartet:**
> * Der **Netzwert vom Shelly bleibt aktuell** (er kommt lokal).
> * EcoFlow-Werte bekommen nach 90 s die Sanduhr, später „-- seit hh:mm“; Meldung **E02** „Keine Verbindung zu EcoFlow“.
> * Kein Neustart (Diagnose → Laufzeit läuft weiter).
3. Sperre aufheben → Werte innerhalb weniger Minuten wieder da.

---

## Abschluss-Checkliste Phase 4

- [ ] Shelly gefunden/eingetragen, „Testen“ zeigt die richtige Gesamtleistung
- [ ] Zeile Shelly „verbunden“, neue Werte alle 3 s
- [ ] (beim Shelly am Hausanschluss) Wasserkocher-Test, Richtung, Hausverbrauch-Wahl erledigt – sonst für Phase 6 vorgemerkt
- [ ] Shelly-Ausfall: nur Hinweis E05, Rest läuft
- [ ] Falsches Passwort: E06, Wiederholung nur 1×/min
- [ ] Internet weg: Shelly-Wert bleibt aktuell, E02, kein Neustart
- [ ] Alles in der [Protokollvorlage](Protokollvorlage.md) eingetragen

Weiter mit [Phase 5](Phase5_Fehlertests_Dauerlauf.md).
