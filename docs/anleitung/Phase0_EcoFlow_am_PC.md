# Phase 0 – EcoFlow am PC prüfen

**Warum diese Phase?** Die Firmware kennt die EcoFlow-Daten bisher nur aus fremden Projekten (Home Assistant,
ioBroker). Bevor irgendetwas gelötet wird, prüfen wir am PC mit einem Python-Skript:

1. Funktioniert der Zugang (Open API und/oder App-Zugang)?
2. Kommen die erwarteten Werte an, und stimmen sie mit der EcoFlow-App überein?
3. Stimmen die **Vorzeichen** (lädt/liefert, Bezug/Einspeisung)?
4. Wir speichern **echte Nachrichten** (ohne Seriennummern) als Testdaten für die Firmware.

Das Skript **liest nur**. Es sendet an EcoFlow ausschließlich die Bitte „schick mir die aktuellen Werte“.

**Voraussetzung:** [Vorbereitung am PC](Vorbereitung_PC.md) ist erledigt.

**Womit testen?** Zuerst mit **Ihrer eigenen Anlage** und Ihrem eigenen EcoFlow-Konto. Den Haushalt, in dem das
Gerät später steht, brauchen Sie erst in Phase 6 (oder vorab mit dessen Zustimmung).

---

## Teil A: Daten zusammentragen

### A1. Seriennummer der Stream herausfinden

1. EcoFlow-App auf dem Handy öffnen → die Stream antippen.
2. Oben rechts auf das **Zahnrad** (Einstellungen) → **Geräteinformationen** (bzw. „Über das Gerät“).
3. Die **Seriennummer** steht dort, sie beginnt bei der Stream Ultra meist mit `BK…`.
4. In die [Protokollvorlage](Protokollvorlage.md) bei „Seriennummer“ eintragen.

> Haben Sie mehrere Stream-Geräte verbunden: Nehmen Sie die Seriennummer des **Hauptgeräts** (das Gerät,
> an dem der Smart Meter bzw. die Systemeinstellungen hängen). Im Zweifel beide notieren – das Skript zeigt
> später an, welches das Hauptgerät ist (`distributedDeviceStatus = 1`).

### A2. Zugang wählen

Es gibt zwei Wege. Wenn möglich **beide** testen, mindestens einen.

| | Open API (empfohlen) | App-Zugang |
|---|---|---|
| Was man braucht | Access Key + Secret Key aus dem Entwicklerportal | E-Mail + Passwort des EcoFlow-Kontos |
| Passwort liegt auf dem Gerät | nein | ja (verschlüsselt) |
| Offiziell / stabil | ja | nein, kann sich ändern |
| Wartezeit | Freischaltung kann einige Tage dauern | sofort |

### A3. Open-API-Schlüssel beantragen (falls gewünscht – am besten gleich heute)

> Die Bezeichnungen auf der EcoFlow-Seite können sich ändern; sinngemäß:

1. <https://developer-eu.ecoflow.com> öffnen.
2. Mit **demselben EcoFlow-Konto** wie in der App anmelden.
3. Den Entwicklerzugang beantragen („Become a Developer“ o. ä.), Formular ausfüllen (Privatperson ist möglich).
4. Auf die Freischaltung warten (E-Mail).
5. Nach der Freischaltung im Portal unter **„Access Key“ / „Security Keys“** einen Schlüssel erzeugen.
   Sie erhalten **Access Key** und **Secret Key**.
6. Beide in einen Passwort-Manager oder auf Papier – **nicht** per Mail verschicken, nicht in die Protokollvorlage.

Bis zur Freischaltung können Sie mit dem App-Zugang (Teil C) weitermachen.

### A4. Optional: Shelly-Adresse

Wenn Sie den Shelly gleich mitvergleichen wollen:

1. Im Router (z. B. FRITZ!Box: **Heimnetz → Netzwerk**) den Shelly suchen und seine **IP-Adresse** notieren,
   z. B. `192.168.178.50`.
2. Prüfen im Browser: `http://192.168.178.50` öffnen → die Shelly-Oberfläche erscheint.

---

## Teil B: Test mit der Open API

1. PowerShell öffnen und vorbereiten (jedes Mal, wenn Sie neu anfangen):

   ```
   cd C:\PV-Monitor
   .\.venv\Scripts\Activate.ps1
   ```

2. Skript starten (Seriennummer einsetzen):

   ```
   python tools\phase0\ecoflow_probe.py openapi --sn BK11ZXXXXXXXXXX
   ```

3. Das Skript fragt nacheinander:
   * `Access Key:` → einfügen (Rechtsklick fügt in der PowerShell ein) → Enter
   * `Secret Key:` → einfügen → Enter. **Beim Secret Key erscheint beim Tippen/Einfügen nichts** – das ist
     Absicht (wird nicht angezeigt). Einfach Enter drücken.

