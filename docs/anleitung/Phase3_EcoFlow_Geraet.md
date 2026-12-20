# Phase 3 – EcoFlow auf dem Gerät

**Ziel:** Das Gerät holt die echten Werte Ihrer Stream aus der EcoFlow-Cloud und zeigt sie richtig an:
gleiche Zahlen wie in der App, richtige Richtung (lädt/liefert), saubere Anzeige veralteter Werte.

**Voraussetzung:** [Phase 0](Phase0_EcoFlow_am_PC.md) (Zugang funktioniert am PC, Vorzeichen notiert) und
[Phase 2](Phase2_WLAN_Web_Update.md) abgeschlossen. Die Simulation ist **aus** (kein lila Hinweis oben im
Webinterface) – sonst nimmt das Gerät keine echten Werte.

> Haben Sie mir die Ergebnisse von Phase 0 geschickt und gibt es dazu eine neue Firmware-Version, spielen Sie diese
> **zuerst** per Webinterface ein (Phase 2, Teil G2).

---

## Teil A: Zugangsdaten eintragen

1. Webinterface öffnen (`http://pvmonitor.local` oder IP) und anmelden.
2. **Einstellungen → EcoFlow**.

### Variante 1: EcoFlow-Login (Standard)

Das Feld **Zugang** steht schon auf „EcoFlow-Login (E-Mail und Passwort wie in der App) – Standard“.

1. **E-Mail des EcoFlow-Kontos** und **EcoFlow-Passwort** eintragen (dieselben wie in der App).
2. Den Haken **„Die Kontoinhaberin / der Kontoinhaber weiß und stimmt zu …“** setzen. Ohne diesen Haken wird nichts
   gespeichert (Meldung „Bitte die Zustimmung … bestätigen“). Bei Ihrem eigenen Konto stimmen Sie sich selbst zu.
   Beim späteren Nutzer: **vorher fragen**.
3. **Seriennummer der Stream (Hauptgerät)** eintragen.
4. **Server:** `api-e.ecoflow.com` (Europa) lassen. Nur wenn Phase 0 mit `--host api.ecoflow.com` bzw.
   `--host api-a.ecoflow.com` funktioniert hat, diesen wählen.
5. **Speichern**.

### Variante 2: Open API (optional, nur mit Schlüssel)

1. **Zugang:** „Offizielle Open API (Access-/Secret-Key aus dem Entwicklerportal)“.
2. **Access Key** und **Secret Key** einfügen (aus Phase 0, Teil A3). Darauf achten, dass keine Leerzeichen am Anfang
   oder Ende mitkopiert werden.
3. Seriennummer und Server wie oben → **Speichern**.

> Wechseln zwischen beiden Wegen ist jederzeit möglich: Zugang umstellen, die Felder des Wegs ausfüllen → Speichern.

> **Gespeicherte Geheimnisse:** Nach dem Speichern sind die Passwort-/Schlüsselfelder leer und zeigen
> „gespeichert – leer lassen = unverändert“. Das ist Absicht: Das Webinterface zeigt gespeicherte Geheimnisse
> **nie** wieder an. Wer etwas ändern will, tippt es neu ein.

---

## Teil B: Verbindung prüfen

1. **Verbindung testen** antippen.
2. Reiter **Übersicht** öffnen und die Tabelle **Verbindungen** ansehen.

> **Erwartet:**
> * Zeile **EcoFlow**: zuerst „verbindet“, dann grün **„verbunden“** mit „vor x s“.
>   * EcoFlow-Login: Daten kommen alle paar Sekunden.
>   * Open API: Daten kommen alle **15 s** (die Zahl „vor x s“ läuft bis ca. 15 hoch und springt dann auf 0).
> * Die Kacheln **Sonne, Haus, Akku, Netz** zeigen Zahlen.
> * Unter **Weitere Werte**: Modul 1 … 4, „Speicher ans Hausnetz: liefert … W“.
> * Das **LCD** zeigt dieselben Werte.
>
> Im seriellen Monitor (falls angeschlossen) beim EcoFlow-Login z. B.:
> ```
> I ecoflw Quelle: EcoFlow App-Zugang (MQTT)
> I ecoflw Angemeldet, MQTT-Server mqtt-e.ecoflow.com:8883
> I ecoflw MQTT verbunden, Abo ok
> ```
> bzw. bei der Open API: `I ecoflw Quelle: EcoFlow Open API (offiziell)`.

