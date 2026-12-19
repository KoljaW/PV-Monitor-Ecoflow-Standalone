# Schritt-für-Schritt-Anleitungen

Für jede Phase aus dem Lastenheft (Kapitel 13.2) gibt es eine eigene Anleitung. Die Phasen bauen
aufeinander auf – bitte in dieser Reihenfolge vorgehen und jede Phase erst abschließen, wenn ihre
**Abschluss-Checkliste** am Ende vollständig abgehakt ist.

| Phase | Anleitung | Ziel | Zeitbedarf (ca.) |
|---|---|---|---|
| – | [Vorbereitung am PC](Vorbereitung_PC.md) | Python, VS Code, PlatformIO, Projekt herunterladen | 30–45 min, einmalig |
| 0 | [Phase 0 – EcoFlow am PC prüfen](Phase0_EcoFlow_am_PC.md) | Zugang testen, Werte und Vorzeichen bestätigen, echte Testdaten | 1–2 h (+ Wartezeit Open-API-Freischaltung) |
| 1 | [Phase 1 – Hardware aufbauen, Demo-Modus](Phase1_Hardware_Demo.md) | LCD, Lichtsensor, Taster, Dimmen | 2–4 h |
| 2 | [Phase 2 – WLAN, Webinterface, Speichern, Update](Phase2_WLAN_Web_Update.md) | Einrichtung, Sicherung, Update mit Rückfall | 1 h |
| 3 | [Phase 3 – EcoFlow auf dem Gerät](Phase3_EcoFlow_Geraet.md) | echte Werte auf dem LCD | 1 h + ein sonniger Tag |
| 4 | [Phase 4 – Shelly und Berechnungen](Phase4_Shelly_Berechnung.md) | Netzwert, Hausverbrauch | 1 h |
| 5 | [Phase 5 – Fehlertests und Dauerlauf](Phase5_Fehlertests_Dauerlauf.md) | Abnahmetests, 30 Tage | 2 h + 30 Tage |
| 6 | [Phase 6 – Zusatzseiten, Tageswerte, Übergabe](Phase6_Zusatzseiten_Uebergabe.md) | Seiten, kWh, Übergabe beim Nutzer | 1–2 h |

## Schreibweise in den Anleitungen

* `So geschriebener Text` wird genau so eingetippt (oder per Kopieren/Einfügen übernommen) und mit **Enter** bestätigt.
* Kästen mit **Erwartet** zeigen, was danach zu sehen sein sollte. Sieht es anders aus, steht darunter meist
  **Wenn nicht**, mit der Lösung.
* Die Anleitungen sind für **Windows 10/11** geschrieben. Abweichungen für **macOS/Linux** stehen jeweils dabei.
* Alles, was Sie notieren sollen, kommt in die Vorlage [Protokollvorlage.md](Protokollvorlage.md)
  (ausdrucken oder als Datei ausfüllen). Diese Notizen brauche ich, falls etwas angepasst werden muss.

## Wenn Sie nicht weiterkommen

1. Den genauen Fehlertext kopieren (oder ein Foto/Bildschirmfoto machen).
2. Notieren, bei welchem Schritt welcher Anleitung es passiert ist.
3. Ab Phase 2: im Webinterface **Diagnose → Protokoll herunterladen** und die Datei mitschicken.
   Sie enthält keine Passwörter.
