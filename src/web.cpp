// Webinterface: eine Seite (deutsch, fürs Handy), JSON-Schnittstelle dahinter.
// Sicherheit: Passwort (PBKDF2), Sitzungs-Cookie (HttpOnly, SameSite=Strict),
// POST nur mit Kopfzeile "X-PV: 1" (kein Cross-Site-Request möglich),
// Geheimnisse werden nie ausgeliefert, nur neu gesetzt.
#include "web.h"

#include <ArduinoJson.h>
#include <Update.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_random.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>

#include <vector>

#include "app_state.h"
#include "config_store.h"
#include "datalog_store.h"
#include "generated/web_index.h"
#include "logger.h"
#include "net.h"
#include "settings_json.h"
#include "sha256.h"
#include "shelly_client.h"
#include "system.h"
#include "version.h"

namespace {

WebServer server(80);

// ------------------------------------------------------------- Sitzungen
struct Session {
  char token[33] = "";
  uint64_t expiresMs = 0;
};
Session sessions[4];
uint8_t loginFails = 0;
uint64_t loginLockUntil = 0;
bool uploadAuthorized = false, uploadFailed = false;
char uploadError[64] = "";

void randomHex(char* out, size_t bytes) {
  uint8_t b[32];
  esp_fill_random(b, bytes);
  pv::toHex(b, bytes, out);
}

bool tokenFromCookie(char* out, size_t cap) {
  String c = server.header("Cookie");
  int i = c.indexOf("pvs=");
  if (i < 0) return false;
  String t = c.substring(i + 4, i + 4 + 32);
  if (t.length() != 32) return false;
  strncpy(out, t.c_str(), cap - 1);
  out[cap - 1] = 0;
  return true;
}

bool noPasswordYet() {
  StateLock l;
  return !g.cfg.hasWebPassword();
}

// Ohne gesetztes Webpasswort ist der Zugang nur im Einrichtungsmodus offen
bool isAuthed() {
  {
    StateLock l;
    if (!g.cfg.hasWebPassword()) return g.setupMode || g.apActive || g.safeMode;
  }
  char t[40];
  if (!tokenFromCookie(t, sizeof t)) return false;
  uint64_t now = nowMs();
  for (auto& s : sessions) {
    if (s.token[0] && now < s.expiresMs && strcmp(s.token, t) == 0) {
      s.expiresMs = now + 12ULL * 3600 * 1000;  // gleitend 12 h
      return true;
    }
  }
  return false;
}

bool csrfOk() { return server.header("X-PV") == "1"; }

void sendJson(int code, JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", out);
}

void sendMsg(int code, const char* msg) {
  JsonDocument d;
  d["ok"] = code == 200;
  d["message"] = msg;
  sendJson(code, d);
}

bool guard(bool post) {
  if (post && !csrfOk()) {
    sendMsg(403, "Anfrage abgelehnt");
    return false;
  }
  if (!isAuthed()) {
    sendMsg(401, "Bitte anmelden");
    return false;
  }
  return true;
}

bool parseBody(JsonDocument& doc) {
  if (!server.hasArg("plain")) return false;
  return !deserializeJson(doc, server.arg("plain"));
}

}  // namespace

void webHashPassword(const char* pass, const char* salt, char out[65]) {
  uint8_t key[32];
  mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, reinterpret_cast<const unsigned char*>(pass), strlen(pass),
                                reinterpret_cast<const unsigned char*>(salt), strlen(salt), 10000, sizeof key, key);
  pv::toHex(key, sizeof key, out);
  memset(key, 0, sizeof key);
}

namespace {

bool constTimeEq(const char* a, const char* b) {
  size_t n = strlen(a);
  if (n != strlen(b)) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < n; ++i) d |= a[i] ^ b[i];
  return d == 0;
}

// ------------------------------------------------------------- Handler
void handleIndex() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("X-Frame-Options", "DENY");
  server.sendHeader("Content-Security-Policy",
                    "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; img-src 'self' data:");
  server.send_P(200, "text/html; charset=utf-8", reinterpret_cast<const char*>(kWebIndexGz), sizeof kWebIndexGz);
}

void handleSession() {
  JsonDocument d;
  d["auth"] = isAuthed();
  d["needPassword"] = noPasswordYet();
  StateLock l;
  d["setup"] = !g.cfg.wifiSsid[0];
  d["apActive"] = g.apActive;
  d["version"] = PV_FW_VERSION;
  d["safeMode"] = g.safeMode;
  sendJson(200, d);
}

