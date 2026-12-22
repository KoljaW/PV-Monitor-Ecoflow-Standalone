# Shelly-Anbindung

Der Shelly ist **optional**. Er liefert den Netzwert (Bezug/Einspeisung am
Hausanschluss) direkt im Heimnetz, schneller als die EcoFlow-Cloud. Das Gerät **liest nur** (HTTP GET). Am Shelly wird
nie etwas eingestellt, geschaltet oder geändert.

## Unterstützte Geräte

| Gerät | Generation | Abfrage | Werte |
|---|---|---|---|
| Shelly 3EM | 1 | `GET /status` | `emeters[0..2]`: `power`, `voltage`, `current`, `pf`, `is_valid`, `total`, `total_returned`; `total_power` |
| Shelly EM (2 Zangen) | 1 | `GET /status` | wie oben, 2 Kanäle; Summe bildet das Gerät selbst |
| Shelly Pro 3EM, 3EM-63 (dreiphasig) | 2+ | `GET /rpc/EM.GetStatus?id=0`, alle 60 s `GET /rpc/EMData.GetStatus?id=0` | `a_/b_/c_act_power`, `_voltage`, `_current`, `_pf`, `_freq`, `_errors`, `total_act_power`, `errors`; Zähler `total_act`, `total_act_ret` |
| Shelly Pro EM, EM Gen3, Pro 3EM im Einphasen-Profil | 2+ | `GET /rpc/Shelly.GetStatus` | `em1:N`: `act_power`, `voltage`, `current`, `pf`, `freq`, `errors`; `em1data:N`: `total_act_energy`, `total_act_ret_energy` |

Erkennung: `GET /shelly` (braucht nie eine Anmeldung). Mit `gen` → 2. Generation oder neuer (`auth_en` = Passwort
gesetzt), mit `type` → 1. Generation (`auth`). Bei der 2. Generation versucht das Gerät zuerst den dreiphasigen
Baustein (EM); gibt es ihn nicht (HTTP 404), nimmt es die Einzelkanäle (EM1). Beides lässt sich im Expertenmodus fest
einstellen.

**Quellen:** offizielle Shelly-API-Dokumentation zu EM, EM1, EMData und EM1Data (als PDF im Quellcode des
ioBroker-Shelly-Adapters enthalten, Stand 14.12.2025; die Seite shelly-api-docs.shelly.cloud war aus der
Entwicklungsumgebung nicht erreichbar), Gerätedefinitionen des ioBroker-Adapters (`src/lib/devices/gen1/shellyem3.ts`:
Feldnamen `power`, `total`, `total_returned`, `pf`, `voltage`, `current` je `emeter`) und Home Assistant
(`homeassistant/components/shelly/sensor.py`, Bibliothek `aioshelly`). Hinweis: Im Beispiel der offiziellen Doku zu
`EM.GetStatus` steht für Phase C einmal `c_active_power` statt `c_act_power` – unser Code nimmt in diesem Fall die
Summe `total_act_power` des Shelly und markiert Phase C als „nicht gemessen“ (Test `shelly_full_readings_all_generations`).

## Anmeldung

| Generation | Verfahren | Benutzer |
|---|---|---|
| 1 (3EM, EM) | HTTP Basic | frei wählbar, Standard `admin` (Feld „Benutzer“, Expertenmodus) |
| 2+ | HTTP Digest mit SHA-256; Bereich (realm) = Geräte-ID | immer `admin` (so auch Home Assistant) |

Ist in der Shelly-App kein Passwort gesetzt, bleibt das Feld leer. Ein falsches Passwort wird nur einmal pro Minute
wieder versucht, damit der Shelly nicht sperrt. Die Digest-Nonce wird bei jeder neuen Aufforderung des Shelly neu
übernommen und der Zähler zurückgesetzt (ioBroker hatte genau hier einen Fehler, der nach ~7500 Abfragen zuschlug).

## Wie andere Projekte es machen – und warum wir anders abfragen

| | Home Assistant (aioshelly) | ioBroker-Adapter | PV Monitor |
|---|---|---|---|
| Gen1 | Push per CoIoT (CoAP, UDP 5683); HTTP für `/shelly`, `/status`, `/settings` | Standard MQTT, alternativ CoAP; zusätzlich HTTP-Abfragen alle 15 s (Voreinstellung `polltime`) | HTTP `GET /status` alle 3 s (mindestens 2 s) |
| Gen2+ | WebSocket (RPC), Abfrage `Shelly.GetStatus` | MQTT; zusätzlich HTTP-Abfragen | HTTP `GET` auf den EM- bzw. Shelly-Status |
| Zeitlimits | 10–15 s je Aufruf, eine Wiederholung bei Abbruch („Gen1 devices under load can close the connection mid-body“) | – | 1,5 s je Aufruf (Test 2 s), eine Wiederholung bei Abbruch |

Push (CoIoT/MQTT) würde verlangen, **Einstellungen am Shelly zu ändern** (CoIoT-Ziel bzw. MQTT-Server eintragen). Bei
der 1. Generation schließt MQTT außerdem die Shelly-Cloud aus. Beides widerspricht unserer Regel „nur lesen, nichts
am Fremdgerät ändern“ – und am Einsatzort hängt der Shelly an EcoFlow. Darum bleibt es beim Abfragen per HTTP, aber
schonend und mit harten Zeitlimits.