**Wenn nicht:**

| Zeile EcoFlow zeigt | Bedeutung | Lösung |
|---|---|---|
| „verbindet – warte auf Uhrzeit (NTP)“ (länger als 2 min) | Die Uhr ist nicht gestellt; die Open API braucht sie | Router blockiert Zeitserver (UDP 123)? Unter **Diagnose → Gerät → Uhrzeit** prüfen. |
| „Zugang abgelehnt – Passwort prüfen“ bzw. „… Schlüssel … prüfen“ / Hinweis **E03** | Passwort bzw. Schlüssel falsch | Neu eintragen → Speichern. **Achtung:** Nach 3 Ablehnungen wartet das Gerät **6 Stunden**. Neues Speichern von Zugangsdaten hebt die Sperre sofort auf. |
| „keine Daten – Seriennummer nicht im Konto gefunden“ / **E07** | SN gehört nicht zu diesem Konto oder Tippfehler | Seriennummer prüfen (Phase 0, A1). |
| „Gerät offline“ / **E04** | Die Cloud meldet die Stream als offline | In der EcoFlow-App prüfen, ob die Stream online ist. |
| „Fehler … HTTP …“ / **E02** | Server nicht erreichbar | Internet? Server-Auswahl richtig? |
| Meldung **E12** „Nebengerät gewählt: Seriennummer des Hauptgeräts nehmen“ | Im EcoFlow-System sind mehrere Geräte; die eingetragene SN ist ein Nebengerät (nur eigener Akkustand, Sonne/Haus „--“) | SN des **Hauptgeräts** eintragen. |
| Hinweis **E13** „Viele unlesbare Nachrichten“ | Das Protokoll ist anders als erwartet | Protokoll herunterladen (Diagnose → Fernhilfe) und mir schicken; Open API probieren. |

---

## Teil C: Mit der EcoFlow-App vergleichen

Wie in Phase 0, Teil D – aber jetzt mit dem **LCD** und dem Webinterface statt dem Python-Skript.

1. EcoFlow-App öffnen, Stream-Übersicht.
2. Für **Situation 1 (Sonne, Akku lädt)** und **Situation 2 (Akku liefert)** in die Protokollvorlage eintragen:

| LCD / Webinterface | EcoFlow-App | Prüffrage |
|---|---|---|
| **Sonne** | Solarleistung gesamt | etwa gleich? |
| **Akku xx %** | Akkustand | gleich? |
| **lädt / liefert / ruht** | Pfeil am Akku | gleiche Richtung? |
| Übersicht → Weitere Werte → **Stream ans Hausnetz: liefert … W** | Leistung ans Haus | gleiche Richtung und Größe? |
| **Haus** | Hausverbrauch | etwa gleich? (falls in der App vorhanden) |
| **Netzbezug / Einspeisung** | Netz (nur wenn ein Smart Meter in EcoFlow eingebunden ist) | richtige Richtung? |

> Die Open API liefert nur alle 15 s neue Werte, EcoFlow-Login und App öfter. Vergleichen Sie über 1–2 Minuten.

**Wenn eine Richtung falsch ist:** **Einstellungen → Berechnung** → passenden Haken setzen → Speichern:

| Falsch ist … | Haken |
|---|---|
| „lädt“ ↔ „liefert“ vertauscht | **Akku-Vorzeichen umkehren** |
| „Stream ans Hausnetz: nimmt …“ obwohl sie liefert | **Stream-Vorzeichen umkehren** |
| Netzbezug ↔ Einspeisung (nur EcoFlow-Netzwert, ohne Shelly) | **EcoFlow-Netzwert umkehren** |

