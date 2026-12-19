#include "config_store.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>

#include <cstring>

#include "logger.h"
#include "settings_json.h"

namespace store {

namespace {
constexpr const char* kNsCfg = "pvcfg";
constexpr const char* kNsKey = "pvkey";
constexpr const char* kNsData = "pvdata";
uint8_t g_key[32];
bool g_keyOk = false;

// Gerätespezifischer Schlüssel für die Geheimnisse (zufällig, einmalig erzeugt).
// Hinweis: Ohne Flash-Verschlüsselung liegt der Schlüssel ebenfalls im Flash;
// das schützt vor zufälligem Mitlesen (Sicherung, Protokoll, Speicherabzug-
// Auswertung mit Standardwerkzeugen), nicht vor gezieltem Auslesen des Chips.
void loadOrCreateKey() {
  Preferences p;
  p.begin(kNsKey, false);
  if (p.getBytesLength("k") == sizeof g_key && p.getBytes("k", g_key, sizeof g_key) == sizeof g_key) {
    g_keyOk = true;
  } else {
    esp_fill_random(g_key, sizeof g_key);
    g_keyOk = p.putBytes("k", g_key, sizeof g_key) == sizeof g_key;
  }
  p.end();
}

bool encrypt(const char* plain, uint8_t* out, size_t cap, size_t& outLen) {
  size_t n = strlen(plain);
  if (!g_keyOk || 12 + 16 + n > cap) return false;
  uint8_t* iv = out;
  uint8_t* tag = out + 12;
  uint8_t* ct = out + 28;
  esp_fill_random(iv, 12);
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  bool ok = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, g_key, 256) == 0 &&
            mbedtls_gcm_crypt_and_tag(&ctx, MBEDTLS_GCM_ENCRYPT, n, iv, 12, nullptr, 0,
                                      reinterpret_cast<const uint8_t*>(plain), ct, 16, tag) == 0;
  mbedtls_gcm_free(&ctx);
  outLen = 28 + n;
  return ok;
}

bool decrypt(const uint8_t* in, size_t len, char* out, size_t cap) {
  if (!g_keyOk || len < 28 || len - 28 >= cap) return false;
  size_t n = len - 28;
  mbedtls_gcm_context ctx;
  mbedtls_gcm_init(&ctx);
  bool ok = mbedtls_gcm_setkey(&ctx, MBEDTLS_CIPHER_ID_AES, g_key, 256) == 0 &&
            mbedtls_gcm_auth_decrypt(&ctx, n, in, 12, nullptr, 0, in + 12, 16, in + 28,
                                     reinterpret_cast<uint8_t*>(out)) == 0;
  mbedtls_gcm_free(&ctx);
  out[ok ? n : 0] = 0;
  return ok;
}

struct SecretRef {
  const char* key;
  size_t off;
  size_t cap;
};
#define SECRET(k, field) {k, offsetof(pv::Settings, field), sizeof(pv::Settings::field)}
const SecretRef kSecrets[] = {
    SECRET("s_wifi", wifiPass),   SECRET("s_webh", webPassHash), SECRET("s_webs", webSalt),
    SECRET("s_efmail", efEmail),  SECRET("s_efpw", efPassword),  SECRET("s_efak", efAccessKey),
    SECRET("s_efsk", efSecretKey), SECRET("s_shpw", shellyPass),
};
#undef SECRET

char* fieldPtr(pv::Settings& s, const SecretRef& r) { return reinterpret_cast<char*>(&s) + r.off; }
const char* fieldPtr(const pv::Settings& s, const SecretRef& r) { return reinterpret_cast<const char*>(&s) + r.off; }
}  // namespace

void begin() { loadOrCreateKey(); }

bool loadSettings(pv::Settings& s) {
  s = pv::Settings();
  Preferences p;
  if (!p.begin(kNsCfg, true)) return false;
  String json = p.getString("cfg", "");
  bool ok = false;
  if (json.length()) {
    JsonDocument doc;
    if (!deserializeJson(doc, json)) {
      pv::settingsFromJson(doc.as<JsonObjectConst>(), s, false);
      ok = true;
    } else {
      LOGE("store", "Einstellungen unlesbar - Werkseinstellungen");
    }
  }
  uint8_t buf[200];
  for (const auto& r : kSecrets) {
    size_t n = p.getBytesLength(r.key);
    if (n == 0 || n > sizeof buf) continue;
    p.getBytes(r.key, buf, n);
    if (!decrypt(buf, n, fieldPtr(s, r), r.cap)) LOGW("store", "Geheimnis %s nicht lesbar", r.key);
  }
  p.end();
  s.clampAll();
  return ok;
}

