# Wartungsanleitung und Fehlercodes

Für die Person, die das Gerät eingerichtet hat und Fernhilfe leistet.

## Fernhilfe – was man sich schicken lässt

1. Webinterface öffnen (`http://pvmonitor.local` oder IP von der Info-Seite des LCD).
2. **Diagnose → Protokoll herunterladen** → Datei `pv-monitor-protokoll.txt` per Mail/Messenger schicken lassen.
   Das Protokoll enthält **keine** Passwörter, Schlüssel, E-Mail-Adressen oder Token
   (werden nie protokolliert und zusätzlich vor dem Speichern geschwärzt).
3. Alternativ Foto der Diagnoseseite: Neustartgrund, Laufzeit, WLAN-Stärke, letzter Datenempfang, Version.

Ohne Webinterface: Taste kurz drücken, bis die **Info-Seite** kommt (falls zugeschaltet): Uhrzeit, IP, WLAN-Stärke,
Version, Fehlercodes.

## Fehlercodes

| Code | Anzeige | Bedeutung | Was tun |
|---|---|---|---|
| E01 | Kein WLAN, bitte Router prüfen | WLAN seit > 30 s weg | Router prüfen. Gerät versucht endlos neu (Pausen 5 s … 60 s). Nach 5 min öffnet es zusätzlich den Hotspot `PV-Monitor-XXXX` (z. B. nach Routertausch: dort neues WLAN eintragen). |
| E02 | Keine Verbindung zu EcoFlow | WLAN da, EcoFlow-Server nicht erreichbar, Werte veraltet | Internet prüfen. Shelly-Wert läuft lokal weiter. Neue Versuche mit wachsenden Pausen. |
| E03 | EcoFlow-Zugang abgelehnt | Login (Passwort) bzw. Open-API-Schlüssel abgelehnt | Zugangsdaten im Webinterface neu eingeben. Nach **3 Ablehnungen** wartet das Gerät 6 h (keine Login-Schleife, kein Konto-Sperren). Neue Zugangsdaten heben die Sperre sofort auf. |
| E04 | Akku meldet sich nicht | Stream ist offline (Cloud meldet offline bzw. keine Daten mehr) | Stream eingeschaltet? Stream-WLAN ok (EcoFlow-App)? **Kein** Neustart des Monitors deswegen. |
| E05 | (kleiner Hinweis) | Shelly antwortet nicht | IP geändert? Im Router feste IP vergeben. Rest läuft weiter. |
| E06 | (kleiner Hinweis) | Shelly-Passwort falsch | Passwort im Webinterface neu setzen. Wiederholung nur alle 60 s. |
| E07 | Keine Daten vom Akku – Seriennummer prüfen | Verbunden, aber seit 5 min keine Daten zu dieser Seriennummer | Seriennummer (Hauptgerät!) prüfen, Groß-/Kleinschreibung egal. |
| E08 | (Info-Seite) | Uhrzeit nicht per NTP gestellt | Internet/Firewall (UDP 123). Tageswerte zählen erst mit gültiger Uhr; Open API braucht die Uhr. |
| E09 | (Info-Seite) | Lichtsensor gestört (verrauscht/offen oder > 20 h am Anschlag) | Verkabelung GPIO3 prüfen. Bis dahin feste mittlere Helligkeit. |
| E10 | Abgesicherter Modus | 3 Abstürze in Folge vor 60 s Laufzeit | Nur WLAN + Webinterface laufen. Protokoll holen, ggf. andere Firmware einspielen oder Werkseinstellungen. Ein Neustart per Stromstecker beendet den Modus. |
| E11 | Bitte einrichten | Kein WLAN eingerichtet | Hotspot `PV-Monitor-XXXX` (Passwort steht auf dem LCD) → Einrichtung. |
| E12 | Nebengerät gewählt: Seriennummer des Hauptgeräts nehmen | Seriennummer gehört zu einem Nebengerät (`distributedDeviceStatus = 2`) | Bei mehreren Geräten im EcoFlow-System die SN des **Hauptgeräts** eintragen. Bis dahin zeigt das Gerät nur den eigenen Akkustand, Sonne/Haus/Akkuleistung als „--“ (ein Nebengerät sendet dort 0). |
| E13 | (Info-Seite) | Mehr als die Hälfte der EcoFlow-Nachrichten unlesbar | Protokoll hat sich evtl. geändert → Phase-0-Skript laufen lassen, Mitschnitt an Entwickler; Umstieg auf Open API prüfen. |
| E14 | (Info-Seite) | Freier Speicher < 20 KB | Protokoll schicken (Speicherleck?). Gerät rettet sich ggf. selbst per Watchdog. |

Vollbildmeldungen (abwechselnd 5 s mit den Werten): E11, E01, E03, E02, E04, E07, E12 – in dieser Rangfolge.
Alle anderen nur auf der Info-Seite und im Webinterface.

## Selbstheilung (was das Gerät allein macht)

| Situation | Reaktion |
|---|---|
| MQTT liefert 60 s nichts | Daten neu anfordern |
| 3 min nichts | MQTT neu verbinden |
| 10 min nichts | neu anmelden; danach nur noch alle 10 min anfordern, stündlich neu anmelden |
| WLAN da, aber 60 min **kein** erfolgreicher Verbindungsaufbau **und** auch der Shelly antwortet nicht | Neustart (höchstens 1× pro Stunde) |
| Netz- oder EcoFlow-Aufgabe hängt (kein Lebenszeichen) | Neustart (höchstens 1× pro Stunde) |
| Anzeige-Aufgabe hängt 30 s | Hardware-Watchdog startet neu |
| LCD zeigt Zeichensalat | Neuinitialisierung alle 10 min |
| Neue Firmware stürzt ab | Bootloader startet die alte Version |

## Werkseinstellungen

Taste **15 s** halten (Countdown auf dem LCD, Loslassen bricht ab) **oder** Webinterface → Diagnose →
Werkseinstellungen. Löscht WLAN, Passwörter, Schlüssel, Einstellungen, Tageswerte und die MQTT-Client-ID.
**Vor jeder Weitergabe des Geräts durchführen.**

Webpasswort vergessen → nur über Werkseinstellungen (absichtlich, keine Hintertür).

## Sichern / Wiederherstellen

Diagnose → Sicherung herunterladen (JSON, **ohne** Passwörter/Schlüssel/E-Mail). Beim Wiederherstellen bleibt das
aktuelle WLAN unverändert; Zugangsdaten danach neu eingeben.

## Regelmäßige Kontrolle (optional, z. B. halbjährlich)

* Diagnose: „Letzter Neustart“ sollte „Einschalten“ oder „auf Anforderung“ sein; „Unterspannung“ → Netzteil/Kabel tauschen.
* Freier Speicher (min) stabil, kein Abwärtstrend.
* Gelegentlich App-Werte mit dem Display vergleichen.