void handleLogin() {
  if (!csrfOk()) return sendMsg(403, "Anfrage abgelehnt");
  uint64_t now = nowMs();
  if (now < loginLockUntil) return sendMsg(429, "Zu viele Versuche. Bitte eine Minute warten.");
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  const char* pass = in["password"] | "";
  char hash[65], stored[65], salt[33];
  {
    StateLock l;
    strcpy(stored, g.cfg.webPassHash);
    strcpy(salt, g.cfg.webSalt);
  }
  if (!stored[0]) return sendMsg(400, "Noch kein Passwort vergeben");
  webHashPassword(pass, salt, hash);
  if (!constTimeEq(hash, stored)) {
    if (++loginFails >= 5) {
      loginLockUntil = now + 60000;
      loginFails = 0;
      LOGW("web", "5 falsche Anmeldungen - 1 min Sperre");
    }
    return sendMsg(401, "Passwort falsch");
  }
  loginFails = 0;
  Session* slot = &sessions[0];
  for (auto& s : sessions)
    if (s.expiresMs < slot->expiresMs) slot = &s;  // älteste ersetzen
  randomHex(slot->token, 16);
  slot->expiresMs = now + 12ULL * 3600 * 1000;
  server.sendHeader("Set-Cookie", String("pvs=") + slot->token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=43200");
  sendMsg(200, "Angemeldet");
}

void handleLogout() {
  char t[40];
  if (tokenFromCookie(t, sizeof t))
    for (auto& s : sessions)
      if (strcmp(s.token, t) == 0) s = Session();
  server.sendHeader("Set-Cookie", "pvs=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  sendMsg(200, "Abgemeldet");
}

void handleSetPassword() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  const char* np = in["new"] | "";
  if (strlen(np) < 8 || strlen(np) > 64) return sendMsg(400, "Passwort: 8 bis 64 Zeichen");
  pv::Settings s;
  {
    StateLock l;
    s = g.cfg;
  }
  if (s.hasWebPassword()) {  // Änderung nur mit altem Passwort
    char h[65];
    webHashPassword(in["old"] | "", s.webSalt, h);
    if (!constTimeEq(h, s.webPassHash)) return sendMsg(401, "Bisheriges Passwort falsch");
  }
  randomHex(s.webSalt, 16);
  webHashPassword(np, s.webSalt, s.webPassHash);
  commitSettings(s, false, false);
  for (auto& x : sessions) x = Session();  // alle abmelden
  LOGI("web", "Webpasswort gesetzt");
  sendMsg(200, "Passwort gespeichert. Bitte neu anmelden.");
}

const char* originText(pv::Origin o) {
  switch (o) {
    case pv::Origin::Shelly: return "Shelly";
    case pv::Origin::Ecoflow: return "EcoFlow";
    case pv::Origin::Calculated: return "berechnet";
    default: return "";
  }
}

void qty(JsonObject o, const char* k, const pv::Quantity& q) {
  JsonObject x = o[k].to<JsonObject>();
  x["w"] = roundf(q.w * 10) / 10;
  x["fresh"] = static_cast<int>(q.fresh);
  x["origin"] = originText(q.origin);
  if (q.lastEpoch) x["last"] = static_cast<long long>(q.lastEpoch);
}

void srcJson(JsonObject o, const SourceStatus& s, uint64_t now) {
  o["state"] = srcStateText(s.state);
  o["detail"] = s.detail;
  o["ageS"] = s.lastDataMs ? static_cast<long>((now - s.lastDataMs) / 1000) : -1;
  o["messages"] = s.messages;
  o["bad"] = s.badMessages;
  o["reconnects"] = s.reconnects;
  o["logins"] = s.logins;
  o["http"] = s.lastHttp;
}

void handleStatus() {
  if (!guard(false)) return;
  JsonDocument d;
  uint64_t now = nowMs();
  StateLock l;
  JsonObject v = d["values"].to<JsonObject>();
  const pv::Model& m = g.model;
  qty(v, "sun", m.sun);
  qty(v, "house", m.house);
  qty(v, "grid", m.grid);
  qty(v, "stream", m.stream);
  qty(v, "battery", m.battPower);
  qty(v, "soc", m.soc);
  qty(v, "schuko", m.schuko);
  JsonArray pvs = v["pv"].to<JsonArray>();
  for (auto& p : m.pv) pvs.add(p.shown() ? roundf(p.w) : -1);
  v["battDir"] = static_cast<int>(m.battDir);
  JsonObject cmp = d["compare"].to<JsonObject>();
  if (m.efHouseValid) cmp["houseEcoflow"] = roundf(m.efHouseRaw);
  if (m.calcHouseValid) cmp["houseCalculated"] = roundf(m.calcHouseRaw);
  const auto& sg = g.ds.get(pv::Field::ShellyGrid);
  const auto& eg = g.ds.get(pv::Field::EfSysGrid);
  if (sg.has) cmp["gridShelly"] = roundf(sg.value);
  if (eg.has) cmp["gridEcoflow"] = roundf(eg.value);
  cmp["efSlave"] = m.efSlave;
  JsonObject t = d["today"].to<JsonObject>();
  t["date"] = g.today.date;
  t["sunWh"] = roundf(g.today.sunWh);
  t["houseWh"] = roundf(g.today.houseWh);
  t["importWh"] = roundf(g.today.importWh);
  t["exportWh"] = roundf(g.today.exportWh);
  t["battInWh"] = roundf(g.today.battInWh);
  t["battOutWh"] = roundf(g.today.battOutWh);
  t["gap"] = g.today.hasGap();
  d["tip"] = g.tipActive;
  srcJson(d["ecoflow"].to<JsonObject>(), g.ef, now);
  srcJson(d["shelly"].to<JsonObject>(), g.shelly, now);
  d["shelly"]["model"] = g.shellyModel;
  d["shelly"]["gen"] = g.shellyGen;
  JsonObject w = d["wifi"].to<JsonObject>();
  w["connected"] = g.staConnected;
  w["ssid"] = g.cfg.wifiSsid;
  w["ip"] = g.ip;
  w["rssi"] = g.rssi;
  w["rssiAvg"] = lroundf(g.rssiAvg);
  w["txQdBm"] = static_cast<int>(WiFi.getTxPower());
  w["ap"] = g.apActive;
  w["apSsid"] = g.apSsid;
  JsonArray errs = d["errors"].to<JsonArray>();
  for (int e = 1; e < pv::E_COUNT; ++e)
    if (g.errorMask & (1u << e)) {
      JsonObject eo = errs.add<JsonObject>();
      char code[6];
      snprintf(code, sizeof code, "E%02d", e);
      eo["code"] = code;
      eo["text"] = pv::errorShortText(static_cast<pv::ErrorCode>(e));
    }
  JsonObject s = d["system"].to<JsonObject>();
  s["version"] = PV_FW_VERSION;
  s["uptimeS"] = static_cast<long long>(now / 1000);
  s["time"] = static_cast<long long>(wallClock());
  s["timeValid"] = g.timeValid;
  s["freeHeap"] = ESP.getFreeHeap();
  s["minFreeHeap"] = g.minFreeHeap;
  s["maxBlock"] = ESP.getMaxAllocHeap();
  s["resetReason"] = resetReasonText(g.resetReason);
  s["boots"] = g.bootCount;
  s["safeMode"] = g.safeMode;
  s["partition"] = runningPartitionLabel();
  s["validated"] = firmwareValidated();
  s["lux"] = g.lux < 0 ? -1 : roundf(g.lux * 10) / 10;
  s["ldrMv"] = roundf(g.ldrMv);
  s["ledPct"] = g.ledPct;
  s["ledLit"] = g.ledLit;
  s["ledCond"] = g.ledCond;
  s["ledStates"] = g.ledStates;
  s["dlog"] = dlog::statusText();
  JsonObject lc = d["lcd"].to<JsonObject>();
  lc["rom"] = g.lcdRom;
  lc["on"] = g.displayOn && g.pwmPct > 0;
  lc["pct"] = g.pwmPct;
  JsonArray rows = lc["rows"].to<JsonArray>();
  for (int r = 0; r < 4; ++r) {
    JsonArray a = rows.add<JsonArray>();
    for (int x = 0; x < 20; ++x) a.add(g.lcdCells[r][x]);
  }
  JsonArray gl = lc["glyphs"].to<JsonArray>();
  for (int i = 0; i < g.lcdGlyphCount && i < 8; ++i) {
    JsonArray a = gl.add<JsonArray>();
    for (int k = 0; k < 8; ++k) a.add(g.lcdGlyphs[i][k]);
  }
  s["ldrFault"] = g.ldrFault;
  s["backlight"] = g.pwmPct;
  s["displayOn"] = g.displayOn;
  s["demo"] = g.cfg.demo;
  char lastErr[96];
  if (store::loadLastError(lastErr, sizeof lastErr)) s["lastError"] = lastErr;
  sendJson(200, d);
}

void handleGetConfig() {
  if (!guard(false)) return;
  JsonDocument d;
  StateLock l;
  pv::settingsToJson(g.cfg, d.to<JsonObject>());
  sendJson(200, d);
}

void handlePostConfig() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  pv::Settings s;
  {
    StateLock l;
    s = g.cfg;
  }
  char oldSsid[33], oldPass[65];
  strcpy(oldSsid, s.wifiSsid);
  strcpy(oldPass, s.wifiPass);
  bool cred = pv::settingsFromJson(in.as<JsonObjectConst>(), s, true);
  if (s.efMode != pv::EcoflowMode::Off && cred && !s.consentGiven && s.efMode == pv::EcoflowMode::AppLogin)
    return sendMsg(400, "Bitte die Zustimmung zur Speicherung des EcoFlow-Passworts bestätigen");
  bool wifiChanged = strcmp(oldSsid, s.wifiSsid) != 0 || strcmp(oldPass, s.wifiPass) != 0;
  memset(oldPass, 0, sizeof oldPass);
  commitSettings(s, cred, wifiChanged);
  sendMsg(200, "Gespeichert");
}

