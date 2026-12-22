# Sicherheit und Datenschutz

Diese Seite beschreibt, was das Gerät schützt und was nicht. Bei jeder Änderung,
die Passwörter, das Webinterface, Sicherungen oder Verbindungen nach außen betrifft, wird sie mitgepflegt (siehe
`CLAUDE.md`).

## Kurzfassung

| Thema | Umsetzung | Bewertung |
|---|---|---|
| EcoFlow | Nur Cloud, kein BLE. TLS mit Zertifikatsprüfung. Einzige Sendung ist die Datenanforderung, nie Stellbefehle | gut |
| Shelly | Nur lesend im Heimnetz, Digest-Anmeldung, falls gesetzt | gut (Heimnetz ohne TLS, siehe unten) |
| Webinterface | Passwort (PBKDF2-HMAC-SHA256, 10 000 Runden, zufälliges Salz), Sitzungs-Cookie (HttpOnly, SameSite=Strict, 12 h); auf Wunsch „Angemeldet bleiben“ (eigenes Cookie, 30 Tage fest, im Gerät nur SHA-256 des Schlüssels) | gut |
| Falsche Passwörter | Nach 5 Fehlversuchen Sperre; sie verdoppelt sich bei jeder neuen Sperre (1, 2, 4, 8 bis 15 min) | gut |
| Fremde Webseiten | POST nur mit Kopfzeile `X-PV: 1` (CSRF-Schutz), Host-Prüfung gegen DNS-Rebinding, CSP, `X-Frame-Options: DENY` | gut |
| Zugangsdaten im Gerät | AES-256-GCM verschlüsselt im NVS, gerätespezifischer Zufallsschlüssel | mittel (Schlüssel liegt ebenfalls im Flash, siehe unten) |
| Protokoll | Geheimnisse werden vor dem Speichern geschwärzt, keine E-Mail | gut |
| Sicherung | Ohne Passwörter, Schlüssel, E-Mail. WLAN wird beim Einspielen nie geändert | gut |
| Einrichtungs-Hotspot | WPA2, 8-stelliges Passwort, je Gerät zufällig und fest (für den QR-Zettel), auch nach Werkseinstellungen. Zu sehen auf dem Display bei offenem Hotspot, auf dem Zettel und angemeldet unter `/api/hotspot`. Der Hotspot öffnet nur per Taste, ohne WLAN-Einrichtung oder nach 5 min WLAN-Ausfall; das Webpasswort gilt auch dort | gut |
| Update | Nur angemeldet; Abbild wird geprüft (Größe, Magic, SHA-256); Rückfall auf die alte Version bei Fehlstart | mittel (keine Signatur, siehe unten) |
| Zugriff von außen | Keiner. Keine Portfreigabe, kein Cloud-Dienst des Projekts | gut |
| Ausführliches Protokoll | Start/Stopp nur angemeldet (`POST /api/trace`, `guard(true)`), Download wie das kurze Protokoll (`guard(false)`). Jede Zeile läuft durch dieselbe Schwärzung; der Kopf nennt Einstellungen ohne E-Mail, Passwörter, Schlüssel und Seriennummer; Web-Pfade ohne Abfrageteil | gut |
| Abgesicherter Modus | „Normal neu starten“ (`/api/safe/exit`) nur angemeldet (`guard(true)`). Absturzbericht enthält nur Aufgabennamen, feste Texte und Web-Pfade ohne Abfrageteil, nie Zugangsdaten | gut |
| EcoFlow-Server | Nur Namen unter `ecoflow.com` werden angenommen (`clampAll`); E-Mail und Passwort gehen nie an einen fremden Server, auch nicht über eine manipulierte Sicherung | gut |
| Daten löschen / Simulation | nur angemeldet (`guard(true)`); Löschen zusätzlich mit Bestätigungswort; Simulation ist erkennbar (lila Hinweis, LCD-Einblendung), endet selbst und nach jedem Neustart | gut |

## Was bewusst nicht geschützt ist (Restrisiken)