**Und CoIoT nur mithören (ohne etwas am Shelly einzustellen)?** Geprüft, bewusst nicht umgesetzt: Gesendet
wird dabei per UDP-Multicast; der kommt im WLAN je nach Router unzuverlässig an (Multicast wird oft gedrosselt oder
verworfen), und ob und wie oft der Shelly ohne eingetragenes Ziel sendet, hängt von seinen Einstellungen ab – das
dürfen wir nicht ändern. Dazu käme ein zweiter Empfangsweg (CoAP-Parser) bei schon knappem Firmware-Platz. Die
HTTP-Abfrage alle 3 s ist am Gerät gemessen schnell (meist 60–150 ms) und zuverlässig. Ein Vorteil von CoIoT wäre nur
etwas schnellere Reaktion bei Laständerungen – für eine Anzeige ohne Steuerung nicht nötig.

## Wenn der Shelly ab und zu hängt (z. B. 3EM der 1. Generation zu Hause)

Der Webserver der 1. Generation ist schwach; unter Last bricht er Antworten auch mal ab. Was das Gerät dagegen tut:

1. **Höchstens alle 2 s** (Gen1) bzw. 1 s (Gen2+), Standard 3 s. Jede Anfrage mit „Connection: close“.
2. **Eine Wiederholung** nach 0,3 s, wenn die Verbindung abbricht (Diagnose zeigt „Wiederholungen“). Erst nach 3 Fehlschlägen
   in Folge oder 20 s ohne Wert erscheint E05.
3. **Adresse einmal auflösen** und merken – kein DNS/mDNS bei jeder Abfrage. Nach 5 Fehlschlägen neu auflösen, nach
   10 Fehlschlägen Generation und Messart neu erkennen.
4. **Steigende Pausen** nach 3 Fehlschlägen (3 s bis 60 s, mit Zufall), danach sofort wieder normal.
5. **Antworten über 12 KB** werden verworfen, Zeitlimit 1,5 s für Aufbau und Lesen.
6. Fällt der Shelly aus, nimmt die Anzeige nach `shOldS`/`shMissingS` automatisch den EcoFlow-Netzwert (wenn vorhanden).

Diagnose (Expertenmodus) → „Shelly-Verbindung“: IP, Messart, Antwortzeit, Fehlschläge in Folge, Wiederholungen,
letzter HTTP-Code. Steigen die Wiederholungen ständig: Abfrage auf 5 s stellen, WLAN-Empfang des Shelly prüfen.

## Shelly zusätzlich in EcoFlow (Einsatzort) – Wechselwirkungen

* **Keine doppelten Werte:** Shelly und EcoFlow (`powGetSysGrid`) messen denselben Zähler. Die Berechnung nimmt für
  den Netzwert immer **genau eine** Quelle (Einstellung „Netzwert“: automatisch = Shelly, sonst EcoFlow; nur Shelly; nur
  EcoFlow) und addiert nie. Der Hausverbrauch ist entweder EcoFlows eigener Wert oder Netz + Stream – auch hier wird
  nichts doppelt gezählt.
* **Vergleich und Plausibilität:** Diagnose → Vergleich zeigt beide Rohwerte und die Abweichung. Zeigen sie mehrere
  Abfragen lang entgegengesetzte Richtung, warnt die Seite: Dann ist ein Wert falsch herum (Shelly umgekehrt eingebaut
  oder Einstellung „umkehren“). Kleine Abweichungen sind normal, weil EcoFlow seltener meldet.
* **Belastung des Shelly:** Wie EcoFlow selbst den Shelly anspricht, ist uns nicht bekannt (nicht gemessen). Unser
  Mitlesen ist nur lesend und selten (Standard 3 s). Gen2+-Geräte vertragen mehrere Abfrager. Falls es dort Aussetzer
  gibt: Abfrage auf 5 s, oder Shelly im PV Monitor ausschalten und „Netzwert: nur EcoFlow“ wählen.
* **Shelly-Cloud:** Die lokale Abfrage funktioniert unabhängig davon, ob der Shelly in der Shelly-App/Cloud
  eingerichtet ist. Ist dort ein Passwort gesetzt, muss es auch hier eingetragen werden.

## Was einstellbar ist

| Einstellung | Laie/Experte | Bedeutung |
|---|---|---|
| Shelly benutzen, Adresse, Passwort | Laie | Adresse am besten als feste IP; „Im Netz suchen“ zeigt Modell, Generation und ob ein Passwort gesetzt ist |
| Benutzer | Experte | nur 1. Generation |
| Generation | Experte | automatisch / 1 / 2+ |
| Messart | Experte | automatisch / dreiphasig (EM) / Einzelkanäle (EM1) |
| Zur Netzsumme zählen | Experte | Phasen bzw. Kanäle einzeln abwählen (z. B. zweite Zange eines EM an einer Wallbox) |
| Abfrage alle | Experte | 1–10 s, Gen1 mindestens 2 s |
| Shelly umkehren, Netzwert-Quelle, alt/fehlt-Zeiten | Experte (Berechnung) | siehe Wartungsanleitung |

Angezeigt werden (Expertenmodus): je Phase Leistung, Spannung, Strom, Leistungsfaktor, Netzfrequenz, Zählerstände
Bezug/Einspeisung und Fehlermeldungen des Shelly. Meldet der Shelly selbst einen Messfehler (`power_meter_failure`,
`is_valid=false`), wird sein Wert **nicht** genommen.

Nicht genutzt: Schalt- und Steckdosen-Shellys (Plug, 1PM), Scheinleistung, Neutralleiterstrom, Kalibrierung – alles
ohne Nutzen für die Anzeige bzw. ändernd.