void handleScan() {
  if (!guard(false)) return;
  String out;
  netScanJson(out);
  server.send(200, "application/json", out);
}

void handleEcoflowTest() {
  if (!guard(true)) return;
  {
    StateLock l;
    g.reqEfReconnect = true;
  }
  sendMsg(200, "Verbindung wird aufgebaut - Werte erscheinen gleich in der Übersicht");
}

void handleShellyDiscover() {
  if (!guard(false)) return;
  String out;
  shellyDiscover(out);
  server.send(200, "application/json", out);
}

void handleShellyTest() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  char pass[64];
  const char* p = in["password"] | "";
  if (!p[0]) {  // leer = gespeichertes Passwort benutzen
    StateLock l;
    strcpy(pass, g.cfg.shellyPass);
  } else {
    strncpy(pass, p, sizeof pass - 1);
    pass[sizeof pass - 1] = 0;
  }
  ShellyTestResult r = shellyTest(in["host"] | "", in["user"] | "admin", pass);
  memset(pass, 0, sizeof pass);
  JsonDocument d;
  d["ok"] = r.ok;
  d["gen"] = r.gen;
  d["model"] = r.model;
  d["authNeeded"] = r.authNeeded;
  d["totalW"] = r.totalW;
  d["message"] = r.message;
  sendJson(200, d);
}