bool saveSettings(const pv::Settings& s) {
  JsonDocument doc;
  pv::settingsToJson(s, doc.to<JsonObject>());
  String json;
  serializeJson(doc, json);
  Preferences p;
  if (!p.begin(kNsCfg, false)) return false;
  bool ok = true;
  if (p.getString("cfg", "") != json) ok &= p.putString("cfg", json) == json.length();
  uint8_t buf[200];
  char cur[sizeof(pv::Settings::efPassword) + 64];
  for (const auto& r : kSecrets) {
    const char* val = fieldPtr(s, r);
    // nur schreiben, wenn sich der Inhalt geändert hat
    size_t n = p.getBytesLength(r.key);
    bool same = false;
    if (n > 0 && n <= sizeof buf) {
      p.getBytes(r.key, buf, n);
      same = decrypt(buf, n, cur, sizeof cur) && strcmp(cur, val) == 0;
    } else if (n == 0 && val[0] == 0) {
      same = true;
    }
    memset(cur, 0, sizeof cur);
    if (same) continue;
    if (val[0] == 0) {
      p.remove(r.key);
      continue;
    }
    size_t outLen = 0;
    if (encrypt(val, buf, sizeof buf, outLen)) ok &= p.putBytes(r.key, buf, outLen) == outLen;
    else ok = false;
  }
  p.end();
  if (!ok) LOGE("store", "Speichern fehlgeschlagen");
  return ok;
}

void factoryReset() {
  Preferences p;
  for (const char* ns : {kNsCfg, kNsData, kNsKey}) {
    if (p.begin(ns, false)) {
      p.clear();
      p.end();
    }
  }
}

bool loadClientId(char* out, size_t cap) {
  Preferences p;
  p.begin(kNsData, true);
  String id = p.getString("mqcid", "");
  p.end();
  if (!id.length() || id.length() >= cap) return false;
  strcpy(out, id.c_str());
  return true;
}

void saveClientId(const char* id) {
  Preferences p;
  p.begin(kNsData, false);
  if (p.getString("mqcid", "") != id) p.putString("mqcid", id);
  p.end();
}

bool loadToday(pv::DayTotals& t) {
  Preferences p;
  p.begin(kNsData, true);
  bool ok = p.getBytesLength("today") == sizeof t && p.getBytes("today", &t, sizeof t) == sizeof t;
  p.end();
  return ok;
}

void saveToday(const pv::DayTotals& t) {
  Preferences p;
  p.begin(kNsData, false);
  pv::DayTotals old;
  if (!(p.getBytes("today", &old, sizeof old) == sizeof old && memcmp(&old, &t, sizeof t) == 0))
    p.putBytes("today", &t, sizeof t);
  p.end();
}

bool loadHistory(pv::DayHistory& h) {
  Preferences p;
  p.begin(kNsData, true);
  bool ok = p.getBytesLength("hist") == sizeof h && p.getBytes("hist", &h, sizeof h) == sizeof h && h.version == 1;
  p.end();
  if (!ok) h = pv::DayHistory();
  return ok;
}

void saveHistory(const pv::DayHistory& h) {
  Preferences p;
  p.begin(kNsData, false);
  p.putBytes("hist", &h, sizeof h);
  p.end();
}

uint32_t incrementBootCount() {
  Preferences p;
  p.begin(kNsData, false);
  uint32_t n = p.getUInt("boots", 0) + 1;
  p.putUInt("boots", n);
  p.end();
  return n;
}

void saveLastError(const char* text) {
  Preferences p;
  p.begin(kNsData, false);
  if (p.getString("lasterr", "") != text) p.putString("lasterr", text);
  p.end();
}

bool loadLastError(char* out, size_t cap) {
  Preferences p;
  p.begin(kNsData, true);
  String s = p.getString("lasterr", "");
  p.end();
  strncpy(out, s.c_str(), cap - 1);
  out[cap - 1] = 0;
  return s.length() > 0;
}

}  // namespace store
