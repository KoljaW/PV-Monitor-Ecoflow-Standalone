# Firmware bauen und flashen

## Voraussetzungen

* [PlatformIO](https://platformio.org/) (VS Code-Erweiterung oder `pip install platformio`)
* USB-C-Datenkabel

Die Plattform (pioarduino, Arduino-Core 3.3.x) und alle Bibliotheken sind in `platformio.ini`
auf feste Versionen gesetzt und werden beim ersten Build von GitHub geladen.

## Erstes Flashen (per USB)

```bash
pio run -e esp32c3 -t upload
```

Zum Ausprobieren ohne EcoFlow-Konto (Phase 1, nur Hardware):

```bash
pio run -e esp32c3_demo -t upload
```

Serielle Ausgabe (Protokoll live):

```bash
pio device monitor
```

Wird der ESP nicht erkannt: BOOT-Taste halten, kurz RESET drücken, BOOT loslassen, erneut hochladen.

Test des automatischen Rückfalls (Phase 2): `pio run -e esp32c3_absturztest` bauen (**nur bauen**) und die Datei
`.pio/build/esp32c3_absturztest/firmware.bin` **ausschließlich über das Webinterface** einspielen. Sie stürzt 10 s nach
dem Start ab; das Gerät muss von selbst zur vorherigen Version zurückkehren. **Nie per USB aufspielen** – dann gibt es
keine alte Version, zu der es zurückkehren könnte (Abhilfe: normale Firmware per USB aufspielen).

Ausführliche Schritt-für-Schritt-Anleitungen: [anleitung/README.md](anleitung/README.md).

## Updates über das Webinterface

1. Bauen: `pio run -e esp32c3` → Datei `.pio/build/esp32c3/firmware.bin`
2. Webinterface → Diagnose → Update → Datei wählen → „Update starten“.
3. Das Gerät startet neu. Die neue Firmware läuft zunächst „auf Probe“ und wird nach 60 s
   stabilem Lauf bestätigt. Stürzt sie vorher ab oder hängt, startet der Bootloader automatisch
   wieder die alte Version (zwei Firmware-Plätze `app0`/`app1`).

## Version erhöhen

`src/version.h` → `PV_FW_VERSION` anpassen, bauen, Datei weitergeben.

## Tests am PC

```bash
./test/native/run_tests.sh             # C++-Kernlogik (g++, mit Address-/UB-Sanitizer)
python3 tools/phase0/test_probe.py     # Python-Decoder
```

## Speicheraufteilung (partitions.csv)

| Bereich | Größe | Zweck |
|---|---|---|
| nvs | 64 KB | Einstellungen, Tageswerte (groß gewählt: Flash-Schonung durch Wear-Leveling) |
| otadata | 8 KB | welcher Firmware-Platz aktiv ist |
| app0 / app1 | je 1,875 MB | zwei Firmware-Plätze für Update mit Rückfall |
| coredump | 64 KB | Absturzabbild für die Fehlersuche |

## Optional: echte Flash-Verschlüsselung

Zugangsdaten liegen AES-256-GCM-verschlüsselt im NVS; der Schlüssel liegt aber ebenfalls im Flash.
Das schützt vor zufälligem Mitlesen, **nicht** vor jemandem, der den Chip gezielt ausliest.
Vollen Schutz bietet die Flash-Verschlüsselung des ESP32-C3 (eFuses, **nicht umkehrbar**,
danach nur noch verschlüsselte Updates). Für ein Gerät im Familienkreis ist das in der Regel
nicht nötig; vor Weitergabe an Dritte: Werkseinstellungen (Taste 15 s).
