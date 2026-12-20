#include "api_parsers.h"

#include <ArduinoJson.h>

#include <cctype>
#include <cstdlib>
#include <cstdio>
#include <cstring>

#include "sha256.h"

namespace pv {

namespace {
void copyStr(char* dst, size_t cap, const char* src) {
  if (!src) src = "";
  std::strncpy(dst, src, cap - 1);
  dst[cap - 1] = 0;
}
bool ieq(const char* a, const char* b) {
  while (*a && *b) {
    if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) return false;
    ++a;
    ++b;
  }
  return *a == *b;
}
// EcoFlow liefert "code" mal als Zahl, mal als Text
void codeOf(JsonVariantConst v, char* out, size_t cap) {
  if (v.is<const char*>()) copyStr(out, cap, v.as<const char*>());
  else if (v.is<long>()) std::snprintf(out, cap, "%ld", v.as<long>());
  else copyStr(out, cap, "");
}
}  // namespace

// ------------------------------------------------------------------ Shelly
bool parseShellyInfo(const char* json, size_t len, ShellyInfo& out) {
  out = ShellyInfo();
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  if (!doc.is<JsonObject>()) return false;
  if (doc["gen"].is<int>()) {
    out.gen = doc["gen"].as<int>();
    out.authEnabled = doc["auth_en"] | false;
    copyStr(out.model, sizeof out.model, doc["model"] | doc["app"] | "");
    copyStr(out.id, sizeof out.id, doc["id"] | "");
  } else if (doc["type"].is<const char*>()) {
    out.gen = 1;
    out.authEnabled = doc["auth"] | false;
    copyStr(out.model, sizeof out.model, doc["type"] | "");
    copyStr(out.id, sizeof out.id, doc["mac"] | "");
  } else {
    return false;
  }
  return out.gen > 0;
}