void logLine(const char* line, void*) {
  server.sendContent(line);
  server.sendContent("\n");
}

void handleLog() {
  if (!guard(false)) return;
  server.sendHeader("Content-Disposition", "attachment; filename=\"pv-monitor-protokoll.txt\"");
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain; charset=utf-8", "");
  char head[256];
  {
    StateLock l;
    snprintf(head, sizeof head,
             "PV Monitor %s | Laufzeit %llus | Neustartgrund %s | Starts %u | WLAN %d dBm | EcoFlow %s (%s) | Shelly %s\n"
             "(Protokoll enthält keine Passwörter, Schlüssel oder E-Mail-Adressen)\n\n",
             PV_FW_VERSION, static_cast<unsigned long long>(nowMs() / 1000), resetReasonText(g.resetReason),
             static_cast<unsigned>(g.bootCount), g.rssi, srcStateText(g.ef.state), g.ef.detail,
             srcStateText(g.shelly.state));
  }
  server.sendContent(head);
  logDump(logLine, nullptr);
  server.sendContent("");
}

void handleBackup() {
  if (!guard(false)) return;
  JsonDocument d;
  {
    StateLock l;
    pv::settingsToJson(g.cfg, d["settings"].to<JsonObject>());
  }
  d["type"] = "pv-monitor-backup";
  d["firmware"] = PV_FW_VERSION;
  d["note"] = "Ohne Passwörter, Schlüssel und E-Mail. Diese nach dem Wiederherstellen neu eingeben.";
  server.sendHeader("Content-Disposition", "attachment; filename=\"pv-monitor-sicherung.json\"");
  sendJson(200, d);
}

void handleRestore() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in) || strcmp(in["type"] | "", "pv-monitor-backup") != 0)
    return sendMsg(400, "Das ist keine Sicherungsdatei des PV Monitors");
  pv::Settings s;
  {
    StateLock l;
    s = g.cfg;
  }
  char ssid[33];
  strcpy(ssid, s.wifiSsid);
  pv::settingsFromJson(in["settings"].as<JsonObjectConst>(), s, false);
  strcpy(s.wifiSsid, ssid);  // WLAN nie aus einer Sicherung ändern (Aussperren vermeiden)
  commitSettings(s, true, false);
  sendMsg(200, "Einstellungen wiederhergestellt");
}

