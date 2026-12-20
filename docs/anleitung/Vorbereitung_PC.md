# Vorbereitung am PC (einmalig)

Nach dieser Anleitung haben Sie auf dem PC:

* **Python** (für das Prüfskript in Phase 0 und den Dauerlauf in Phase 5),
* **Visual Studio Code** mit der Erweiterung **PlatformIO** (zum Bauen und Aufspielen der Firmware),
* das **Projekt** von GitHub in einem Ordner, z. B. `C:\PV-Monitor`.

---

## Schritt 1: Python installieren

**Windows**

1. Im Browser <https://www.python.org/downloads/> öffnen.
2. Auf den gelben Knopf **„Download Python 3.12.x“** (oder neuer, mindestens 3.10) klicken.
3. Die heruntergeladene Datei (`python-3.12.x-amd64.exe`) starten.
4. **Ganz wichtig:** Im ersten Fenster unten den Haken bei **„Add python.exe to PATH“** setzen.
5. Auf **„Install Now“** klicken, warten, dann **„Close“**.

**macOS:** Auf derselben Seite die macOS-Version herunterladen und installieren.
**Linux:** Python ist meist schon da (`python3 --version`); sonst `sudo apt install python3 python3-venv python3-pip`.

### Prüfen

1. Taste **Windows** drücken, `PowerShell` eintippen, **Windows PowerShell** öffnen.
   (macOS: Programm **Terminal** öffnen.)
2. Eintippen und Enter:

   ```
   python --version
   ```

   (macOS/Linux: `python3 --version`)

> **Erwartet:** `Python 3.12.x` (oder eine andere Version ab 3.10).
>
> **Wenn nicht** („Der Befehl wurde nicht gefunden“ oder der Microsoft Store öffnet sich): Python wurde ohne den
> Haken „Add to PATH“ installiert. Installationsdatei erneut starten → **„Modify“** → weiter → Haken bei
> **„Add Python to environment variables“** → Install. Danach PowerShell **schließen und neu öffnen**.

---

## Schritt 2: Projekt von GitHub herunterladen

Variante A ist die einfachste. Variante B ist praktischer, wenn später Aktualisierungen kommen.

### Variante A: als ZIP

