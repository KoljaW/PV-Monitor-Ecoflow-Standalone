# EcoFlow-Protokoll: was bekannt ist und woher

**Wichtig:** Nichts hier wurde bisher an einer echten Stream Ultra gemessen. Alles stammt aus den unten
genannten Quellen und ist dort übereinstimmend dokumentiert. Phase 0 (`tools/phase0/ecoflow_probe.py`)
bestätigt oder korrigiert es.

## Quellen (Lizenz geprüft)

| Quelle | Lizenz | Genutzt für |
|---|---|---|
| [tolwi/hassio-ecoflow-cloud](https://github.com/tolwi/hassio-ecoflow-cloud) (Home Assistant) | Apache-2.0 | Login-Ablauf, MQTT-Themen, Feldnummern `stream_ac.proto`, Open-API-Signatur, Hinweise zu SoC-Fallback und Client-ID-Limit |
| [foxthefox/ioBroker.ecoflow-mqtt](https://github.com/foxthefox/ioBroker.ecoflow-mqtt) | MIT | Feldliste Stream Ultra (`ef_stream_ultra_data.js`), XOR-Regel, `latestQuotas`-Anforderung, dekodierte Beispieldaten (`test/data2/stream_ultra.json`), Bedeutung `cmsChgDsgState` |
| [shuette42/ecoflow-energy-ha](https://github.com/shuette42/ecoflow-energy-ha) (Home Assistant, Stand e6a08b0) | MIT | unabhängiger Abgleich der Feldnummern und Vorzeichen (aus echten Mitschnitten, u. a. Stream Ultra X), Fehlercode 8521 – siehe Abschnitt „Abgleich“ unten |

Übernommen wurden nur **Fakten** (Feldnummern, Namen, Abläufe). Der Code ist neu geschrieben; es werden keine
`.proto`-Dateien mitgeliefert. Siehe `NOTICE.md`.

## Weg 1: Offizielle Open API (optional)

* Schlüssel aus dem EcoFlow-Entwicklerportal (developer-eu.ecoflow.com), kein Kontopasswort nötig.
* `GET https://api-e.ecoflow.com/iot-open/sign/device/quota/all?sn=<SN>` → JSON mit denselben Feldnamen wie unten.
* `GET .../iot-open/sign/device/list` → `online` je Gerät.
* Kopfzeilen `accessKey`, `nonce`, `timestamp` (ms), `sign` = HMAC-SHA256(secretKey,
  `"<sortierte Parameter>&accessKey=…&nonce=…&timestamp=…"`), hex klein.
* Fehlercode `8513` = Schlüssel ungültig (oder falsche Region).
* Ist das Gerät offline, liefert die Cloud die letzten bekannten Werte → die Firmware übernimmt sie dann **nicht**.

## Weg 2: EcoFlow-Login / App-Zugang (Standard; inoffiziell, wie im Lastenheft)

1. `POST https://api-e.ecoflow.com/auth/login` mit `{"email", "password": base64(pw), "scene":"IOT_APP", "userType":"ECOFLOW"}`
   → `data.token`, `data.user.userId`. Fehlercode + `message != "Success"` = Zugangsdaten abgelehnt,
   **außer** Code `8521` (laut shuette42 gelegentlich auch bei korrekten Daten → vorübergehend, zählt nicht als
   Ablehnung). HTTP 401 = abgelehnt; HTTP 429/5xx und Zeitüberschreitung = vorübergehend.
2. `GET /iot-auth/app/certification?userId=…` mit `Authorization: Bearer <token>` →
   `url`, `port` (8883), `certificateAccount`, `certificatePassword`.
3. MQTT über TLS, Client-ID `ANDROID_<UUID>_<userId>`. **Wird gespeichert und wiederverwendet** (S7) – EcoFlow
   begrenzt laut HA-Integration die Zahl neuer Client-IDs pro Tag.
4. Abo: `/app/device/property/<SN>` und `/app/<userId>/<SN>/thing/property/get_reply`.
5. Einzige Sendung: `latestQuotas` auf `/app/<userId>/<SN>/thing/property/get` – ein Protobuf-Header ohne Nutzdaten
   (`src=32, dest=32, seq, from="ios"`), wie ioBroker für die Stream-Familie. Kein `cmd_func`, keine `pdata`
   → technisch kein Stellbefehl.

### Protobuf-Rahmen

```
HeaderMessage { repeated Header header = 1; }
Header { bytes pdata=1; int32 src=2; dest=3; d_src=4; d_dest=5; enc_type=6; check_type=7;
         cmd_func=8; cmd_id=9; data_len=10; need_ack=11; is_ack=12; seq=14; product_id=15;
         version=16; payload_ver=17; ...; string code=22; from=23; module_sn=24; device_sn=25; }
```

XOR: wenn `enc_type == 1` und `src != 32`: `pdata[i] ^= seq & 0xFF`.
Eine Nachricht kann mehrere Header enthalten; jeder Header nur eine Teilmenge der Werte.

| cmd_func / cmd_id | Inhalt | Nutzung |
|---|---|---|
| 254 / 21 | DisplayPropertyUpload | Hauptwerte (Tabelle unten) |
| 32 / 50 | BMSHeartBeatReport | `soc` (Feld 6) als Ersatz |
| 254 / 22, 32 / 2 | Laufzeit, CMS-Herzschlag | ignoriert |
| `code == "-2"` | laut ioBroker: Gerät offline | als Hinweis verwendet (ungeprüft) |

### Felder (DisplayPropertyUpload)

| Feld | Nr. | Typ | Vorzeichen / Bedeutung (abgeleitet) |
|---|---|---|---|
| cmsBattSoc | 262 | float | % (manche Ultra-Firmware meldet 0 → Ersatz bmsBattSoc 242) |
| powGetBpCms | 518 | float | W, **+ = lädt** |
| cmsChgDsgState | 282 | uint | 0 ruht, 1 entlädt, 2 lädt (ioBroker) |
| powGetPvSum | 517 | float | W |
| powGetPv / Pv2 / Pv3 / Pv4 | 361 / 70 / 996 / 997 | float | W je Eingang |
| powGetSysGrid | 515 | float | W am Smart Meter, + = Bezug (vermutet) |
| powGetSysLoad | 516 | float | W Hausverbrauch laut EcoFlow |
| gridConnectionPower | 616 | float | W, **+ = Stream liefert ins Haus** |
| sysGridConnectionPower | 992 | float | Summe aller Streams |
| powGetSchuko1 / 2 | 1210 / 1211 | float | Steckdosen der Stream |
| distributedDeviceStatus | 990 | enum | 0 Wahl, 1 Hauptgerät, 2 Nebengerät |
| gridSysDeviceCnt | 758 | uint | Anzahl Geräte im System |
| moduleWifiRssi | 602 | float | dBm |

**Herleitung der Vorzeichen** aus dem ioBroker-Beispiel: PV 142 W, Haus 111 W, `gridConnectionPower` +108 W,
`powGetBpCms` +30,7 W, `cmsChgDsgState` 2: Die Sonne deckt das Haus (108 W über die Stream) und der Rest
(≈ 31 W) lädt den Akku → + = lädt, + = Stream liefert. Die HA-Kommentare (PV 2051 W, `gridConnectionPower` −967 W,
`powGetBpCms` +1915 W) passen dazu (Stream lädt zusätzlich aus dem Netz). **In Phase 0 bestätigen.**
Für den Fall einer Abweichung kann jedes Vorzeichen im Webinterface umgekehrt werden.

## Echte Mitschnitte (Dezember 2026)

Erster eigener Mitschnitt mit `ecoflow_probe.py app --capture` (anonymisiert, liegt unter
`test/native/fixtures/captures_bk11/`, als PC-Test eingebunden). Gerät: **Stream Ultra (BK11)**, im EcoFlow-System
mit einem zweiten Gerät verbunden, nur am Netz, **ohne PV**, Akku ca. 26 %, keine Last.

| Beobachtung | Bedeutung |
|---|---|
| EcoFlow-Login, Zertifikat, MQTT TLS 8883, Abo, `latestQuotas` | **funktioniert** wie beschrieben (Antwort nach ca. 3 s) |
| Rahmen 254/21 (605 Byte), 32/50 (367 Byte), dazu 32/2 und 254/22 | 254/21 und 32/50 dekodiert; 32/2 und 254/22 unbekannt, werden verworfen |
| alle Rahmen `enc_type = 0` | kein XOR nötig (die XOR-Regel bleibt für andere Firmware drin) |
| 990 = 2, 758 = 2 | eingetragene SN ist ein **Nebengerät** in einem Verbund aus 2 Geräten |
| 262 = 0,0 bei 242 = 26,0 | Nebengerät sendet System-SoC als 0 → Anzeige nimmt 242 |
| 515, 516, 517, 518, 992, 1003, 1004 = 0,0 | Systemwerte beim Nebengerät 0 → werden jetzt als „--“ gezeigt, nicht als „0 W“ |
| 32/50 Feld 6 = 25 (uint), Feld 25 = 25,40 (float) | BMS-SoC; weicht von 242 (26,0) ab → eigenes Feld, sonst springt die Anzeige 25/26 % |
| 602 = −43 | WLAN-Stärke der Stream (dBm) |
| 613 = 233 V, 615 = 50,0 Hz, 619 = 1 | Netzspannung, Frequenz, Netzanschlussstatus (1 = „grid_in“ laut shuette42) |
| 248 = 1920 | vermutlich Kapazität in Wh (Stream Ultra 1,92 kWh) – nicht genutzt |
| 380/442/998/1000 ≈ 2,7 V bei Strom 0 | PV-Eingänge offen (keine Module) |

**Zweiter Mitschnitt – Hauptgerät desselben Verbunds** (`test/native/fixtures/captures_bk11_main/`):

| Beobachtung | Bedeutung |
|---|---|
| 990 = 1, 758 = 2 | Hauptgerät erkannt |
| 262 = 26,0 (= 242) | System-Akkustand nur beim Hauptgerät gefüllt – **bestätigt** die Nebengerät-Behandlung |
| 992 und 1003 = `0x80000001` (−1,4·10⁻⁴⁵) | „negative Null“ mit Rauschbit → Parser setzt \|Wert\| < 0,01 auf 0 (sonst „-0 W“ / „nimmt 0 W“) |
| zusätzlicher Rahmen 53/77 (4 Byte) | unbekannt, wird verworfen |
| 602 = −30 | WLAN-Stärke dieses Geräts |

**Noch offen** (am Einsatzort mit PV und Last): Vorzeichen von 518, 616, 515 in echten Lade-/Entladesituationen,
Vorzeichen der Summe 992 im Verbund.

## Abgleich mit shuette42/ecoflow-energy-ha (Dezember 2026)

Diese Integration wertet die Stream-Familie aus eigenen Mitschnitten aus (`parsers/stream_proto.py`).
Abgleich mit unserer Feldtabelle:

| Feld | dort | unsere Annahme | Ergebnis |
|---|---|---|---|
| 262 / 242 | System-SoC / SoC des einzelnen Geräts | cmsBattSoc / bmsBattSoc | **bestätigt** |
| 518 | Systemakku, „positive = charge“ | powGetBpCms, + = laden | **bestätigt** |
| 616 | grid_connection_power; Summe der PV-Strings = 616, wenn alles eingespeist wird | gridConnectionPower, + = Stream liefert ans Haus | **bestätigt** (Vorzeichen) |
| 517 | Bei einer Stream Ultra X: `70 + 996 + 997` = 517 | powGetPvSum = Sonne gesamt | **bestätigt** für Ultra X |
| 361 / 70 / 996 / 997 | PV-String 1 / 2 / 3 / 4 (Zuordnung 3↔4 dort ausdrücklich unbestätigt) | powGetPv … Pv4 | bestätigt, 3/4 offen |
| 990 | 1 = Hauptgerät, 2 = Nebengerät | distributedDeviceStatus | **bestätigt** |
| 515 | „Summierter Bezug der Stream aus dem Netz“ (≈ Akku-Ladung + Hausanteil aus dem Netz) | powGetSysGrid, Saldo + Bezug / − Einspeisung | **abweichend** – nur als Ersatz ohne Shelly genutzt; **in Phase 0 genau prüfen** |
| 1003 / 1004 | Haus aus Akku / Haus aus Netz | nicht genutzt | – |
| 32/50 | BMS-Heartbeat: 25 = SoC genau, 26/27 = Lade-/Entladeleistung | Feld 6 = SoC | passt zur BMS-Struktur anderer EcoFlow-Geräte in tolwi (`soc = 6`, `f32ShowSoc = 25`) |
| Nebengeräte | senden 0.0 in den Systemfeldern 515–518, 992, 1003, 1004 | E12 bei Nebengerät | passend |

**Bewusst nicht übernommen:**

* Deren Login-Weg „Enhanced/Portal“: WebSocket-MQTT (Port 8084), verschlüsselte Zertifikatsantwort und eine Client-ID,
  die mit aus dem EcoFlow-Webportal herausgelösten Schlüsseln signiert wird. Wir bleiben beim App-Weg (TLS 8883,
  `/iot-auth/app/certification`): einfacher, ohne eingebettete Fremdschlüssel.
* `EnergyStreamSwitch` (cmd 96/97 mit `needAck`), das dort alle 15–25 s gesendet wird: Das ist eine Sendung an das
  Gerät über die reine Datenanforderung hinaus und widerspricht dem Lastenheft (nur `get`).
* Bluetooth (BLE): wird nicht unterstützt.

## Shelly

* Gen1 (3EM, EM): `GET /status` → `emeters[]` (`power`, `voltage`, `current`, `pf`, `is_valid`, `total`,
  `total_returned`) und `total_power` (Summe, + = Bezug), Basic-Auth.
* Gen2+ dreiphasig (Pro 3EM, 3EM-63): `GET /rpc/EM.GetStatus?id=0` → `a_/b_/c_act_power` …, `total_act_power`;
  Zähler `GET /rpc/EMData.GetStatus?id=0` → `total_act`, `total_act_ret`. Digest-Auth SHA-256, Benutzer `admin`.
* Gen2+ Einzelkanäle (Pro EM, EM Gen3, Pro 3EM einphasig, ab 0.9.7): `GET /rpc/Shelly.GetStatus` → `em1:N`,
  `em1data:N`.
* Erkennung: `GET /shelly` (immer ohne Anmeldung): mit `gen` → Gen2+, mit `type` → Gen1.
* Ausführlich mit Quellen und Vergleich zu Home Assistant/ioBroker: [Shelly.md](Shelly.md).