void handleHistory() {
  if (!guard(false)) return;
  JsonDocument d;
  StateLock l;
  JsonArray days = d["days"].to<JsonArray>();
  for (int i = 0; i < g.history.count; ++i) {
    const auto& x = g.history.days[i];
    JsonObject o = days.add<JsonObject>();
    o["date"] = x.date;
    o["sunWh"] = roundf(x.sunWh);
    o["houseWh"] = roundf(x.houseWh);
    o["importWh"] = roundf(x.importWh);
    o["exportWh"] = roundf(x.exportWh);
    o["gap"] = x.hasGap();
  }
  for (int n : {7, 30}) {
    pv::DayTotals s = g.history.sum(n);
    JsonObject o = d[n == 7 ? "sum7" : "sum30"].to<JsonObject>();
    o["sunWh"] = roundf(s.sunWh);
    o["houseWh"] = roundf(s.houseWh);
    o["importWh"] = roundf(s.importWh);
    o["exportWh"] = roundf(s.exportWh);
    o["complete"] = !s.hasGap();
  }
  sendJson(200, d);
}

void handleHistoryCsv() {
  if (!guard(false)) return;
  String out = "Datum;Sonne kWh;Verbrauch kWh;Bezug kWh;Einspeisung kWh;Datenlücke\n";
  StateLock l;
  for (int i = g.history.count - 1; i >= 0; --i) {
    const auto& x = g.history.days[i];
    char line[96];
    snprintf(line, sizeof line, "%04u-%02u-%02u;%.2f;%.2f;%.2f;%.2f;%s\n", static_cast<unsigned>(x.date / 10000),
             static_cast<unsigned>(x.date / 100 % 100), static_cast<unsigned>(x.date % 100), x.sunWh / 1000,
             x.houseWh / 1000, x.importWh / 1000, x.exportWh / 1000, x.hasGap() ? "ja" : "nein");
    for (char* p = line; *p; ++p)
      if (*p == '.') *p = ',';  // deutsches Excel
    out += line;
  }
  server.sendHeader("Content-Disposition", "attachment; filename=\"pv-monitor-tageswerte.csv\"");
  server.send(200, "text/csv; charset=utf-8", out);
}

// ------------------------------------------------------------ Datenarchiv
// Große Antworten werden stückweise gesendet (kein großer JSON-Baum im Speicher).
namespace {
void beginChunked(const char* type, const char* file = nullptr) {
  if (file) {
    char cd[96];
    snprintf(cd, sizeof cd, "attachment; filename=\"%s\"", file);
    server.sendHeader("Content-Disposition", cd);
  }
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, type, "");
}
void endChunked() { server.sendContent(""); }

// Zeile mit Komma statt Punkt (deutsches Excel)
void sendCsvLine(char* line) {
  for (char* p = line; *p; ++p)
    if (*p == '.') *p = ',';
  server.sendContent(line);
}

uint32_t argU(const char* name, uint32_t def) {
  if (!server.hasArg(name)) return def;
  return strtoul(server.arg(name).c_str(), nullptr, 10);
}

void dayJson(const pv::DayTotals& x, char* b, size_t cap) {
  snprintf(b, cap,
           "{\"date\":%lu,\"sunWh\":%.0f,\"houseWh\":%.0f,\"importWh\":%.0f,\"exportWh\":%.0f,\"battInWh\":%.0f,"
           "\"battOutWh\":%.0f,\"peakSunW\":%u,\"peakHouseW\":%u,\"peakImportW\":%u,\"peakExportW\":%u,\"socMin\":%d,"
           "\"socMax\":%d,\"gapMin\":%u,\"gap\":%s}",
           static_cast<unsigned long>(x.date), x.sunWh, x.houseWh, x.importWh, x.exportWh, x.battInWh, x.battOutWh,
           x.peakSunW, x.peakHouseW, x.peakImportW, x.peakExportW, x.socMin == 255 ? -1 : x.socMin,
           x.socMax == 0 && x.socMin == 255 ? -1 : x.socMax, x.gapMin, x.hasGap() ? "true" : "false");
}

void periodJson(const pv::PeriodTotals& x, char* b, size_t cap) {
  snprintf(b, cap,
           "{\"key\":%lu,\"sunWh\":%.0f,\"houseWh\":%.0f,\"importWh\":%.0f,\"exportWh\":%.0f,\"battInWh\":%.0f,"
           "\"battOutWh\":%.0f,\"days\":%u,\"gapDays\":%u,\"peakSunW\":%u,\"peakHouseW\":%u,\"autarky\":%d}",
           static_cast<unsigned long>(x.key), x.sunWh, x.houseWh, x.importWh, x.exportWh, x.battInWh, x.battOutWh,
           x.days, x.gapDays, x.peakSunW, x.peakHouseW, pv::autarkyPct(x.houseWh, x.importWh));
}

