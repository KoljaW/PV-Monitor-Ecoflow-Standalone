# EcoFlow-Protokoll: was bekannt ist und woher

**Wichtig:** Nichts hier wurde bisher an einer echten Stream Ultra gemessen. Alles stammt aus den unten
genannten Quellen und ist dort übereinstimmend dokumentiert. Phase 0 (`tools/phase0/ecoflow_probe.py`)
bestätigt oder korrigiert es.

## Quellen (Lizenz geprüft)

| Quelle | Lizenz | Genutzt für |
|---|---|---|
| [tolwi/hassio-ecoflow-cloud](https://github.com/tolwi/hassio-ecoflow-cloud) (Home Assistant) | Apache-2.0 | Login-Ablauf, MQTT-Themen, Feldnummern `stream_ac.proto`, Open-API-Signatur, Hinweise zu SoC-Fallback und Client-ID-Limit |
| [foxthefox/ioBroker.ecoflow-mqtt](https://github.com/foxthefox/ioBroker.ecoflow-mqtt) | MIT | Feldliste Stream Ultra (`ef_stream_ultra_data.js`), XOR-Regel, `latestQuotas`-Anforderung, dekodierte Beispieldaten (`test/data2/stream_ultra.json`), Bedeutung `cmsChgDsgState` |

Übernommen wurden nur **Fakten** (Feldnummern, Namen, Abläufe). Der Code ist neu geschrieben; es werden keine
`.proto`-Dateien mitgeliefert. Siehe `NOTICE.md`.

## Weg 1: Offizielle Open API (empfohlen)

* Schlüssel aus dem EcoFlow-Entwicklerportal (developer-eu.ecoflow.com), kein Kontopasswort nötig.
* `GET https://api-e.ecoflow.com/iot-open/sign/device/quota/all?sn=<SN>` → JSON mit denselben Feldnamen wie unten.
* `GET .../iot-open/sign/device/list` → `online` je Gerät.
* Kopfzeilen `accessKey`, `nonce`, `timestamp` (ms), `sign` = HMAC-SHA256(secretKey,
  `"<sortierte Parameter>&accessKey=…&nonce=…&timestamp=…"`), hex klein.
* Fehlercode `8513` = Schlüssel ungültig (oder falsche Region).
* Ist das Gerät offline, liefert die Cloud die letzten bekannten Werte → die Firmware übernimmt sie dann **nicht**.

## Weg 2: App-Zugang (inoffiziell, wie im Lastenheft)

1. `POST https://api-e.ecoflow.com/auth/login` mit `{"email", "password": base64(pw), "scene":"IOT_APP", "userType":"ECOFLOW"}`
   → `data.token`, `data.user.userId`. Fehlercode + `message != "Success"` = Zugangsdaten abgelehnt.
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

## Shelly

* Gen1 (3EM): `GET /status` → `total_power` (Summe, + = Bezug), Basic-Auth.
* Gen2+ (Pro 3EM, 3EM-63): `GET /rpc/EM.GetStatus?id=0` → `total_act_power`, Digest-Auth SHA-256, Benutzer `admin`.
* Erkennung: `GET /shelly` (immer ohne Anmeldung): mit `gen` → Gen2+, mit `type` → Gen1.
* Nicht unterstützt: 3EM im Einphasen-Profil (`EM1`-Komponenten) – dann „nur EcoFlow“ nutzen.