> **Erwartet** (Beispiel):
> ```
> Gerät BK11Z1…  online=1  STREAM ULTRA
>
> 14:32:05  ----------------------------------------------------
>   powGetPvSum                     642.3   (vor    0 s)
>   powGetPv                        215.0   (vor    0 s)
>   ...
>   cmsBattSoc                       87.0   (vor    0 s)
>   powGetBpCms                     212.4   (vor    0 s)
>   cmsChgDsgState                      2   (vor    0 s)
>   gridConnectionPower             430.1   (vor    0 s)
>   powGetSysGrid                  -120.0   (vor    0 s)
>   powGetSysLoad                   310.2   (vor    0 s)
>   -> Akku: Status 2 (2=lädt, 1=entlädt), powGetBpCms +212 W. Bitte mit der App vergleichen: Ist + = laden?
> ```
> Alle 5 Sekunden kommt ein neuer Block. Beenden mit **Strg+C**.

**Wenn nicht:**

| Meldung | Bedeutung / Lösung |
|---|---|
| `Open API abgelehnt: 8513 …` | Schlüssel falsch kopiert (Leerzeichen?) oder Zugang noch nicht freigeschaltet. Bei Konto außerhalb Europas: `--host api-a.ecoflow.com` anhängen. |
| Gerät steht nicht in der Liste | Das Gerät hängt an einem anderen EcoFlow-Konto. |
| `online=0` | Stream ist gerade nicht mit der Cloud verbunden (in der App prüfen). |
| Feld fehlt in der Tabelle | Das Gerät liefert es (noch) nicht – notieren, ist wichtig für mich. |
| `ConnectionError` / `Timeout` | Internetverbindung / Firewall prüfen. |

Weiter mit **Teil D** (Vergleich mit der App).

---

## Teil C: Test mit dem App-Zugang

> Dieser Weg meldet sich wie die EcoFlow-App an. Die App auf dem Handy bleibt dabei angemeldet – das prüfen
> wir gleich mit.

1. PowerShell vorbereiten wie oben (`cd C:\PV-Monitor`, `.\.venv\Scripts\Activate.ps1`).
2. Starten:

   ```
   python tools\phase0\ecoflow_probe.py app --sn BK11ZXXXXXXXXXX --email ihre@adresse.de
   ```

3. Bei `EcoFlow-Passwort:` das Passwort tippen (es erscheint **nichts** auf dem Bildschirm) → Enter.

> **Erwartet:**
> ```
> MQTT-Server mqtt-e.ecoflow.com:8883
> MQTT verbunden, rc = Success
>
> 14:40:10  ----------------------------------------------------
>   powGetPvSum                     640.8   (vor    1 s)
>   ...
> ```
> Die ersten Werte sollten innerhalb von **wenigen Sekunden** erscheinen. Notieren Sie, nach wie vielen Sekunden
> der erste vollständige Block kam (Protokollvorlage, Punkt „Erste Werte nach“).

**Wenn nicht:**

| Meldung | Bedeutung / Lösung |
|---|---|
| `Login abgelehnt: Code …` | E-Mail oder Passwort falsch. **Höchstens 2–3 Versuche**, sonst sperrt EcoFlow das Konto evtl. vorübergehend. |
| `MQTT verbunden`, aber keine Tabelle | Seriennummer prüfen (Großbuchstaben, keine Leerzeichen). 2 Minuten warten. Dann mit `-v` neu starten (siehe unten) und die Ausgabe schicken. |
| `Unlesbare Nachricht: …` (einzeln) | unkritisch, wird verworfen. Kommt es **ständig**: Ausgabe kopieren und schicken. |
| `rc = Not authorized` | Zugang abgelaufen – Skript neu starten. |

Für genauere Einblicke zeigt der Schalter `-v` je Nachricht die Rahmen-Infos (`cmd_func`, `cmd_id`, Länge):

```
python tools\phase0\ecoflow_probe.py app --sn BK11Z... --email ihre@adresse.de -v
```

**Prüfen Sie dabei auf dem Handy:** Läuft die EcoFlow-App weiter normal (Werte aktualisieren sich)? Haben Sie
Home Assistant mit EcoFlow-Integration: läuft die weiter? → Ergebnis in die Protokollvorlage („Parallelbetrieb“).

---

## Teil D: Werte mit der App vergleichen (das Wichtigste dieser Phase)

Lassen Sie das Skript laufen (Teil B oder C) und öffnen Sie daneben die EcoFlow-App mit der Stream-Übersicht.
Ideal: ein sonniger Moment **ohne** große schaltende Verbraucher (Wasserkocher, Waschmaschine aus).

Tragen Sie für **zwei Situationen** die Werte in die Protokollvorlage ein:

* **Situation 1 – Sonne, Akku lädt** (tagsüber)
* **Situation 2 – Akku liefert** (abends, oder tagsüber ein großer Verbraucher an)

Was Sie jeweils vergleichen:

| In der App | Im Skript | Prüffrage |
|---|---|---|
| Solarleistung gesamt | `powGetPvSum` | etwa gleich? (± 5 % oder ± 20 W) |
| Leistung je Modul (PV1–PV4) | `powGetPv`, `powGetPv2`, `powGetPv3`, `powGetPv4` | Reihenfolge der Module passt? |
| Akkustand % | `cmsBattSoc` (oder `bmsBattSoc`) | gleich? Steht bei `cmsBattSoc` 0, obwohl der Akku voll ist? |
| Akku lädt / entlädt + Leistung | `powGetBpCms` und `cmsChgDsgState` | **Vorzeichen**: Ist `powGetBpCms` **positiv beim Laden**? Ist `cmsChgDsgState` = 2 beim Laden, 1 beim Entladen? |
| Leistung ans Haus / „Stromabgabe“ | `gridConnectionPower` | **Vorzeichen**: positiv, wenn die Stream ins Haus liefert? |
| Netz (Smart Meter / Shelly in EcoFlow) | `powGetSysGrid` | positiv bei Bezug, negativ bei Einspeisung? (nur wenn ein Meter in EcoFlow eingebunden ist) |
| Hausverbrauch | `powGetSysLoad` | passt er zur App? |

> Die App aktualisiert nicht exakt gleichzeitig. Vergleichen Sie über 1–2 Minuten, nicht Einzelwerte.

**Wenn ein Vorzeichen anders ist als erwartet:** Kein Problem – das lässt sich später im Webinterface umkehren.
Wichtig ist nur, dass es **notiert** wird.

---

## Teil E: Mit Shelly vergleichen (optional)

Skript wie oben starten, zusätzlich mit `--shelly` und der IP:

```
python tools\phase0\ecoflow_probe.py openapi --sn BK11Z... --shelly 192.168.178.50
```

Hat der Shelly ein Passwort, vorher **in derselben PowerShell**:

```
$env:SHELLY_PASSWORD = "IhrShellyPasswort"
```

(macOS/Linux: `export SHELLY_PASSWORD="…"`)

> **Erwartet** zusätzlich:
> ```
>   Shelly gesamt (Gen2 SPEM-003CEBEU)     -118.4   (+ = Bezug)
>   Haus berechnet                          311.7   (Shelly + gridConnectionPower)
> ```

Prüfen:

* Großen Verbraucher (Wasserkocher) einschalten → „Shelly gesamt“ muss um etwa dessen Leistung **steigen**.
  Steigt er nicht: Der Shelly misst nicht am Hausanschluss (bei Ihnen zu Hause erwartet, siehe Lastenheft).
* Bei Ihrem Test-Shelly (nicht am Netzanschlusspunkt) ist „Haus berechnet“ **nicht** aussagekräftig – das ist normal.

---

## Teil F: Echte Nachrichten für die Tests speichern

Damit die Firmware mit **echten** statt nachgebauten Daten geprüft wird:

1. Skript mit `--capture` starten (App-Zugang liefert die Rohnachrichten, die wir brauchen):

   ```
   python tools\phase0\ecoflow_probe.py app --sn BK11Z... --email ihre@adresse.de --capture tools\phase0\captures
   ```

2. Etwa **5 Minuten** laufen lassen, möglichst einmal bei ladendem und einmal bei entladendem Akku.
3. Mit **Strg+C** beenden.
4. Im Explorer `C:\PV-Monitor\tools\phase0\captures` öffnen: Dort liegen Dateien `app_….hex`.
5. Kontrolle, dass alles lesbar ist:

   ```
   python tools\phase0\ecoflow_probe.py decode (Get-ChildItem tools\phase0\captures\*.hex | Select-Object -First 3).FullName
   ```

   > **Erwartet:** Für jede Datei eine Zeile mit `cmd_func`/`cmd_id` und darunter Werte.

6. Den Ordner `captures` zippen (Rechtsklick → **Senden an → ZIP-komprimierter Ordner**) und mir schicken.

**Datenschutz:** Seriennummern werden beim Speichern durch `XXXX…` ersetzt. Enthalten sind nur Leistungs- und
Akkuwerte. Passwort, E-Mail und Token werden nie gespeichert. Der Ordner `captures` wird nicht zu GitHub
hochgeladen (steht in `.gitignore`), solange Sie ihn nicht bewusst hinzufügen.

Mit der Open API können Sie zusätzlich `--capture` nutzen; dort entstehen `openapi_….json`-Dateien.

---

## Abschluss-Checkliste Phase 0

- [ ] Mindestens ein Zugang (Open API oder App) liefert Werte
- [ ] Vergleich mit der App für Situation 1 und 2 in der Protokollvorlage eingetragen
- [ ] Vorzeichen von `powGetBpCms`, `gridConnectionPower` (und ggf. `powGetSysGrid`) bestätigt oder Abweichung notiert
- [ ] Parallelbetrieb: App (und ggf. Home Assistant) liefen ungestört weiter
- [ ] Optional: Shelly-Vergleich eingetragen
- [ ] `captures`-ZIP und Protokollvorlage an mich geschickt

Mit Ihren Ergebnissen passe ich ggf. Feldtabelle/Vorzeichen an und ersetze die nachgebaute Testnachricht durch Ihre
echten Mitschnitte. Parallel können Sie mit [Phase 1](Phase1_Hardware_Demo.md) beginnen.
