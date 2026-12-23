# Firmware einspielen und veröffentlichen

Es gibt eine Firmware für alle Geräte. Der normale Weg ist das Update über das Webinterface, ganz ohne Kabel.

## Update über das Webinterface

1. Datei holen: auf der Projektseite unter **Releases** die Datei `pv-monitor-….bin`. Für einen Zwischenstand: Reiter
   **Actions** → oberster grüner Lauf → ganz unten **Artifacts → firmware** → ZIP entpacken → `firmware.bin`
   (angemeldet, 30 Tage verfügbar).
2. Webinterface → **Diagnose → Update → Datei auswählen** → **Update starten**. Nicht ausstecken.
3. Die Seite wartet, bis das Gerät wieder da ist, und lädt sich dann selbst neu. Oben rechts steht die neue Version.
4. **Danach noch eine Minute eingesteckt lassen.** So lange prüft das Gerät die neue Version (**Diagnose → Gerät**: „wird
   noch geprüft“). Wird es vorher ausgesteckt, startet wieder die alte.

Einstellungen, Zugangsdaten und Verlauf bleiben erhalten. Das Gerät hat zwei Firmware-Plätze: Erst nach 60 s stabilem
Lauf gilt die neue Version als gut. Stürzt sie vorher ab, startet der Bootloader wieder die alte.

| Meldung | Lösung |
|---|---|
| „Datei ungültig …“ | Falsche Datei, es muss die Firmware `.bin` sein (nicht das ZIP) |
| „Letztes Update: wurde nicht übernommen“ | Die neue Version startete nicht sauber oder das Gerät wurde in der ersten Minute ausgesteckt. Noch einmal einspielen, sonst Protokoll schicken |
| Oben steht die alte Version, auf dem Display die neue | Bis 0.9.28 ein Anzeigefehler: Seite neu laden. Ab 0.9.29 lädt sie sich selbst neu |
| Upload bricht ab | WLAN schwach: näher an den Router gehen und noch einmal. Die alte Version läuft weiter |
| „Zu wenig freier Speicher …“ | Gerät neu starten, noch einmal versuchen |

## Per USB (neues Gerät oder wenn nichts mehr geht)

1. [Visual Studio Code](https://code.visualstudio.com) installieren, darin die Erweiterung **PlatformIO IDE**.
2. Projekt holen: grüner Knopf **Code → Download ZIP** entpacken (oder mit GitHub Desktop klonen) und den Ordner in
   VS Code öffnen. Beim ersten Mal lädt PlatformIO die Werkzeuge (einige Minuten).
3. Gerät mit einem USB-C-**Datenkabel** anschließen.
4. PlatformIO-Symbol (Ameisenkopf) → **esp32c3 → General → Upload**. Oder im Terminal:

   ```bash
   pio run -t upload
   ```

Wird das Gerät nicht erkannt: BOOT-Taste halten, kurz RESET drücken, BOOT loslassen, noch einmal hochladen. Mitlesen, was
das Gerät tut: `pio device monitor`.

Einstellungen und Verlauf bleiben auch beim USB-Upload erhalten. Sicherheitshalber vorher **Diagnose → Einstellungen
sichern** und **Archiv sichern**.

## Speicheraufteilung (partitions.csv)

| Bereich | Adresse | Größe | Zweck |
|---|---|---|---|
| nvs | 0x9000 | 64 KB | Einstellungen, heutige Tageswerte |
| otadata | 0x19000 | 8 KB | welcher Firmware-Platz startet |
| app0 / app1 | 0x20000 / 0x1F0000 | je 1,81 MB | zwei Firmware-Plätze |
| log | 0x3C0000 | 256 KB | Datenarchiv |

Eine geänderte Aufteilung kommt **nur per USB** aufs Gerät. Zeigt die Diagnose „Datenbereich fehlt“, einmal per USB
aufspielen. Begründung und Lebensdauer: [Datenhaltung.md](Datenhaltung.md).

## Neue Version veröffentlichen

1. `src/version.h` und `CHANGELOG.md` anpassen (Überschrift `## 1.2.3 – Datum`).
2. Prüfen:

   ```bash
   ./test/native/run_tests.sh
   pio run
   python3 tools/check_size.py
   ```

3. Auf `main` pushen und den grünen Lauf unter **Actions** abwarten.
4. Veröffentlichung anlegen: auf GitHub **Releases → Draft a new release**, als Tag `v1.2.3` eintippen („Create new tag“),
   **Publish release**. GitHub baut die Firmware noch einmal und ergänzt nach etwa 2 Minuten Datei und Text aus dem
   Änderungsverlauf. Oder mit einem Tag über Git:

   ```bash
   git tag v1.2.3
   git push origin v1.2.3
   ```

## Optional: Flash-Verschlüsselung

Zugangsdaten liegen verschlüsselt im Gerät, der Schlüssel aber im selben Flash. Das schützt vor zufälligem Mitlesen,
nicht vor jemandem, der den Chip gezielt ausliest. Vollen Schutz böte die Flash-Verschlüsselung des ESP32-C3. Sie ist
**nicht umkehrbar** und für ein Gerät im Familienkreis nicht vorgesehen. Vor einer Weitergabe: Werkseinstellungen.