// Monate: abgeschlossene aus /m.bin, noch offene aus den Tageswerten, heute aus dem Arbeitsspeicher
void collectMonths(std::vector<pv::PeriodTotals>& out) {
  dlog::readMonths([&](const pv::PeriodTotals& m) { out.push_back(m); });
  uint32_t lastClosed = out.empty() ? 0 : out.back().key;
  pv::DayTotals today;
  {
    StateLock l;
    today = g.today;
  }
  uint16_t yNow = today.date ? today.date / 10000 : 0;
  auto add = [&](const pv::DayTotals& d) {
    uint32_t key = d.date / 100;
    if (key <= lastClosed) return;
    if (out.empty() || out.back().key != key) {
      pv::PeriodTotals p;
      p.key = key;
      out.push_back(p);
    }
    pv::addDay(out.back(), d);
  };
  if (yNow) {
    dlog::readDays(yNow - 1, add);
    dlog::readDays(yNow, add);
    if (today.date) add(today);
  }
}
}  // namespace

void handleLogInfo() {
  if (!guard(false)) return;
  dlog::Info i = dlog::info();
  JsonDocument d;
  d["available"] = dlog::available();
  d["status"] = dlog::statusText();
  d["totalBytes"] = i.totalBytes;
  d["usedBytes"] = i.usedBytes;
  d["curves"] = i.curves;
  d["years"] = i.years;
  d["months"] = i.months;
  d["oldestDay"] = i.oldestDay;
  d["fsWrites"] = i.writes;
  d["fsDenied"] = i.writesDenied;
  d["nvsWrites"] = store::nvsWrites();
  d["nvsDenied"] = store::nvsWritesDenied();
  d["uptimeS"] = static_cast<uint32_t>(nowMs() / 1000);
  sendJson(200, d);
}

void handleLogCurves() {
  if (!guard(false)) return;
  beginChunked("application/json");
  server.sendContent("[");
  bool first = true;
  uint32_t today;
  {
    StateLock l;
    today = g.curveDate;
  }
  bool hadToday = false;
  dlog::listCurves([&](uint32_t dt) {
    char b[16];
    snprintf(b, sizeof b, "%s%lu", first ? "" : ",", static_cast<unsigned long>(dt));
    server.sendContent(b);
    first = false;
    hadToday |= dt == today;
  });
  if (today && !hadToday) {
    char b[16];
    snprintf(b, sizeof b, "%s%lu", first ? "" : ",", static_cast<unsigned long>(today));
    server.sendContent(b);
  }
  server.sendContent("]");
  endChunked();
}

void handleLogCurve() {
  if (!guard(false)) return;
  static pv::CurveSample buf[pv::kCurveSlots];
  uint32_t date = argU("d", 0);
  int n = 0;
  {
    StateLock l;
    if (!date) date = g.curveDate;
    if (date && date == g.curveDate) {
      memcpy(buf, g.curveToday, sizeof buf);
      n = g.curveLast + 1;
    }
  }
  if (!n && date) n = dlog::loadCurve(date, buf);
  bool csv = server.hasArg("csv");
  if (csv) {
    char fn[40];
    snprintf(fn, sizeof fn, "pv-monitor-kurve-%lu.csv", static_cast<unsigned long>(date));
    beginChunked("text/csv; charset=utf-8", fn);
    server.sendContent("Uhrzeit;Sonne W;Haus W;Netz W (+Bezug);Akku W (+lädt);Akkustand %\n");
  } else {
    beginChunked("application/json");
    char h[64];
    snprintf(h, sizeof h, "{\"date\":%lu,\"slotMin\":%d,\"s\":[", static_cast<unsigned long>(date), pv::kCurveSlotMin);
    server.sendContent(h);
  }
  String chunk;
  for (int i = 0; i < n; ++i) {
    const auto& c = buf[i];
    char b[64];
    if (csv) {
      if (c.missing()) continue;
      snprintf(b, sizeof b, "%02d:%02d;%d;%d;%d;%d;%s\n", i * 5 / 60, i * 5 % 60, c.sunW, c.houseW, c.gridW, c.battW,
               c.soc == 255 ? "" : String(c.soc).c_str());
    } else if (c.missing()) {
      snprintf(b, sizeof b, "%snull", i ? "," : "");
    } else {
      snprintf(b, sizeof b, "%s[%d,%d,%d,%d,%d]", i ? "," : "", c.sunW, c.houseW, c.gridW, c.battW,
               c.soc == 255 ? -1 : c.soc);
    }
    chunk += b;
    if (chunk.length() > 1200) {
      server.sendContent(chunk);
      chunk = "";
    }
  }
  if (chunk.length()) server.sendContent(chunk);
  if (!csv) server.sendContent("]}");
  endChunked();
}