0. **„Angemeldet bleiben“ (freiwillig).** Wer ein Gerät mit eingeschaltetem
   „Angemeldet bleiben“ in die Hand bekommt, kommt bis zu 30 Tage ohne Passwort ins Webinterface. Umsetzung wie heute
   üblich: Das **Passwort wird nicht gespeichert**, nur ein zufälliger Anmelde-Schlüssel (128 Bit) im Cookie `pvr`
   (HttpOnly, SameSite=Strict, Max-Age 30 Tage). Im Gerät liegt nur sein SHA-256 (NVS, höchstens 4 Geräte), mit festem
   Ablauf 30 Tage ab Anmeldung (nicht verlängernd). Ohne HTTPS könnte jemand im WLAN das Cookie mitlesen – gleiches
   Restrisiko wie beim Passwort (Punkt 1). Gegenmittel: „Abmelden“ (dieses Gerät), **„Überall abmelden“** (Einstellungen
   → Webpasswort), Passwortwechsel (meldet alle ab) und Werkseinstellungen. Standard ist aus. Der Browser kann das
   Passwort zusätzlich im eigenen Passwort-Manager speichern (Anmeldung ist ein normales Formular).

1. **Webinterface ohne HTTPS.** Im eigenen WLAN geht das Passwort beim Anmelden unverschlüsselt über das
   Heimnetz. Das WLAN selbst ist mit WPA2/WPA3 verschlüsselt. Mitlesen könnte nur, wer schon im WLAN ist. HTTPS auf
   dem Gerät würde bei jedem Aufruf eine Zertifikatswarnung im Browser zeigen; für ältere Nutzer ist das
   verwirrender als hilfreich. Empfehlung: Webpasswort nirgends sonst verwenden.
2. **Schlüssel der Geheimnisse liegt im Flash.** Wer das Gerät in die Hand bekommt und den Chip gezielt ausliest,
   kann die Zugangsdaten entschlüsseln. Abhilfe wäre die Flash-Verschlüsselung des ESP32-C3. Sie ist **nicht
   umkehrbar** und erschwert Updates; für ein Gerät im Familienkreis nicht vorgesehen. **Vor Weitergabe:
   Werkseinstellungen** (Taste 15 s), danach EcoFlow-Passwort ändern, wenn das Gerät in fremde Hände geht.
3. **Update ohne Signatur.** Wer das Webpasswort kennt, kann eine beliebige Firmware einspielen. Schutz ist das
   Webpasswort.
4. **Shelly im Heimnetz ohne TLS.** Der Shelly spricht nur HTTP. Es werden nur Leistungswerte gelesen.
5. **EcoFlow-App-Zugang.** Beim App-Login liegt das Kontopasswort auf dem Gerät (mit Zustimmung). Die Open API
   vermeidet das (Access-/Secret-Key, nur lesend genutzt).

## Prüfliste vor jeder Veröffentlichung

- [ ] „Angemeldet bleiben“: nur Hash im Gerät, Abmelden/Überall abmelden/Passwortwechsel löschen die Einträge, Cookie HttpOnly + SameSite=Strict.
- [ ] Kein `setInsecure`, keine abgeschaltete Zertifikatsprüfung (`grep -r setInsecure src` ist leer).
- [ ] Neue Einstellungen mit Geheimnis: nicht in `settingsToJson`, nur `…Set`; in `updateLogSecrets` aufgenommen.
- [ ] Neue Web-Adressen: `guard(true)` für alles, was etwas ändert (POST), `guard(false)` für Lesendes.
- [ ] Neue Texte aus dem Gerät im Browser: über `esc()` oder `textContent`, nie roh in `innerHTML`.
- [ ] Sicherung: Rundlauftest `backup_roundtrip_keeps_every_setting` um neue Felder erweitern.
- [ ] Nichts, was eine Stellgröße an EcoFlow oder Shelly sendet.
- [ ] Löschende Web-Adressen (`/api/factory`, `/api/data/delete`) verlangen zusätzlich ein Bestätigungswort im Rumpf.
- [ ] Werkseinstellungen löschen alles: Einstellungen, Zugangsdaten, Verlauf, Aufzeichnung.
- [ ] Testdaten und Beispiele ohne Seriennummern, MAC-Adressen, E-Mail-Adressen (das Repository ist öffentlich).
- [ ] Simulation: sendet nichts nach außen, speichert nichts dauerhaft, ist im Webinterface und auf dem LCD erkennbar.

## Datenschutz

- Gespeichert werden Energiewerte (Leistung, Tageswerte, Kurven) nur im Gerät, keine Daten an Dritte außer der
  Anfrage an EcoFlow (die Daten liegen dort ohnehin).
- E-Mail-Adresse und Passwörter erscheinen nie im Webinterface, im Protokoll oder in Sicherungen.
- Die Archivsicherung (`pv-monitor-archiv-….bin`) enthält Energiewerte des Haushalts; sie zeigt z. B., wann jemand
  zu Hause ist (Verbrauchskurve). Nur an Vertrauenspersonen weitergeben.
