# Fremde Werke und Quellen

## Bibliotheken (werden beim Build geladen, nicht im Repository)

| Bibliothek | Version | Lizenz |
|---|---|---|
| Arduino-ESP32 Core (über pioarduino platform-espressif32 55.03.31) | 3.3.x | LGPL-2.1 / Apache-2.0 (ESP-IDF) |
| ArduinoJson (Benoît Blanchon) | 7.2.1 | MIT |
| PubSubClient (Nick O'Leary) | 2.8 | MIT |
| ESP-IDF Mozilla-Zertifikatsbündel | im Core | MPL-2.0 (Daten) |

## Protokoll-Informationen

Feldnummern, Feldnamen und Abläufe des EcoFlow-Zugangs wurden aus folgenden Projekten **als Fakten**
übernommen; es wurde kein Code und keine `.proto`-Datei kopiert:

* tolwi/hassio-ecoflow-cloud – Apache License 2.0 – https://github.com/tolwi/hassio-ecoflow-cloud
* foxthefox/ioBroker.ecoflow-mqtt – MIT License, Copyright (c) 2023-2026 foxthefox – https://github.com/foxthefox/ioBroker.ecoflow-mqtt
* shuette42/ecoflow-energy-ha – MIT License, Copyright (c) 2026 shuette42 – https://github.com/shuette42/ecoflow-energy-ha
  (Abgleich der Stream-Feldnummern und Vorzeichen, Fehlercode 8521; Stand Commit e6a08b0)

Die Testnachricht `test/native/fixtures/stream_fixture.h` enthält Zahlenwerte aus
`ioBroker.ecoflow-mqtt/test/data2/stream_ultra.json` (MIT, Copyright (c) 2023-2026 foxthefox),
neu in Protobuf verpackt. `real_bk11.h` enthält eigene, anonymisierte Mitschnitte.

EcoFlow, Stream und Shelly sind Marken ihrer jeweiligen Inhaber. Dieses Projekt steht in keiner Verbindung zu ihnen.