void handleLogDays() {
  if (!guard(false)) return;
  uint16_t year;
  {
    StateLock l;
    year = g.today.date ? g.today.date / 10000 : 0;
  }
  year = static_cast<uint16_t>(argU("y", year));
  bool csv = server.hasArg("csv");
  if (csv) {
    char fn[40];
    snprintf(fn, sizeof fn, "pv-monitor-tage-%u.csv", year);
    beginChunked("text/csv; charset=utf-8", fn);
    server.sendContent(
        "Datum;Sonne kWh;Verbrauch kWh;Bezug kWh;Einspeisung kWh;Akku geladen kWh;Akku geliefert kWh;"
        "Spitze Sonne W;Spitze Haus W;Akku min %;Akku max %;Autarkie %;Datenlücke min\n");
  } else {
    beginChunked("application/json");
    server.sendContent("{\"years\":[");
    bool f = true;
    dlog::listYears([&](uint16_t y) {
      char b[8];
      snprintf(b, sizeof b, "%s%u", f ? "" : ",", y);
      server.sendContent(b);
      f = false;
    });
    char b[32];
    snprintf(b, sizeof b, "],\"year\":%u,\"days\":[", year);
    server.sendContent(b);
  }
  bool first = true;
  dlog::readDays(year, [&](const pv::DayTotals& x) {
    char b[400];
    if (csv) {
      snprintf(b, sizeof b, "%04lu-%02lu-%02lu;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%u;%u;%s;%s;%d;%u\n",
               static_cast<unsigned long>(x.date / 10000), static_cast<unsigned long>(x.date / 100 % 100),
               static_cast<unsigned long>(x.date % 100), x.sunWh / 1000, x.houseWh / 1000, x.importWh / 1000,
               x.exportWh / 1000, x.battInWh / 1000, x.battOutWh / 1000, x.peakSunW, x.peakHouseW,
               x.socMin == 255 ? "" : String(x.socMin).c_str(), x.socMin == 255 ? "" : String(x.socMax).c_str(),
               pv::autarkyPct(x.houseWh, x.importWh), x.gapMin);
      sendCsvLine(b);
    } else {
      b[0] = first ? ' ' : ',';
      dayJson(x, b + 1, sizeof b - 1);
      server.sendContent(b);
    }
    first = false;
  });
  if (!csv) server.sendContent("]}");
  endChunked();
}

void handleLogPeriods() {
  if (!guard(false)) return;
  std::vector<pv::PeriodTotals> months;
  collectMonths(months);
  std::vector<pv::PeriodTotals> years;
  for (const auto& m : months) {
    uint32_t y = m.key / 100;
    if (years.empty() || years.back().key != y) {
      pv::PeriodTotals p;
      p.key = y;
      years.push_back(p);
    }
    pv::addPeriod(years.back(), m);
  }
  bool csv = server.hasArg("csv");
  if (csv) {
    beginChunked("text/csv; charset=utf-8", "pv-monitor-monate.csv");
    server.sendContent("Monat;Sonne kWh;Verbrauch kWh;Bezug kWh;Einspeisung kWh;Akku geladen kWh;Akku geliefert kWh;Tage;Autarkie %\n");
    for (const auto& m : months) {
      char b[200];
      snprintf(b, sizeof b, "%04lu-%02lu;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%u;%d\n", static_cast<unsigned long>(m.key / 100),
               static_cast<unsigned long>(m.key % 100), m.sunWh / 1000, m.houseWh / 1000, m.importWh / 1000,
               m.exportWh / 1000, m.battInWh / 1000, m.battOutWh / 1000, m.days, pv::autarkyPct(m.houseWh, m.importWh));
      sendCsvLine(b);
    }
    endChunked();
    return;
  }
  beginChunked("application/json");
  server.sendContent("{\"months\":[");
  for (size_t i = 0; i < months.size(); ++i) {
    char b[300];
    b[0] = i ? ',' : ' ';
    periodJson(months[i], b + 1, sizeof b - 1);
    server.sendContent(b);
  }
  server.sendContent("],\"years\":[");
  for (size_t i = 0; i < years.size(); ++i) {
    char b[300];
    b[0] = i ? ',' : ' ';
    periodJson(years[i], b + 1, sizeof b - 1);
    server.sendContent(b);
  }
  server.sendContent("]}");
  endChunked();
}

void handleReboot() {
  if (!guard(true)) return;
  sendMsg(200, "Neustart ...");
  StateLock l;
  g.reqReboot = true;
}

void handleLedTest() {
  if (!guard(true)) return;
  {
    StateLock l;
    g.ledTestUntil = nowMs() + 5000;
    g.ledTestPattern = 4;
  }
  JsonDocument in;
  if (parseBody(in) && in["pattern"].is<int>()) {
    int p = in["pattern"].as<int>();
    if (p >= 1 && p < pv::kLedPatterns) {
      StateLock l;
      g.ledTestPattern = static_cast<uint8_t>(p);
    }
  }
  sendMsg(200, "LED zeigt das Muster jetzt 5 Sekunden.");
}

