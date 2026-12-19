// Dekodierung der EcoFlow-App-MQTT-Nachrichten (Protobuf) der Stream-Familie.
//
// Quellen der Feldnummern (nur Zahlen/Namen übernommen, kein Code):
//  - tolwi/hassio-ecoflow-cloud, stream_ac.proto (Apache-2.0)
//  - foxthefox/ioBroker.ecoflow-mqtt, ef_stream_ultra_data.js (MIT)
// Beide Quellen stimmen für alle hier genutzten Felder überein.
// Rahmen: HeaderMessage { repeated Header header = 1; }
//   Header: pdata=1 src=2 dest=3 enc_type=6 cmd_func=8 cmd_id=9 seq=14 code=22 device_sn=25
//   enc_type == 1 und src != 32  ->  pdata[i] ^= (seq & 0xFF)
#pragma once
#include <cstddef>
#include <cstdint>

#include "fields.h"

namespace pv {

struct FieldUpdate {
  Field field;
  float value;
};

struct EcoflowParseResult {
  static constexpr int kMaxUpdates = 40;
  FieldUpdate updates[kMaxUpdates];
  int count = 0;
  int frames = 0;          // Anzahl Header-Rahmen
  int knownFrames = 0;     // davon dekodiert
  int unknownFrames = 0;   // unbekannte cmd_func/cmd_id (protokolliert, verworfen)
  bool malformed = false;  // Protobuf kaputt -> komplett verworfen
  bool offlineHint = false;  // Header code == "-2" (aus ioBroker, ungeprüft)
  int lastCmdFunc = -1, lastCmdId = -1;

  void add(Field f, float v);
  bool has(Field f, float* out = nullptr) const;
};

// Dekodiert eine komplette MQTT-Nutzlast. Wirft nie, verändert payload nicht.
// Bei malformed == true sind KEINE Werte übernommen (alles oder nichts).
void parseEcoflowPayload(const uint8_t* payload, size_t len, EcoflowParseResult& out);

// Erzeugt die einzige erlaubte Sendung: die Datenanforderung "latestQuotas"
// (Protobuf-Header ohne Nutzdaten, wie ioBroker für die Stream-Familie).
// Liefert die Länge oder 0 bei zu kleinem Puffer.
size_t buildLatestQuotasRequest(uint8_t* buf, size_t cap, uint32_t seq);

}  // namespace pv
