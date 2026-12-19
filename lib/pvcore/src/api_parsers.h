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