void handleFactory() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in) || strcmp(in["confirm"] | "", "RESET") != 0) return sendMsg(400, "Bitte bestätigen");
  sendMsg(200, "Werkseinstellungen werden geladen ...");
  StateLock l;
  g.reqFactory = true;
}

// ------------------------------------------------------------- Update (S10)
void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    uploadAuthorized = isAuthed() && csrfOk();
    uploadFailed = false;
    uploadError[0] = 0;
    if (!uploadAuthorized) return;
    LOGI("update", "Update gestartet: %s", up.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
      uploadFailed = true;
      snprintf(uploadError, sizeof uploadError, "Update nicht möglich: %s", Update.errorString());
    }
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (!uploadAuthorized || uploadFailed) return;
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      uploadFailed = true;
      snprintf(uploadError, sizeof uploadError, "Schreibfehler: %s", Update.errorString());
      Update.abort();
    }
  } else if (up.status == UPLOAD_FILE_END) {
    if (!uploadAuthorized || uploadFailed) return;
    if (!Update.end(true)) {  // prüft Größe, Magic und SHA-256 des Abbilds
      uploadFailed = true;
      snprintf(uploadError, sizeof uploadError, "Datei ungültig: %s", Update.errorString());
    }
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    uploadFailed = true;
    snprintf(uploadError, sizeof uploadError, "Übertragung abgebrochen");
  }
}

void handleUpdateDone() {
  if (!uploadAuthorized) return sendMsg(401, "Bitte anmelden");
  if (uploadFailed || !Update.isFinished()) {
    LOGW("update", "%s", uploadError[0] ? uploadError : "Update unvollständig");
    return sendMsg(400, uploadError[0] ? uploadError : "Update unvollständig");
  }
  LOGI("update", "Update gespeichert - Neustart. Startet die neue Version nicht sauber, kommt die alte zurück.");
  sendMsg(200, "Update erfolgreich. Das Gerät startet neu (ca. 20 s).");
  StateLock l;
  g.reqReboot = true;
}

void handleNotFound() {
  // Captive Portal: fremde Hostnamen auf die Einrichtungsseite umleiten
  String host = server.hostHeader();
  bool ap;
  {
    StateLock l;
    ap = g.apActive;
  }
  if (ap && host.length() && host != "192.168.4.1" && host.indexOf("pvmonitor") < 0) {
    server.sendHeader("Location", "http://192.168.4.1/", true);
    server.send(302, "text/plain", "");
    return;
  }
  server.send(404, "text/plain", "Nicht gefunden");
}

}  // namespace

void webBegin() {
  const char* hdrs[] = {"Cookie", "X-PV"};
  server.collectHeaders(hdrs, 2);
  server.on("/", HTTP_GET, handleIndex);
  // Typische Prüfadressen der Handys für das Captive Portal
  for (const char* p : {"/generate_204", "/gen_204", "/hotspot-detect.html", "/connecttest.txt", "/ncsi.txt"})
    server.on(p, HTTP_GET, handleIndex);
  server.on("/api/session", HTTP_GET, handleSession);
  server.on("/api/login", HTTP_POST, handleLogin);
  server.on("/api/logout", HTTP_POST, handleLogout);
  server.on("/api/password", HTTP_POST, handleSetPassword);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/config", HTTP_GET, handleGetConfig);
  server.on("/api/config", HTTP_POST, handlePostConfig);
  server.on("/api/wifi/scan", HTTP_GET, handleScan);
  server.on("/api/ecoflow/test", HTTP_POST, handleEcoflowTest);
  server.on("/api/shelly/discover", HTTP_GET, handleShellyDiscover);
  server.on("/api/shelly/test", HTTP_POST, handleShellyTest);
  server.on("/api/log", HTTP_GET, handleLog);
  server.on("/api/backup", HTTP_GET, handleBackup);
  server.on("/api/restore", HTTP_POST, handleRestore);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/history.csv", HTTP_GET, handleHistoryCsv);
  server.on("/api/log/info", HTTP_GET, handleLogInfo);
  server.on("/api/log/curves", HTTP_GET, handleLogCurves);
  server.on("/api/log/curve", HTTP_GET, handleLogCurve);
  server.on("/api/log/days", HTTP_GET, handleLogDays);
  server.on("/api/log/periods", HTTP_GET, handleLogPeriods);
  server.on("/api/reboot", HTTP_POST, handleReboot);
  server.on("/api/led/test", HTTP_POST, handleLedTest);
  server.on("/api/factory", HTTP_POST, handleFactory);
  server.on("/api/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound(handleNotFound);
  server.begin();
}

void webHandle() { server.handleClient(); }
