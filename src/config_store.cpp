#include "config_store.h"

#include <ArduinoJson.h>
#include <Preferences.h>
#include <esp_random.h>
#include <mbedtls/gcm.h>
#include <nvs.h>

#include <cstring>

#include "datalog.h"
#include "logger.h"
#include "settings_json.h"
#include "app_state.h"

namespace store {

namespace {
constexpr const char* kNsCfg = "pvcfg";
constexpr const char* kNsKey = "pvkey";
constexpr const char* kNsData = "pvdata";
constexpr const char* kNsHotspot = "pvap";  // bleibt bei Werkseinstellungen erhalten (QR-Zettel)
uint8_t g_key[32];
bool g_keyOk = false;
pv::WriteBudget g_budget(30, 200);  // automatische NVS-Schreibvorgänge: normal ca. 4 pro Stunde, ~100 pro Tag
bool budgetOk() {
  if (g_budget.allow(nowMs())) return true;
  static uint32_t warned = 0;
  if (warned++ % 100 == 0) LOGW("store", "Schreibbremse: zu viele Schreibvorgänge, übersprungen");
  return false;
}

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
  if (p.getString("mqcid", "") != id && budgetOk()) p.putString("mqcid", id);
  p.end();
}

bool loadToday(pv::DayTotals& t) {
  Preferences p;
  p.begin(kNsData, true);
  size_t n = p.getBytesLength("today");
  bool ok = false;
  t = pv::DayTotals();
  if (n == sizeof t) ok = p.getBytes("today", &t, sizeof t) == sizeof t;
  else if (n == pv::DayTotals::kV1Size) ok = p.getBytes("today", &t, n) == n;  // Fassung bis 0.9.3: Rest bleibt Standard
  p.end();
  return ok;
}

void saveToday(const pv::DayTotals& t) {
  Preferences p;
  p.begin(kNsData, false);
  pv::DayTotals old;
  if (!(p.getBytesLength("today") == sizeof old && p.getBytes("today", &old, sizeof old) == sizeof old &&
        memcmp(&old, &t, sizeof t) == 0) &&
      budgetOk())
    p.putBytes("today", &t, sizeof t);
  p.end();
}

bool loadHistory(pv::DayHistory& h) {
  Preferences p;
  p.begin(kNsData, true);
  size_t n = p.getBytesLength("hist");
  bool ok = false;
  if (n == sizeof h) {
    ok = p.getBytes("hist", &h, sizeof h) == sizeof h && h.version == pv::DayHistory::kVersion;
  } else if (n == 4 + pv::DayHistory::kDays * pv::DayTotals::kV1Size) {
    // Fassung bis 0.9.3 (24-Byte-Tage) übernehmen
    static uint8_t buf[4 + pv::DayHistory::kDays * pv::DayTotals::kV1Size];
    if (p.getBytes("hist", buf, n) == n) {
      h = pv::DayHistory();
      uint16_t cnt;
      memcpy(&cnt, buf + 2, 2);
      h.count = cnt > pv::DayHistory::kDays ? pv::DayHistory::kDays : cnt;
      for (int i = 0; i < pv::DayHistory::kDays; ++i) {
        h.days[i] = pv::DayTotals();
        memcpy(static_cast<void*>(&h.days[i]), buf + 4 + i * pv::DayTotals::kV1Size, pv::DayTotals::kV1Size);
      }
      ok = true;
      LOGI("store", "Verlauf (%u Tage) ins neue Format übernommen", static_cast<unsigned>(h.count));
    }
  }
  p.end();
  if (!ok) h = pv::DayHistory();
  return ok;
}

void clearToday() {
  Preferences p;
  p.begin(kNsData, false);
  p.remove("today");
  p.end();
}

void hotspotPassword(char out[9]) {
  Preferences p;
  p.begin(kNsHotspot, false);
  bool ok = p.isKey("pw") && p.getString("pw", out, 9) == 9 && strlen(out) == 8;
  if (!ok) {
    // gut lesbare Zeichen (keine 0/O/1/l/I)
    static const char chars[] = "abcdefghjkmnpqrstuvwxyz23456789";
    for (int i = 0; i < 8; ++i) out[i] = chars[esp_random() % (sizeof chars - 1)];
    out[8] = 0;
    p.putString("pw", out);
  }
  p.end();
}

void clearEnergy() {
  Preferences p;
  p.begin(kNsData, false);
  p.remove("today");  // Löschen ist kein Verschleiß-Problem (ein Eintrag wird ungültig markiert)
  p.remove("hist");
  p.end();
}

void saveHistory(const pv::DayHistory& h) {
  Preferences p;
  p.begin(kNsData, false);
  if (budgetOk()) p.putBytes("hist", &h, sizeof h);
  p.end();
}

bool loadLdrCal(pv::LdrCal& c) {
  Preferences p;
  p.begin(kNsData, true);
  bool ok = p.getBytesLength("ldr") == sizeof c && p.getBytes("ldr", &c, sizeof c) == sizeof c;
  p.end();
  // Unplausibles (NaN, fremde Werte) nie übernehmen
  ok = ok && c.rp >= 15000 && c.rp <= 150000 && c.top >= 0 && c.top <= 140000 && c.base > 0;
  if (!ok) c = pv::LdrCal();
  return ok;
}

void saveLdrCal(const pv::LdrCal& c) {
  Preferences p;
  p.begin(kNsData, false);
  if (budgetOk()) p.putBytes("ldr", &c, sizeof c);
  p.end();
}

uint32_t nextBootCount() {
  Preferences p;
  p.begin(kNsData, true);
  uint32_t n = p.getUInt("boots", 0) + 1;
  p.end();
  return n;
}

void saveBootCount(uint32_t n) {
  Preferences p;
  p.begin(kNsData, false);
  if (p.getUInt("boots", 0) < n) p.putUInt("boots", n);
  p.end();
}

void saveLastError(const char* text) {
  Preferences p;
  p.begin(kNsData, false);
  if (p.getString("lasterr", "") != text && budgetOk()) p.putString("lasterr", text);
  p.end();
}

void loadRemember(RememberEntry* out) {
  memset(out, 0, sizeof(RememberEntry) * kRememberMax);
  Preferences p;
  p.begin(kNsData, true);
  if (p.getBytesLength("remember") == sizeof(RememberEntry) * kRememberMax)
    p.getBytes("remember", out, sizeof(RememberEntry) * kRememberMax);
  p.end();
}

bool saveRemember(const RememberEntry* in) {
  if (!budgetOk()) return false;
  Preferences p;
  p.begin(kNsData, false);
  bool ok = p.putBytes("remember", in, sizeof(RememberEntry) * kRememberMax) == sizeof(RememberEntry) * kRememberMax;
  p.end();
  return ok;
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

uint32_t nvsWrites() { return g_budget.total(); }
uint32_t nvsWritesDenied() { return g_budget.denied(); }

bool nvsUsage(uint32_t& used, uint32_t& total) {
  nvs_stats_t st;
  if (nvs_get_stats(nullptr, &st) != ESP_OK) return false;
  used = st.used_entries;
  total = st.total_entries;
  return true;
}

}  // namespace store
