# PV Monitor – EcoFlow Stream Ultra auf einem 4×20-LCD

Kleines, eigenständiges Anzeigegerät (ESP32-C3 + 2004-LCD) für eine **EcoFlow Stream Ultra** – ohne
Smart-Home-Zentrale, ohne eigenen Server. Einstecken und ablesen; mehr Werte und Verläufe im Browser
(`http://pvmonitor.local`). Die Daten kommen **über die EcoFlow-Cloud** (kein Bluetooth) und optional
lokal von einem **Shelly-Energiemesser** am Hausanschluss. Das Gerät **liest nur** – es schaltet und verstellt nichts.

```
Sonne:         642 W
Haus:          310 W
Akku:   87 %    lädt
Netzbezug:       0 W
```

## Was es kann

- **Display:** Hauptwerte, Tageswerte, große Ziffern, Tipp bei viel Sonne; Seiten und Reihenfolge frei wählbar.
  Helligkeit nach Raumlicht, nachts aus. Beleuchteter Taster als Status-Anzeige.
- **Webinterface** (fürs Handy gebaut): Übersicht mit Live-Bild des Displays, Verlauf über Tage, Monate und Jahre mit
  CSV-Export, Einstellungen, Diagnose, Update, Sicherung. Einfach für Laien, mit Schalter für Experten.
- **Selbstständig:** verbindet sich nach Störungen von selbst neu, erklärt Fehler in Alltagssprache, zwei
  Firmware-Plätze mit Rückfall, auf 10 Jahre Dauerbetrieb ausgelegt.
- **Datenschutz:** Zugangsdaten nur verschlüsselt im Gerät, nie in Protokollen oder Sicherungen. TLS mit Prüfung. Keine
  Portfreigabe.

**EcoFlow-Zugang:** Standard ist der Login wie in der EcoFlow-App (sofort nutzbar, inoffiziell). Optional geht die
offizielle Open API mit Schlüssel aus dem EcoFlow-Entwicklerportal.

**Stand der Erprobung:** Hardware, EcoFlow- und Shelly-Anbindung laufen auf dem echten Gerät. Was noch nicht am Gerät
bestätigt ist (vor allem Werte mit angeschlossenen PV-Modulen), steht offen in
[Lastenheft, Abschnitt 12](docs/Lastenheft.md#12-abnahme).

## Firmware

Es gibt **eine** Firmware. Fertige Datei: unter **Releases**, für den neuesten Stand im jüngsten grünen Lauf unter
**Actions** (Artifacts → `firmware`). Einspielen: Webinterface → Diagnose → Update.
Selbst bauen (PlatformIO):

```bash
pio run                        # Ergebnis: .pio/build/esp32c3/firmware.bin
./test/native/run_tests.sh     # Tests der Kernlogik am PC
```

Erstes Aufspielen per USB und alles Weitere: [docs/Flashen.md](docs/Flashen.md).

## Dokumentation

| Für wen | Dokument | Inhalt |
|---|---|---|
| Nutzer | [Kurzanleitung.html](docs/Kurzanleitung.html) | eine Seite in großer Schrift zum Ausdrucken |
| Einrichter | [Installation.md](docs/Installation.md) | Einrichtung, Prüfung vor Ort, Übergabe |
| | [Wartungsanleitung.md](docs/Wartungsanleitung.md) | Fehlercodes E01–E14, Fernhilfe, Selbstheilung |
| | [Flashen.md](docs/Flashen.md) | Update, Aufspielen per USB, neue Version veröffentlichen |
| Nachbau | [Schaltplan.md](docs/Schaltplan.md), [Stueckliste.md](docs/Stueckliste.md) | Verdrahtung und Bauteile |
| Entwicklung | [Lastenheft.md](docs/Lastenheft.md) | Anforderungen mit Stand |
| | [Architektur.md](docs/Architektur.md) | Aufbau der Software, wichtige Entscheidungen |
| | [Protokoll.md](docs/Protokoll.md), [Shelly.md](docs/Shelly.md) | EcoFlow- und Shelly-Schnittstelle |
| | [Datenhaltung.md](docs/Datenhaltung.md) | Speicheraufteilung, Archiv, Flash-Lebensdauer |
| | [Sicherheit.md](docs/Sicherheit.md) | Schutz, Datenschutz, Restrisiken, Prüfliste |
| | [Simulation.md](docs/Simulation.md) | Ausprobieren ohne echte Anlage |
| | [Hardware_Rev2_Ideen.md](docs/Hardware_Rev2_Ideen.md) | Ideen für einen späteren Neubau |
| | [CHANGELOG.md](CHANGELOG.md), [CLAUDE.md](CLAUDE.md) | Änderungsverlauf, Projektregeln |

## Aufbau

```
lib/pvcore/        plattformunabhängige Logik (am PC getestet)
src/               ESP32: Aufgaben, WLAN, Web, EcoFlow, Shelly, LCD, Speicher
web/index.html     Webinterface (wird beim Bauen komprimiert eingebettet)
test/native/       Tests der Kernlogik, mit echten anonymisierten Mitschnitten
tools/             Webseite einbetten, Firmware-Größe prüfen
docs/              Dokumentation
```

Lizenz: MIT (siehe [LICENSE](LICENSE)), fremde Quellen siehe [NOTICE.md](NOTICE.md). EcoFlow und Shelly sind Marken ihrer
Inhaber; das Projekt steht in keiner Verbindung zu ihnen.