bool parseShellyGen1Status(const char* json, size_t len, float& w) {
  JsonDocument filter;
  filter["total_power"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  if (!doc["total_power"].is<float>()) return false;
  w = doc["total_power"].as<float>();
  return true;
}

bool parseShellyEmStatus(const char* json, size_t len, float& w) {
  JsonDocument filter;
  filter["total_act_power"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  if (!doc["total_act_power"].is<float>()) return false;
  w = doc["total_act_power"].as<float>();
  return true;
}

namespace {
void noteFrom(JsonVariantConst errs, ShellyReading& out) {
  if (!errs.is<JsonArrayConst>()) return;
  for (JsonVariantConst e : errs.as<JsonArrayConst>()) {
    const char* s = e | "";
    if (!s[0]) continue;
    if (!std::strcmp(s, "power_meter_failure")) out.meterFailure = true;
    if (!out.note[0]) copyStr(out.note, sizeof out.note, s);
  }
}
float num(JsonVariantConst v, float def = 0) { return v.is<float>() ? v.as<float>() : def; }
}  // namespace

bool parseShellyGen1Full(const char* json, size_t len, uint8_t mask, ShellyReading& out) {
  out = ShellyReading();
  JsonDocument filter;
  filter["total_power"] = true;
  JsonObject fe = filter["emeters"][0].to<JsonObject>();
  for (const char* k : {"power", "voltage", "current", "pf", "is_valid", "total", "total_returned"}) fe[k] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  JsonArrayConst em = doc["emeters"];
  bool hasTotal = doc["total_power"].is<float>();
  if (em.isNull() && !hasTotal) return false;
  bool allMasked = true, haveSum = false;
  float sum = 0;
  int i = 0;
  bool energy = true;
  for (JsonVariantConst e : em) {
    if (i >= 3) break;
    if (!e["power"].is<float>()) {
      ++i;
      continue;
    }
    out.w[i] = e["power"].as<float>();
    out.v[i] = num(e["voltage"]);
    out.a[i] = num(e["current"]);
    out.pf[i] = num(e["pf"]);
    bool valid = e["is_valid"] | true;  // fehlt das Feld, gilt der Wert
    out.ok[i] = valid;
    bool use = mask & (1u << i);
    if (use) {
      sum += out.w[i];
      haveSum = true;
      if (!valid) out.meterFailure = true;
      if (e["total"].is<double>() && e["total_returned"].is<double>()) {
        out.importWh += e["total"].as<double>();
        out.exportWh += e["total_returned"].as<double>();
      } else {
        energy = false;
      }
    }
    ++i;
  }
  out.n = i;
  for (int k = 0; k < out.n; ++k)
    if (!(mask & (1u << k))) allMasked = false;
  out.hasEnergy = haveSum && energy;
  if (out.meterFailure) copyStr(out.note, sizeof out.note, "is_valid=false");
  if (hasTotal && allMasked) out.totalW = doc["total_power"].as<float>();
  else if (haveSum) out.totalW = sum;
  else return false;
  return true;
}

bool parseShellyEmFull(const char* json, size_t len, uint8_t mask, ShellyReading& out) {
  out = ShellyReading();
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  if (!doc["total_act_power"].is<float>()) return false;
  static const char* const ph[3] = {"a_", "b_", "c_"};
  float sum = 0;
  bool all = true;
  out.n = 3;
  for (int i = 0; i < 3; ++i) {
    char k[24];
    std::snprintf(k, sizeof k, "%sact_power", ph[i]);
    bool has = doc[k].is<float>();
    out.w[i] = num(doc[k]);
    std::snprintf(k, sizeof k, "%svoltage", ph[i]);
    out.v[i] = num(doc[k]);
    std::snprintf(k, sizeof k, "%scurrent", ph[i]);
    out.a[i] = num(doc[k]);
    std::snprintf(k, sizeof k, "%spf", ph[i]);
    out.pf[i] = num(doc[k]);
    std::snprintf(k, sizeof k, "%sfreq", ph[i]);
    if (!out.freq) out.freq = num(doc[k]);
    std::snprintf(k, sizeof k, "%serrors", ph[i]);
    out.ok[i] = has && doc[k].isNull();
    if (!doc[k].isNull()) noteFrom(doc[k], out);
    if (mask & (1u << i)) sum += out.w[i];
    else all = false;
  }
  noteFrom(doc["errors"], out);
  out.totalW = all ? doc["total_act_power"].as<float>() : sum;
  return true;
}

bool parseShellyEmData(const char* json, size_t len, ShellyReading& out) {
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return false;
  if (!doc["total_act"].is<double>() || !doc["total_act_ret"].is<double>()) return false;
  out.importWh = doc["total_act"].as<double>();
  out.exportWh = doc["total_act_ret"].as<double>();
  out.hasEnergy = true;
  return true;
}

bool parseShellyEm1Full(const char* json, size_t len, uint8_t mask, ShellyReading& out) {
  out = ShellyReading();
  JsonDocument filter;
  for (int i = 0; i < 3; ++i) {
    char k[12];
    std::snprintf(k, sizeof k, "em1:%d", i);
    filter[k] = true;
    std::snprintf(k, sizeof k, "em1data:%d", i);
    filter[k] = true;
  }
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) return false;
  bool any = false, energy = true, haveSum = false;
  for (int i = 0; i < 3; ++i) {
    char k[12];
    std::snprintf(k, sizeof k, "em1:%d", i);
    JsonObjectConst c = doc[k];
    if (c.isNull() || !c["act_power"].is<float>()) continue;
    any = true;
    out.n = i + 1;
    out.w[i] = c["act_power"].as<float>();
    out.v[i] = num(c["voltage"]);
    out.a[i] = num(c["current"]);
    out.pf[i] = num(c["pf"]);
    if (!out.freq) out.freq = num(c["freq"]);
    out.ok[i] = c["errors"].isNull();
    noteFrom(c["errors"], out);
    if (!(mask & (1u << i))) continue;
    out.totalW += out.w[i];
    haveSum = true;
    std::snprintf(k, sizeof k, "em1data:%d", i);
    JsonObjectConst d = doc[k];
    if (d["total_act_energy"].is<double>() && d["total_act_ret_energy"].is<double>()) {
      out.importWh += d["total_act_energy"].as<double>();
      out.exportWh += d["total_act_ret_energy"].as<double>();
    } else {
      energy = false;
    }
  }
  out.hasEnergy = haveSum && energy;
  return any && haveSum;
}

bool parseDigestChallenge(const char* h, DigestChallenge& out) {
  out = DigestChallenge();
  while (*h == ' ') ++h;
  if (std::strncmp(h, "Digest", 6) != 0 && std::strncmp(h, "digest", 6) != 0) return false;
  h += 6;
  while (*h) {
    while (*h == ' ' || *h == ',') ++h;
    char key[16];
    size_t k = 0;
    while (*h && *h != '=' && *h != ',' && k < sizeof key - 1) key[k++] = *h++;
    key[k] = 0;
    if (*h != '=') {
      while (*h && *h != ',') ++h;
      continue;
    }
    ++h;
    char val[128];
    size_t v = 0;
    if (*h == '"') {
      ++h;
      while (*h && *h != '"' && v < sizeof val - 1) val[v++] = *h++;
      if (*h == '"') ++h;
    } else {
      while (*h && *h != ',' && *h != ' ' && v < sizeof val - 1) val[v++] = *h++;
    }
    val[v] = 0;
    if (ieq(key, "realm")) copyStr(out.realm, sizeof out.realm, val);
    else if (ieq(key, "nonce")) copyStr(out.nonce, sizeof out.nonce, val);
    else if (ieq(key, "opaque")) copyStr(out.opaque, sizeof out.opaque, val);
    else if (ieq(key, "algorithm")) copyStr(out.algorithm, sizeof out.algorithm, val);
    else if (ieq(key, "qop")) out.qopAuth = std::strstr(val, "auth") != nullptr;
  }
  return out.nonce[0] != 0;
}

bool buildDigestAuthorization(const DigestChallenge& ch, const char* user, const char* pass, const char* method,
                              const char* uri, const char* cnonce, uint32_t nc, char* out, size_t cap) {
  if (ch.algorithm[0] && !ieq(ch.algorithm, "SHA-256")) return false;
  uint8_t d[32];
  char ha1[65], ha2[65], resp[65];
  Sha256 s;
  s.update(user, std::strlen(user));
  s.update(":", 1);
  s.update(ch.realm, std::strlen(ch.realm));
  s.update(":", 1);
  s.update(pass, std::strlen(pass));
  s.finish(d);
  toHex(d, 32, ha1);
  s.update(method, std::strlen(method));
  s.update(":", 1);
  s.update(uri, std::strlen(uri));
  s.finish(d);
  toHex(d, 32, ha2);
  char ncs[9];
  std::snprintf(ncs, sizeof ncs, "%08x", static_cast<unsigned>(nc));
  s.update(ha1, 64);
  s.update(":", 1);
  s.update(ch.nonce, std::strlen(ch.nonce));
  s.update(":", 1);
  if (ch.qopAuth) {
    s.update(ncs, 8);
    s.update(":", 1);
    s.update(cnonce, std::strlen(cnonce));
    s.update(":auth:", 6);
  }
  s.update(ha2, 64);
  s.finish(d);
  toHex(d, 32, resp);
  std::memset(ha1, 0, sizeof ha1);
  int n;
  if (ch.qopAuth) {
    n = std::snprintf(out, cap,
                      "Digest username=\"%s\", realm=\"%s\", nonce=\"%s\", uri=\"%s\", algorithm=SHA-256, "
                      "response=\"%s\", qop=auth, nc=%s, cnonce=\"%s\"%s%s%s",
                      user, ch.realm, ch.nonce, uri, resp, ncs, cnonce, ch.opaque[0] ? ", opaque=\"" : "", ch.opaque,
                      ch.opaque[0] ? "\"" : "");
  } else {
    n = std::snprintf(out, cap,
                      "Digest username=\"%s\", realm=\"%s\", nonce=\"%s\", uri=\"%s\", algorithm=SHA-256, response=\"%s\"",
                      user, ch.realm, ch.nonce, uri, resp);
  }
  return n > 0 && static_cast<size_t>(n) < cap;
}

// ----------------------------------------------------------- EcoFlow (App)
void parseAppLogin(const char* json, size_t len, AppLoginResult& out) {
  out = AppLoginResult();
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return;  // BadResponse
  codeOf(doc["code"], out.code, sizeof out.code);
  const char* msg = doc["message"] | "";
  if (!ieq(msg, "success")) {
    // Ein Fehlercode von /auth/login heißt: Zugangsdaten abgelehnt (wie HA-Integrationen).
    // Ausnahme 8521: wird laut shuette42/ecoflow-energy-ha gelegentlich auch auf korrekte Anfragen
    // gesendet -> vorübergehender Fehler, zählt nicht als Ablehnung (keine 6-h-Sperre).
    if (std::strcmp(out.code, "8521") == 0) out.status = ApiStatus::Error;
    else out.status = out.code[0] ? ApiStatus::AuthRejected : ApiStatus::Error;
    return;
  }
  const char* token = doc["data"]["token"] | "";
  JsonVariantConst uid = doc["data"]["user"]["userId"];
  if (!token[0] || uid.isNull()) return;
  if (std::strlen(token) >= sizeof out.token) return;  // zu lang -> lieber Fehler als abgeschnitten
  copyStr(out.token, sizeof out.token, token);
  if (uid.is<const char*>()) copyStr(out.userId, sizeof out.userId, uid.as<const char*>());
  else std::snprintf(out.userId, sizeof out.userId, "%lld", uid.as<long long>());
  out.status = ApiStatus::Ok;
}

ApiStatus parseMqttCertification(const char* json, size_t len, MqttCredentials& out) {
  out = MqttCredentials();
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return ApiStatus::BadResponse;
  const char* msg = doc["message"] | "";
  if (!ieq(msg, "success")) {
    char code[12];
    codeOf(doc["code"], code, sizeof code);
    return std::strcmp(code, "8513") == 0 ? ApiStatus::AuthRejected : ApiStatus::Error;
  }
  JsonVariantConst d = doc["data"];
  copyStr(out.host, sizeof out.host, d["url"] | "");
  JsonVariantConst p = d["port"];
  out.port = p.is<const char*>() ? static_cast<uint16_t>(std::atoi(p.as<const char*>())) : p.as<uint16_t>();
  copyStr(out.user, sizeof out.user, d["certificateAccount"] | "");
  copyStr(out.pass, sizeof out.pass, d["certificatePassword"] | "");
  return out.valid() ? ApiStatus::Ok : ApiStatus::BadResponse;
}

// --------------------------------------------------- EcoFlow (Open API)
void openApiSign(const char* ak, const char* sk, const char* nonce, const char* ts, const char* params, char out[65]) {
  char msg[512];
  int n;
  if (params && params[0]) n = std::snprintf(msg, sizeof msg, "%s&accessKey=%s&nonce=%s&timestamp=%s", params, ak, nonce, ts);
  else n = std::snprintf(msg, sizeof msg, "accessKey=%s&nonce=%s&timestamp=%s", ak, nonce, ts);
  if (n < 0 || static_cast<size_t>(n) >= sizeof msg) {
    out[0] = 0;
    return;
  }
  uint8_t mac[32];
  hmacSha256(reinterpret_cast<const uint8_t*>(sk), std::strlen(sk), msg, static_cast<size_t>(n), mac);
  toHex(mac, 32, out);
}

namespace {
struct NameMap {
  const char* name;
  Field field;
};
const NameMap kOpenApiNames[] = {
    {"cmsBattSoc", Field::EfCmsBattSoc},   {"soc", Field::EfBmsBattSoc},
    {"bmsBattSoc", Field::EfBmsBattSoc},   {"powGetBpCms", Field::EfBattPower},
    {"cmsChgDsgState", Field::EfChgDsgState}, {"powGetPvSum", Field::EfPvSum},
    {"powGetPv", Field::EfPv1},            {"powGetPv2", Field::EfPv2},
    {"powGetPv3", Field::EfPv3},           {"powGetPv4", Field::EfPv4},
    {"powGetSysGrid", Field::EfSysGrid},   {"powGetSysLoad", Field::EfSysLoad},
    {"gridConnectionPower", Field::EfGridConn}, {"sysGridConnectionPower", Field::EfSysGridConn},
    {"powGetSchuko1", Field::EfSchuko1},   {"powGetSchuko2", Field::EfSchuko2},
    {"gridSysDeviceCnt", Field::EfDeviceCount}, {"moduleWifiRssi", Field::EfWifiRssi},
};
}  // namespace

ApiStatus parseOpenApiQuota(const char* json, size_t len, EcoflowParseResult& out) {
  out = EcoflowParseResult();
  JsonDocument filter;
  filter["code"] = true;
  filter["message"] = true;
  for (const auto& m : kOpenApiNames) filter["data"][m.name] = true;
  filter["data"]["distributedDeviceStatus"] = true;
  JsonDocument doc;
  if (deserializeJson(doc, json, len, DeserializationOption::Filter(filter))) {
    out.malformed = true;
    return ApiStatus::BadResponse;
  }
  char code[12];
  codeOf(doc["code"], code, sizeof code);
  const char* msg = doc["message"] | "";
  if (!ieq(msg, "success") || (code[0] && std::strcmp(code, "0") != 0)) {
    return std::strcmp(code, "8513") == 0 ? ApiStatus::AuthRejected : ApiStatus::Error;
  }
  JsonObjectConst d = doc["data"];
  if (d.isNull()) {
    out.malformed = true;
    return ApiStatus::BadResponse;
  }
  out.frames = 1;
  out.knownFrames = 1;
  for (const auto& m : kOpenApiNames) {
    JsonVariantConst v = d[m.name];
    if (v.is<float>()) out.add(m.field, v.as<float>());
  }
  JsonVariantConst ms = d["distributedDeviceStatus"];
  if (ms.is<const char*>()) {
    const char* s = ms.as<const char*>();
    out.add(Field::EfMasterState, ieq(s, "MASTER") ? 1.0f : (ieq(s, "SLAVE") ? 2.0f : 0.0f));
  } else if (ms.is<int>()) {
    out.add(Field::EfMasterState, static_cast<float>(ms.as<int>()));
  }
  return ApiStatus::Ok;
}

ApiStatus parseOpenApiDeviceList(const char* json, size_t len, const char* sn, int& online) {
  online = -1;
  JsonDocument doc;
  if (deserializeJson(doc, json, len)) return ApiStatus::BadResponse;
  char code[12];
  codeOf(doc["code"], code, sizeof code);
  const char* msg = doc["message"] | "";
  if (!ieq(msg, "success") || (code[0] && std::strcmp(code, "0") != 0))
    return std::strcmp(code, "8513") == 0 ? ApiStatus::AuthRejected : ApiStatus::Error;
  for (JsonVariantConst dev : doc["data"].as<JsonArrayConst>()) {
    const char* s = dev["sn"] | "";
    if (std::strcmp(s, sn) == 0) {
      online = dev["online"] | 0;
      return ApiStatus::Ok;
    }
  }
  return ApiStatus::Ok;
}

}  // namespace pv