1. <https://github.com/KoljaW/PV-Monitor-Ecoflow-Standalone> öffnen (angemeldet, falls das Repository privat ist).
2. Grüner Knopf **„<> Code“** → **„Download ZIP“**.
3. ZIP-Datei mit Rechtsklick → **„Alle extrahieren…“** → als Ziel `C:\` wählen.
4. Den entstandenen Ordner `PV-Monitor-Ecoflow-Standalone-main` umbenennen in `PV-Monitor`.
   Ergebnis: `C:\PV-Monitor` mit Unterordnern `docs`, `src`, `tools` …

### Variante B: mit GitHub Desktop (empfohlen für spätere Updates)

1. <https://desktop.github.com> → herunterladen, installieren, mit dem GitHub-Konto anmelden.
2. **File → Clone repository** → Reiter „GitHub.com“ → `KoljaW/PV-Monitor-Ecoflow-Standalone` wählen.
3. Bei „Local path“ `C:\PV-Monitor` eintragen → **Clone**.
4. Später aktualisieren: GitHub Desktop öffnen → **Fetch origin** → **Pull origin**.

> **Erwartet:** Im Explorer gibt es `C:\PV-Monitor\README.md` und `C:\PV-Monitor\platformio.ini`.

---

## Schritt 3: In den Projektordner wechseln (brauchen Sie in jeder Phase)

In der PowerShell:

```
cd C:\PV-Monitor
```

> **Erwartet:** Die Eingabezeile beginnt jetzt mit `PS C:\PV-Monitor>`.

macOS/Linux: `cd ~/PV-Monitor` (bzw. wo Sie den Ordner abgelegt haben).

---

## Schritt 4: Python-Umgebung für das Projekt anlegen

Eine „virtuelle Umgebung“ hält die Zusatzpakete getrennt vom Rest des Rechners. Einmalig:

```
python -m venv .venv
```

Dann **jedes Mal**, wenn Sie eine neue PowerShell für das Projekt öffnen, die Umgebung aktivieren:

```
.\.venv\Scripts\Activate.ps1
```

macOS/Linux: `source .venv/bin/activate`

> **Erwartet:** Vor der Eingabezeile steht `(.venv)`.
>
> Der Ordner `.venv` gehört nur auf Ihren PC. Er steht in `.gitignore` und erscheint deshalb nicht in GitHub
> Desktop. Falls dort doch Hunderte Dateien aus `.venv\…` als Änderungen auftauchen: **nicht committen**, sondern
> den neuesten Stand holen (**Fetch origin → Pull origin**) – dann verschwinden sie aus der Liste.
>
> **Wenn** stattdessen eine rote Meldung „…Ausführung von Skripts ist auf diesem System deaktiviert…“ kommt:
> einmalig eingeben
> ```
> Set-ExecutionPolicy -Scope CurrentUser RemoteSigned
> ```
> mit `J` bestätigen und den Aktivierungsbefehl wiederholen.

Pakete installieren (einmalig, Umgebung muss aktiv sein):

```
pip install -r tools\phase0\requirements.txt
```

> **Erwartet:** Am Ende `Successfully installed … paho-mqtt-2.1.0 … requests-2.32.3 …`.

Selbsttest des Prüfskripts:

```
python tools\phase0\test_probe.py
```

> **Erwartet:** drei Zeilen, jeweils mit `OK` am Anfang.

---

## Schritt 5: Visual Studio Code und PlatformIO installieren

1. <https://code.visualstudio.com> → **Download for Windows** → installieren (Voreinstellungen sind in Ordnung;
   den Haken „Zum PATH hinzufügen“ gesetzt lassen).
2. VS Code starten.
3. Links in der Leiste auf das Symbol mit den **vier Quadraten** (Erweiterungen) klicken, oder `Strg+Umschalt+X`.
4. Oben ins Suchfeld `PlatformIO IDE` eintippen → beim Eintrag **PlatformIO IDE** auf **Install** klicken.
5. Warten. Unten rechts erscheinen Meldungen; die Installation dauert einige Minuten.
   Am Ende erscheint die Aufforderung **„Reload Now“** → klicken.

> **Erwartet:** Links in der Leiste ist ein neues Symbol (ein **Ameisenkopf**/Alien). Unten in der blauen
> Statusleiste erscheinen kleine Symbole (Haken, Pfeil, Mülleimer, Stecker).

### Projekt in VS Code öffnen

1. **Datei → Ordner öffnen…** → `C:\PV-Monitor` → **Ordner auswählen**.
2. Falls gefragt „Vertrauen Sie den Autoren…?“ → **Ja, ich vertraue den Autoren**.
3. PlatformIO erkennt das Projekt (wegen `platformio.ini`) und lädt **beim ersten Mal** die Werkzeuge für den
   ESP32-C3 herunter (mehrere hundert MB). Unten rechts steht „PlatformIO: Installing…“. Warten, bis es fertig ist
   (5–15 min je nach Internet).

### Firmware probehalber bauen (ohne Gerät)

1. Links auf das **PlatformIO-Symbol** (Ameisenkopf) klicken.
2. Unter **PROJECT TASKS** → **esp32c3** aufklappen → **General** → **Build** anklicken.
3. Unten öffnet sich ein Terminal mit viel Text.

> **Erwartet** nach 1–5 Minuten, ganz unten:
> ```
> RAM:   [==        ]  24.5% ...
> Flash: [=======   ]  73.5% ...
> ========== [SUCCESS] Took ... seconds ==========
> ```
>
> **Wenn** `FAILED` erscheint: die Zeilen mit `error` darüber kopieren und mir schicken.

---

## Abschluss-Checkliste

- [ ] `python --version` zeigt 3.10 oder neuer
- [ ] Projekt liegt in `C:\PV-Monitor`
- [ ] `(.venv)` lässt sich aktivieren, `test_probe.py` zeigt 3× OK
- [ ] VS Code mit PlatformIO: **Build** für `esp32c3` endet mit **SUCCESS**

Weiter mit [Phase 0](Phase0_EcoFlow_am_PC.md).