Jede Umkehrung bitte **mir melden** (mit Ihrer Protokollvorlage), dann korrigiere ich die Voreinstellung.

---

## Teil D: Verhalten bei Störungen prüfen

### D1. Veraltete Werte (WLAN-Störung simulieren)

1. Am Router dem Gerät kurz das Internet sperren – **oder** einfacher: am Router das WLAN für **3 Minuten** ausschalten.
   (FRITZ!Box: **WLAN → Funknetz → WLAN-Funknetz deaktivieren**, oder den WLAN-Knopf am Gerät drücken.)
2. Das LCD beobachten.

> **Erwartet:**
> * Nach ca. 30 s: Im Wechsel die Meldung **„Kein WLAN. Bitte Router prüfen. Ich versuche weiter“ E01**.
> * Nach 90 s: Vor den EcoFlow-Werten erscheint das **Sanduhr-Symbol** (Wert ist alt).
> * Nach 5 min (wenn Sie so lange warten): statt der Werte „**-- seit hh:mm**“, und das Gerät öffnet zusätzlich
>   seinen Hotspot (für den Fall eines Routertauschs). Er schließt sich wieder, sobald das WLAN zurück ist.
> * Es werden **nie** alte Werte als aktuell gezeigt, und die Anzeige ist nie leer.
3. WLAN wieder einschalten.

> **Erwartet:** Innerhalb von 1–2 Minuten verschwindet die Meldung, Werte sind wieder aktuell, **ohne** Neustart
> (Diagnose → Laufzeit läuft weiter).

### D2. Nach einem Neustart

1. **Diagnose → Neu starten**.

> **Erwartet:** Nach dem Start stehen innerhalb von **60 s** wieder echte Werte auf dem LCD
> (EcoFlow-Login meist nach wenigen Sekunden, Open API nach spätestens 15 s + Anmeldung).
> Zeit notieren (Protokollvorlage: „Werte nach Neustart“).

### D3. Parallelbetrieb

Während das Gerät läuft:

- [ ] EcoFlow-App auf dem Handy aktualisiert normal
- [ ] Home Assistant (falls vorhanden) läuft normal weiter
- [ ] Nach 24 h: Keine E-Mail von EcoFlow über „verdächtige Anmeldung“ o. ä.

---

## Teil E: Einen Tag lang beobachten

Lassen Sie das Gerät **mindestens einen ganzen Tag** (Sonnenaufgang bis Abend) laufen. Schauen Sie 3–4-mal drauf
und vergleichen Sie mit der App:

- [ ] Morgens: Sonne steigt, Akku lädt
- [ ] Mittags: Akku voll → „ruht“, Sonne geht weiter ans Haus/Netz
- [ ] Abends: „liefert“, Akku sinkt
- [ ] Nachts: Sonne 0 W, Anzeige geht bei Dunkelheit aus (Lichtsensor)
- [ ] **Diagnose → Gerät → Starts gesamt** hat sich nicht erhöht (kein Neustart)
- [ ] **Diagnose → Gerät → Freier Speicher**: Wert notieren (morgens und abends)

---

## Abschluss-Checkliste Phase 3

- [ ] EcoFlow-Zugang eingetragen, Status „verbunden“
- [ ] LCD-Werte stimmen mit der App überein (Situation 1 und 2)
- [ ] Richtungen stimmen (ggf. Umkehrung gesetzt und gemeldet)
- [ ] WLAN-Ausfall: Sanduhr / „-- seit“ / E01 wie beschrieben, Rückkehr ohne Neustart
- [ ] Nach Neustart Werte innerhalb 60 s
- [ ] App und Home Assistant laufen parallel normal
- [ ] Ein Tag ohne Neustart
- [ ] Alles in der [Protokollvorlage](Protokollvorlage.md) eingetragen

Weiter mit [Phase 4](Phase4_Shelly_Berechnung.md).
