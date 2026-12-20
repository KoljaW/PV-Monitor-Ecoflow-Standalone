// Parser für die JSON-Antworten von Shelly und EcoFlow sowie Hilfsfunktionen
// für Digest-Authentifizierung (Shelly Gen2+) und die Open-API-Signatur.
// Alles ohne Netzwerk -> am PC testbar. Geheimnisse werden nur durchgereicht.
#pragma once
#include <cstddef>
#include <cstdint>

#include "ecoflow_proto.h"

namespace pv {

// ------------------------------------------------------------------ Shelly
struct ShellyInfo {
  int gen = 0;         // 1, 2, 3, 4 ... (0 = unbekannt)
  bool authEnabled = false;
  char model[24] = "";
  char id[40] = "";
};
bool parseShellyInfo(const char* json, size_t len, ShellyInfo& out);
// Gen1 /status -> total_power ; Gen2+ /rpc/EM.GetStatus?id=0 -> total_act_power
bool parseShellyGen1Status(const char* json, size_t len, float& totalW);
bool parseShellyEmStatus(const char* json, size_t len, float& totalW);

// Alle Messwerte eines Shelly-Energiemessers (bis 3 Phasen bzw. Kanäle). Feldnamen:
//  Gen1 (3EM, EM): /status -> emeters[i].power/voltage/current/pf/is_valid/total/total_returned, total_power
//  Gen2+ 3-phasig (Pro 3EM, 3EM-63): /rpc/EM.GetStatus?id=0 -> a_/b_/c_act_power, _voltage, _current, _pf,
//        _freq, _errors, total_act_power, errors; /rpc/EMData.GetStatus?id=0 -> total_act, total_act_ret [Wh]
//  Gen2+ Einzelkanäle (Pro EM, EM Gen3, Pro 3EM „monophase“): /rpc/Shelly.GetStatus -> "em1:N" act_power,
//        voltage, current, pf, freq, errors; "em1data:N" total_act_energy, total_act_ret_energy [Wh]
// Quelle: offizielle Shelly-API-Dokumentation (EM, EM1, EMData, EM1Data) und ioBroker/Home Assistant, docs/Shelly.md
struct ShellyReading {
  int n = 0;                 // Anzahl Phasen/Kanäle
  float w[3] = {}, v[3] = {}, a[3] = {}, pf[3] = {};
  bool ok[3] = {};           // Kanal gemessen und ohne Fehlermeldung
  float freq = 0;            // Hz (0 = unbekannt)
  float totalW = 0;          // Summe der gewählten Kanäle (+ = Bezug)
  bool hasEnergy = false;
  double importWh = 0, exportWh = 0;  // Zählerstände des Shelly (Summe der gewählten Kanäle)
  bool meterFailure = false;  // Shelly meldet Messfehler (power_meter_failure / is_valid=false) -> Wert nicht nehmen
  char note[48] = "";         // erste Fehlermeldung des Shelly (z. B. out_of_range:current)
};
// mask: Bit i = Kanal i zählt zur Summe (Standard 7 = alle)
bool parseShellyGen1Full(const char* json, size_t len, uint8_t mask, ShellyReading& out);
bool parseShellyEmFull(const char* json, size_t len, uint8_t mask, ShellyReading& out);
bool parseShellyEmData(const char* json, size_t len, ShellyReading& out);  // ergänzt importWh/exportWh
// Shelly.GetStatus mit em1:N (und em1data:N). false, wenn kein em1-Kanal enthalten ist.
bool parseShellyEm1Full(const char* json, size_t len, uint8_t mask, ShellyReading& out);

struct DigestChallenge {
  char realm[64] = "";
  char nonce[96] = "";
  char opaque[64] = "";
  char algorithm[16] = "";
  bool qopAuth = false;
};
// Liest einen WWW-Authenticate-Header ("Digest realm=..., nonce=...")
bool parseDigestChallenge(const char* header, DigestChallenge& out);
// Baut den Authorization-Header (nur SHA-256, wie bei Shelly Gen2+).
// Liefert false, wenn der Algorithmus nicht unterstützt wird.
bool buildDigestAuthorization(const DigestChallenge& ch, const char* user, const char* pass, const char* method,
                              const char* uri, const char* cnonce, uint32_t nc, char* out, size_t cap);

// ----------------------------------------------------------- EcoFlow (App)
enum class ApiStatus : uint8_t { Ok, AuthRejected, Error, BadResponse };
struct AppLoginResult {
  ApiStatus status = ApiStatus::BadResponse;
  char token[1024] = "";
  char userId[32] = "";
  char code[12] = "";
};
// HTTP 200 vorausgesetzt. message != "success" mit Code -> AuthRejected.
void parseAppLogin(const char* json, size_t len, AppLoginResult& out);

struct MqttCredentials {
  char host[64] = "";
  uint16_t port = 0;
  char user[80] = "";
  char pass[80] = "";
  bool valid() const { return host[0] && port && user[0] && pass[0]; }
};
ApiStatus parseMqttCertification(const char* json, size_t len, MqttCredentials& out);

// --------------------------------------------------- EcoFlow (Open API)
// Signatur: HMAC-SHA256(secret, "<sortierte params>&accessKey=..&nonce=..&timestamp=..")
void openApiSign(const char* accessKey, const char* secretKey, const char* nonce, const char* timestamp,
                 const char* sortedParams, char outHex65[65]);
// /iot-open/sign/device/quota/all?sn=... -> Werte; Code 8513 -> AuthRejected
ApiStatus parseOpenApiQuota(const char* json, size_t len, EcoflowParseResult& out);
// /iot-open/sign/device/list -> online-Status der Seriennummer (-1 = nicht gefunden)
ApiStatus parseOpenApiDeviceList(const char* json, size_t len, const char* sn, int& online);

}  // namespace pv
