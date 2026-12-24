// Webinterface: eine Seite (deutsch, fürs Handy), JSON-Schnittstelle dahinter.
//
// Server: esp_http_server aus dem ESP-IDF (eigene Aufgabe, mehrere Verbindungen gleichzeitig,
// Keep-Alive, älteste Verbindung wird bei Bedarf geschlossen). Langsame Vorgänge (Shelly suchen
// und testen) laufen in einer Hilfsaufgabe, damit keine Anfrage die anderen blockiert.
//
// Sicherheit: Passwort (PBKDF2), Sitzungs-Cookie (HttpOnly, SameSite=Strict), POST nur mit
// Kopfzeile "X-PV: 1" (kein Cross-Site-Request möglich), Host-Prüfung gegen DNS-Rebinding,
// steigende Sperrzeit bei falschen Passwörtern. Geheimnisse werden nie ausgeliefert, nur neu gesetzt.
// Übersicht: docs/Sicherheit.md
#include "web.h"

#include <ArduinoJson.h>
#include <Update.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <esp_random.h>
#include <lwip/sockets.h>
#include <mbedtls/md.h>
#include <mbedtls/pkcs5.h>

#include <memory>
#include <string>
#include <vector>

#include "app_state.h"
#include "config_store.h"
#include "datalog_store.h"
#include "diag.h"
#include "generated/web_index.h"
#include "logger.h"
#include "net.h"
#include "send_buffer.h"
#include "settings_json.h"
#include "sha256.h"
#include "shelly_client.h"
#include "simulator.h"
#include "system.h"
#include "version.h"

namespace {

httpd_handle_t srv = nullptr;

// ------------------------------------------------------- aktuelle Anfrage
// Die Handler laufen nacheinander in der Server-Aufgabe; R ist die gerade bearbeitete Anfrage.
httpd_req_t* R = nullptr;
char qbuf[256];
bool qOk = false;
char hdrStore[6][120];  // Werte zusätzlicher Antwort-Kopfzeilen (müssen bis zum Senden gültig bleiben)
int hdrCount = 0;
bool closeAfter = false;  // Verbindung nach der Antwort schließen (z. B. ungelesener Upload)

// Alle Antworten laufen über diesen Puffer (nur die Server-Aufgabe schreibt hier). Größe = ein TCP-Paket.
pv::SendBuffer<1436> sendBuf;
pv::MemoryGate memGate;

// Ein Paket ganz senden. Vorher auf freien Speicher warten: Stockt das Funknetz, sammeln sich die Daten sonst im Gerät
// an (je Verbindung bis 5,7 KB, dazu die WLAN-Puffer) und EcoFlow und Shelly bekommen keinen Speicher mehr.
bool sendPacket(void*, const char* p, size_t n) {
  while (memGate.wait(ESP.getFreeHeap(), 25)) vTaskDelay(pdMS_TO_TICKS(25));
  if (ESP.getFreeHeap() < 9000) return false;
  int fd = httpd_req_to_sockfd(R);
  while (n) {
    int k = send(fd, p, n, 0);  // Zeitlimit send_wait_timeout
    if (k <= 0) return false;
    p += k;
    n -= k;
  }
  g.hbWeb = nowMs();  // langer Download: der Server arbeitet, er hängt nicht
  return true;
}

// Ersatz für send() im Webserver. Außerhalb unserer Handler (z. B. Fehlerantwort des Servers) direkt senden.
int sendOverride(httpd_handle_t, int fd, const char* buf, size_t len, int flags) {
  if (!R) return send(fd, buf, len, flags);
  return sendBuf.write(buf, len) ? static_cast<int>(len) : HTTPD_SOCK_ERR_FAIL;
}

esp_err_t onOpen(httpd_handle_t hd, int fd) {
  int on = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof on);  // gesammelt wird schon hier, also sofort senden
  return httpd_sess_set_send_override(hd, fd, sendOverride);
}

struct Scope {
  ~Scope() { R = nullptr; }
  // Rest der Antwort senden; bei Fehler die Verbindung schließen
  esp_err_t finish() {
    if (!sendBuf.flush()) closeAfter = true;
    return closeAfter ? ESP_FAIL : ESP_OK;
  }
  explicit Scope(httpd_req_t* r) {
    R = r;
    sendBuf.begin(sendPacket, nullptr);
    memGate.begin();
    hdrCount = 0;
    closeAfter = false;
    qOk = httpd_req_get_url_query_str(r, qbuf, sizeof qbuf) == ESP_OK;
  }
};

void addHeader(const char* key, const char* value) {  // key: immer ein fester Text
  if (hdrCount >= 6) return;
  snprintf(hdrStore[hdrCount], sizeof hdrStore[0], "%s", value);
  httpd_resp_set_hdr(R, key, hdrStore[hdrCount]);
  hdrCount++;
}

bool getHeader(const char* name, char* out, size_t cap) {
  size_t n = httpd_req_get_hdr_value_len(R, name);
  if (!n || n >= cap) return false;
  return httpd_req_get_hdr_value_str(R, name, out, cap) == ESP_OK;
}

bool hasArg(const char* name) {
  char v[8];
  if (!qOk) return false;
  esp_err_t e = httpd_query_key_value(qbuf, name, v, sizeof v);
  return e == ESP_OK || e == ESP_ERR_HTTPD_RESULT_TRUNC;
}

uint32_t argU(const char* name, uint32_t def) {
  char v[16];
  if (!qOk || httpd_query_key_value(qbuf, name, v, sizeof v) != ESP_OK) return def;
  return strtoul(v, nullptr, 10);
}

const char* statusLine(int code) {
  switch (code) {
    case 200: return "200 OK";
    case 302: return "302 Found";
    case 400: return "400 Bad Request";
    case 401: return "401 Unauthorized";
    case 403: return "403 Forbidden";
    case 404: return "404 Not Found";
    case 409: return "409 Conflict";
    case 413: return "413 Payload Too Large";
    case 421: return "421 Misdirected Request";
    case 429: return "429 Too Many Requests";
    case 503: return "503 Service Unavailable";
    default: return "500 Internal Server Error";
  }
}

void commonHeaders() {
  httpd_resp_set_hdr(R, "Cache-Control", "no-store");
  httpd_resp_set_hdr(R, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(R, "Referrer-Policy", "no-referrer");
}

void sendRaw(int code, const char* type, const char* data, size_t len) {
  httpd_resp_set_status(R, statusLine(code));
  httpd_resp_set_type(R, type);
  commonHeaders();
  httpd_resp_send(R, data, len);
  sendBuf.flush();  // gleich hinaus, auch wenn der Handler danach noch etwas tut (z. B. Neustart)
}

void sendJsonChunked(int code, JsonDocument& doc);
// Kleine Antworten am Stück; große (z. B. /api/status) stückweise über einen 1,4-KB-Puffer, damit nie
// die ganze Antwort als Zeichenkette im Arbeitsspeicher liegt (Speicher für TLS frei halten)
void sendJson(int code, JsonDocument& doc) {
  if (doc.overflowed()) {  // Speicher reichte nicht für alle Felder: ehrlich ablehnen statt halbe Werte zeigen
    static const char kNoMem[] = "{\"ok\":false,\"message\":\"Gerät ist beschäftigt (zu wenig freier Speicher)\"}";
    return sendRaw(503, "application/json", kNoMem, sizeof kNoMem - 1);
  }
  if (measureJson(doc) > 1200) return sendJsonChunked(code, doc);
  std::string out;
  serializeJson(doc, out);
  sendRaw(code, "application/json", out.data(), out.size());
}

void sendMsg(int code, const char* msg) {
  JsonDocument d;
  d["ok"] = code == 200;
  d["message"] = msg;
  sendJson(code, d);
}

// Rumpf vollständig lesen (nur kleine Anfragen; große werden abgelehnt)
bool readBody(std::string& out, size_t maxLen) {
  size_t len = R->content_len;
  if (len > maxLen) return false;
  out.resize(len);
  size_t got = 0;
  int timeouts = 0;
  while (got < len) {
    int r = httpd_req_recv(R, &out[got], len - got);
    if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
    if (r <= 0) return false;
    g.hbWeb = nowMs();
    got += r;
  }
  return true;
}

bool parseBody(JsonDocument& doc) {
  std::string b;
  if (!readBody(b, 16 * 1024)) {
    closeAfter = true;
    return false;
  }
  return !deserializeJson(doc, b);
}

// Stückweise Antwort mit Puffer (wenige große statt vieler kleiner Pakete)
class Chunk {
 public:
  void begin(const char* type, const char* file = nullptr, int code = 200) {
    if (file) {
      char cd[96];
      snprintf(cd, sizeof cd, "attachment; filename=\"%s\"", file);
      addHeader("Content-Disposition", cd);
    }
    httpd_resp_set_status(R, statusLine(code));
    httpd_resp_set_type(R, type);
    commonHeaders();
    n_ = 0;
    ok_ = true;
  }
  bool add(const char* s, size_t len) {
    while (len && ok_) {
      size_t k = sizeof buf_ - n_ < len ? sizeof buf_ - n_ : len;
      memcpy(buf_ + n_, s, k);
      n_ += k;
      s += k;
      len -= k;
      if (n_ == sizeof buf_) flush();
    }
    return ok_;
  }
  bool add(const char* s) { return add(s, strlen(s)); }
  void end() {
    flush();
    if (ok_) httpd_resp_send_chunk(R, nullptr, 0);
    else closeAfter = true;
  }
  bool ok() const { return ok_; }

 private:
  void flush() {
    if (n_ && ok_) ok_ = httpd_resp_send_chunk(R, buf_, n_) == ESP_OK;
    n_ = 0;
  }
  char buf_[512];  // Pakete bildet sendBuf
  size_t n_ = 0;
  bool ok_ = true;
};
Chunk chunk;

// Ausgabeziel für ArduinoJson: schreibt in den Stück-Puffer
struct ChunkWriter {
  size_t write(uint8_t c) { return chunk.add(reinterpret_cast<const char*>(&c), 1) ? 1 : 0; }
  size_t write(const uint8_t* b, size_t n) { return chunk.add(reinterpret_cast<const char*>(b), n) ? n : 0; }
};

void sendJsonChunked(int code, JsonDocument& doc) {
  chunk.begin("application/json", nullptr, code);
  ChunkWriter w;
  serializeJson(doc, w);
  chunk.end();
}

// ------------------------------------------------------------- Sitzungen
struct Session {
  char token[33] = "";
  uint64_t expiresMs = 0;
};
Session sessions[6];  // Handy, PC, Tablet ... gleichzeitig
uint8_t loginFails = 0, lockouts = 0;
uint64_t loginLockUntil = 0, lastFailMs = 0;

void randomHex(char* out, size_t bytes) {
  uint8_t b[32];
  esp_fill_random(b, bytes);
  pv::toHex(b, bytes, out);
}

bool tokenFromCookie(char* out, size_t cap) {
  size_t len = cap;
  if (httpd_req_get_cookie_val(R, "pvs", out, &len) != ESP_OK) return false;
  return strlen(out) == 32;
}

// --- „Angemeldet bleiben“ (30 Tage) ---------------------------------------------------------
// Eigenes Cookie „pvr“ mit Zufallsschlüssel; im Gerät liegt nur sein SHA-256 (NVS, übersteht Neustarts). Fester Ablauf
// 30 Tage ab Anmeldung (nicht gleitend: keine Flash-Schreibvorgänge beim normalen Benutzen). Abmelden löscht den
// Eintrag, Passwortwechsel und „Überall abmelden“ löschen alle.
constexpr uint32_t kRememberS = 30UL * 24 * 3600;
store::RememberEntry remember[store::kRememberMax];
bool rememberLoaded = false;

void rememberLoad() {
  if (rememberLoaded) return;
  store::loadRemember(remember);
  rememberLoaded = true;
}

uint32_t unixNow() { return static_cast<uint32_t>(wallClock()); }  // 0 = Uhrzeit noch nicht gestellt

int rememberFind(const char* tok) {
  rememberLoad();
  uint8_t h[32];
  pv::sha256(tok, strlen(tok), h);
  uint32_t now = unixNow();
  for (int i = 0; i < store::kRememberMax; ++i) {
    const auto& e = remember[i];
    if (!e.expires) continue;
    // ohne gestellte Uhr: das Cookie läuft im Browser ohnehin nach 30 Tagen ab (Max-Age)
    if (now && e.expires < now) continue;
    uint8_t d = 0;  // Vergleich in fester Zeit
    for (int k = 0; k < 32; ++k) d |= h[k] ^ e.hash[k];
    if (!d) return i;
  }
  return -1;
}

bool rememberCookie(char* out, size_t cap) {
  size_t len = cap;
  if (httpd_req_get_cookie_val(R, "pvr", out, &len) != ESP_OK) return false;
  return strlen(out) == 32;
}

void rememberClearAll() {
  rememberLoad();
  bool any = false;
  for (auto& e : remember) any = any || e.expires;
  if (!any) return;
  memset(remember, 0, sizeof remember);
  store::saveRemember(remember);
}

int rememberCount() {
  rememberLoad();
  uint32_t now = unixNow();
  int n = 0;
  for (const auto& e : remember)
    if (e.expires && (!now || e.expires >= now)) ++n;
  return n;
}

void newSession() {
  Session* slot = &sessions[0];
  for (auto& s : sessions)
    if (s.expiresMs < slot->expiresMs) slot = &s;  // älteste ersetzen
  randomHex(slot->token, 16);
  slot->expiresMs = nowMs() + 12ULL * 3600 * 1000;
  char ck[96];
  snprintf(ck, sizeof ck, "pvs=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=43200", slot->token);
  addHeader("Set-Cookie", ck);
}

bool noPasswordYet() {
  StateLock l;
  return !g.cfg.hasWebPassword();
}

// Host-Kopfzeile: nur IP-Adresse oder der eigene Gerätename (Schutz gegen DNS-Rebinding,
// bei dem eine fremde Webseite ihren Namen auf die IP des Geräts umbiegt)
bool hostOk() {
  char h[96];
  if (!getHeader("Host", h, sizeof h)) return true;  // HTTP/1.0 ohne Host
  char* colon = strchr(h, ':');
  if (colon) *colon = 0;
  bool ip = h[0] != 0;
  for (char* p = h; *p; ++p) {
    if (*p >= 'A' && *p <= 'Z') *p = static_cast<char>(*p + 32);
    if (!((*p >= '0' && *p <= '9') || *p == '.')) ip = false;
  }
  if (ip) return true;
  char hn[sizeof(pv::Settings::hostname)];
  {
    StateLock l;
    strcpy(hn, g.cfg.hostname);
  }
  size_t n = strlen(hn);
  return strncmp(h, hn, n) == 0 && (h[n] == 0 || h[n] == '.');
}

// Ohne gesetztes Webpasswort ist der Zugang nur im Einrichtungsmodus offen
bool isAuthed() {
  {
    StateLock l;
    if (!g.cfg.hasWebPassword()) return g.setupMode || g.apActive || g.safeMode;
  }
  char t[40];
  // Fehlt das Sitzungs-Cookie (es lebt im Browser nur 12 h), hier nicht abbrechen: Dann entscheidet „Angemeldet bleiben“.
  // Bis 1.0.2 war deshalb nach 12 h statt nach 30 Tagen Schluss
  bool haveSession = tokenFromCookie(t, sizeof t);
  uint64_t now = nowMs();
  for (auto& s : sessions) {
    if (haveSession && s.token[0] && now < s.expiresMs && strcmp(s.token, t) == 0) {
      s.expiresMs = now + 12ULL * 3600 * 1000;  // gleitend 12 h
      return true;
    }
  }
  // „Angemeldet bleiben“: gültiges pvr-Cookie -> neue Sitzung (z. B. nach einem Neustart des Geräts)
  char r[40];
  if (rememberCookie(r, sizeof r) && rememberFind(r) >= 0) {
    newSession();
    LOGD("web", "Anmeldung über „Angemeldet bleiben“");
    return true;
  }
  return false;
}

bool csrfOk() {
  char v[4];
  return getHeader("X-PV", v, sizeof v) && strcmp(v, "1") == 0;
}

bool guard(bool post) {
  if (!hostOk()) {
    sendMsg(421, "Unbekannter Gerätename");
    return false;
  }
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

bool constTimeEq(const char* a, const char* b) {
  size_t n = strlen(a);
  if (n != strlen(b)) return false;
  uint8_t d = 0;
  for (size_t i = 0; i < n; ++i) d |= a[i] ^ b[i];
  return d == 0;
}

// --------------------------------------------- Hilfsaufgabe für langsame Vorgänge
enum class JobKind : uint8_t { None, Discover, ShellyTest };
struct Job {
  SemaphoreHandle_t m = nullptr;
  TaskHandle_t task = nullptr;
  JobKind kind = JobKind::None;
  int state = 0;  // 0 frei, 1 läuft, 2 fertig
  std::string result;
  char host[64] = "", user[24] = "", pass[64] = "";
} job;

struct JobLock {
  JobLock() { xSemaphoreTake(job.m, portMAX_DELAY); }
  ~JobLock() { xSemaphoreGive(job.m); }
};

// Die Hilfsaufgabe gibt es nur, solange ein Auftrag läuft (6 KB Stapel sind sonst frei für TLS)
void jobTask(void*) {
  {
    diag::mark(diag::kWeb, "Hilfsauftrag");
    JobKind k;
    char host[64], user[24], pass[64];
    {
      JobLock l;
      k = job.kind;
      strcpy(host, job.host);
      strcpy(user, job.user);
      strcpy(pass, job.pass);
      memset(job.pass, 0, sizeof job.pass);
    }
    std::string out;
    try {
    if (k == JobKind::Discover) {
      String s;
      shellyDiscover(s);
      out = s.c_str();
    } else if (k == JobKind::ShellyTest) {
      ShellyTestResult r = shellyTest(host, user, pass);
      JsonDocument d;
      d["ok"] = r.ok;
      d["gen"] = r.gen;
      d["model"] = r.model;
      d["authNeeded"] = r.authNeeded;
      d["totalW"] = r.totalW;
      d["mode"] = r.mode;
      d["rttMs"] = r.rttMs;
      JsonArray ph = d["phaseW"].to<JsonArray>();
      for (int i = 0; i < r.phases && i < 3; ++i) ph.add(lroundf(r.phaseW[i]));
      d["message"] = r.message;
      serializeJson(d, out);
    }
    } catch (...) {  // zu wenig Speicher: Auftrag scheitert, Gerät läuft weiter
      out = "{\"ok\":false,\"message\":\"zu wenig freier Speicher – bitte gleich noch einmal\"}";
    }
    memset(pass, 0, sizeof pass);
    JobLock l;
    job.result = out;
    job.state = 2;
    job.task = nullptr;
  }
  vTaskDelete(nullptr);
}

// Auftrag starten (unter JobLock aufrufen). Ohne Speicher für die Aufgabe: sofort fertig mit Meldung.
void jobLaunch() {
  if (job.task) return;
  if (xTaskCreate(jobTask, "webjob", 6144, nullptr, 1, &job.task) != pdPASS) {
    job.task = nullptr;
    job.result = "{\"ok\":false,\"message\":\"Gerät ist beschäftigt (zu wenig freier Speicher) – bitte gleich noch einmal\"}";
    job.state = 2;
  }
}

// Liefert true und das Ergebnis, wenn ein Auftrag dieser Art fertig ist; startet ihn sonst (start = true)
bool jobPoll(JobKind k, std::string& out, bool start) {
  JobLock l;
  if (job.state == 2 && job.kind == k) {
    out = job.result;
    job.state = 0;
    job.result.clear();
    return true;
  }
  if (job.state == 1) return false;  // läuft (dieser oder ein anderer Auftrag)
  if (start) {
    job.kind = k;
    job.state = 1;
    jobLaunch();
  }
  return false;
}

void sendPending() { sendRaw(200, "application/json", "{\"pending\":true}", 16); }

// ------------------------------------------------------------- Handler
void handleIndex() {
  // Unverändert? Dann reicht „304“ statt rund 40 KB: Neuladen geht sofort und belegt kaum Speicher
  char tag[64];
  bool same = getHeader("If-None-Match", tag, sizeof tag) && strstr(tag, kWebIndexEtag);
  httpd_resp_set_status(R, same ? "304 Not Modified" : "200 OK");
  httpd_resp_set_hdr(R, "ETag", kWebIndexEtag);
  httpd_resp_set_type(R, "text/html; charset=utf-8");
  if (!same) httpd_resp_set_hdr(R, "Content-Encoding", "gzip");
  httpd_resp_set_hdr(R, "Cache-Control", "no-cache");
  httpd_resp_set_hdr(R, "X-Frame-Options", "DENY");
  httpd_resp_set_hdr(R, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(R, "Referrer-Policy", "no-referrer");
  httpd_resp_set_hdr(R, "Content-Security-Policy",
                     "default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; "
                     "img-src 'self' data:; connect-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'self'");
  uint64_t t0 = nowMs();
  if (same) httpd_resp_send(R, nullptr, 0);
  else httpd_resp_send(R, reinterpret_cast<const char*>(kWebIndexGz), sizeof kWebIndexGz);
  // „Seite lädt lange“: Lag es am Speicher, am WLAN oder gar nicht am Gerät?
  unsigned ms = static_cast<unsigned>(nowMs() - t0);
  if (ms > 3000)
    LOGW("web", "Webseite langsam gesendet: %u ms, davon %u ms auf Speicher gewartet, frei %u B", ms,
         static_cast<unsigned>(memGate.waitedMs()), static_cast<unsigned>(ESP.getFreeHeap()));
  else
    LOGD("web", "Webseite gesendet: %u ms%s", ms, same ? " (unverändert)" : "");
}

// Symbol für Startbildschirm, Lesezeichen und Browser-Tab. Ohne Anmeldung abrufbar (wie die Seite selbst), der Browser
// behält es 30 Tage
void handleIcon() {
  httpd_resp_set_type(R, "image/png");
  httpd_resp_set_hdr(R, "Cache-Control", "public, max-age=2592000");
  httpd_resp_set_hdr(R, "X-Content-Type-Options", "nosniff");
  httpd_resp_send(R, reinterpret_cast<const char*>(kWebIconPng), sizeof kWebIconPng);
}

void handleSession() {
  if (!hostOk()) return sendMsg(421, "Unbekannter Gerätename");
  JsonDocument d;
  d["auth"] = isAuthed();
  d["needPassword"] = noPasswordYet();
  StateLock l;
  d["setup"] = !g.cfg.wifiSsid[0];
  d["apActive"] = g.apActive;
  d["version"] = PV_FW_VERSION;
  d["safeMode"] = g.safeMode;
  d["sim"] = g.sim.active;
  l.release();
  if (d["auth"].as<bool>()) d["remembered"] = rememberCount();  // Geräte mit „Angemeldet bleiben“
  sendJson(200, d);
}

void handleLogin() {
  if (!hostOk()) return sendMsg(421, "Unbekannter Gerätename");
  if (!csrfOk()) return sendMsg(403, "Anfrage abgelehnt");
  uint64_t now = nowMs();
  if (now < loginLockUntil) {
    char m[80];
    snprintf(m, sizeof m, "Zu viele Versuche. Bitte %u Sekunden warten.",
             static_cast<unsigned>((loginLockUntil - now) / 1000 + 1));
    return sendMsg(429, m);
  }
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
  if (strlen(pass) > 64) return sendMsg(401, "Passwort falsch");
  webHashPassword(pass, salt, hash);
  if (!constTimeEq(hash, stored)) {
    if (now - lastFailMs > 3600 * 1000ULL) lockouts = 0;  // nach einer ruhigen Stunde wieder von vorn
    lastFailMs = now;
    if (++loginFails >= 5) {
      // Sperre verdoppelt sich: 1, 2, 4, 8, 15 min (höchstens)
      uint32_t mins = 1u << (lockouts < 4 ? lockouts : 4);
      if (mins > 15) mins = 15;
      loginLockUntil = now + mins * 60000ULL;
      loginFails = 0;
      if (lockouts < 10) ++lockouts;
      LOGW("web", "5 falsche Anmeldungen - %u min Sperre", static_cast<unsigned>(mins));
    }
    return sendMsg(401, "Passwort falsch");
  }
  loginFails = 0;
  lockouts = 0;
  newSession();
  if (in["remember"] | false) {
    // freien, abgelaufenen oder am frühesten ablaufenden Platz nehmen (höchstens 4 Geräte)
    rememberLoad();
    uint32_t t = unixNow();
    int slot = 0;
    for (int i = 0; i < store::kRememberMax; ++i) {
      const auto& e = remember[i];
      if (!e.expires || (t && e.expires < t)) {
        slot = i;
        break;
      }
      if (e.expires < remember[slot].expires) slot = i;
    }
    char tok[33];
    randomHex(tok, 16);
    pv::sha256(tok, 32, remember[slot].hash);
    // ohne gestellte Uhr: Ablauf erst prüfbar, wenn die Uhr läuft; bis dahin begrenzt das Cookie (Max-Age)
    remember[slot].expires = t ? t + kRememberS : 0xFFFFFFFEu;
    if (store::saveRemember(remember)) {
      char ck[110];
      snprintf(ck, sizeof ck, "pvr=%s; Path=/; HttpOnly; SameSite=Strict; Max-Age=%lu", tok,
               static_cast<unsigned long>(kRememberS));
      addHeader("Set-Cookie", ck);
      LOGI("web", "Angemeldet, „Angemeldet bleiben“ für 30 Tage");
      return sendMsg(200, "Angemeldet (30 Tage)");
    }
    remember[slot].expires = 0;
    return sendMsg(200, "Angemeldet – „Angemeldet bleiben“ ging gerade nicht (Schreibbremse), bitte später erneut");
  }
  sendMsg(200, "Angemeldet");
}

void handleLogout() {
  if (!csrfOk()) return sendMsg(403, "Anfrage abgelehnt");
  char t[40];
  if (tokenFromCookie(t, sizeof t))
    for (auto& s : sessions)
      if (strcmp(s.token, t) == 0) s = Session();
  addHeader("Set-Cookie", "pvs=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  if (rememberCookie(t, sizeof t)) {
    int i = rememberFind(t);
    if (i >= 0) {
      remember[i] = store::RememberEntry();
      store::saveRemember(remember);
    }
    addHeader("Set-Cookie", "pvr=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  }
  sendMsg(200, "Abgemeldet");
}

// Alle Geräte abmelden (auch „Angemeldet bleiben“), z. B. nach Verlust eines Handys
void handleLogoutAll() {
  if (!guard(true)) return;
  for (auto& x : sessions) x = Session();
  rememberClearAll();
  addHeader("Set-Cookie", "pvs=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  addHeader("Set-Cookie", "pvr=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
  LOGI("web", "Alle Geräte abgemeldet");
  sendMsg(200, "Alle Geräte abgemeldet");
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
  rememberClearAll();                       // auch „Angemeldet bleiben“ auf allen Geräten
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
  o["ageS"] = s.lastDataMs ? static_cast<long>(ageMs(now, s.lastDataMs) / 1000) : -1;
  o["messages"] = s.messages;
  o["bad"] = s.badMessages;
  o["reconnects"] = s.reconnects;
  o["logins"] = s.logins;
  o["http"] = s.lastHttp;
}

// Letzte Störung: selten geändert, nicht bei jeder Statusabfrage aus dem Flash lesen
const char* lastErrorCached() {
  static char buf[240] = "";  // Absturzbericht kann länger sein
  static uint64_t readMs = 0;
  uint64_t now = nowMs();
  if (!readMs || now - readMs > 30000) {
    readMs = now ? now : 1;
    if (!store::loadLastError(buf, sizeof buf)) buf[0] = 0;
    // Bis 0.9.22 trug sich auch jeder gewollte Neustart (Update, Knopf) als Störung ein
    size_t n = strlen(buf);
    constexpr char kOld[] = "] auf Anforderung";
    if (n >= sizeof kOld - 1 && strcmp(buf + n - (sizeof kOld - 1), kOld) == 0) buf[0] = 0;
  }
  return buf;
}

void handleStatus() {
  if (!guard(false)) return;
  JsonDocument d;
  uint64_t now = nowMs();
  const char* lastErr = lastErrorCached();
  int txPower = static_cast<int>(WiFi.getTxPower());  // Treiberabfrage nicht unter der Zustandssperre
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
  d["ecoflow"]["maxMsg"] = g.efMaxMsg;
  srcJson(d["shelly"].to<JsonObject>(), g.shelly, now);
  {
    JsonObject so = d["shelly"];
    so["model"] = g.shellyModel;
    so["gen"] = g.shellyGen;
    so["mode"] = g.shellyMode;
    so["ip"] = g.shellyIp;
    so["rttMs"] = g.shellyRttMs;
    so["fails"] = g.shellyFails;
    so["retries"] = g.shellyRetries;
    if (g.shellyHasR) {
      const pv::ShellyReading& r = g.shellyR;
      JsonArray ph = so["phases"].to<JsonArray>();
      for (int i = 0; i < r.n && i < 3; ++i) {
        JsonObject p = ph.add<JsonObject>();
        p["w"] = lroundf(r.w[i]);
        p["v"] = roundf(r.v[i] * 10) / 10;
        p["a"] = roundf(r.a[i] * 100) / 100;
        p["pf"] = roundf(r.pf[i] * 100) / 100;
        p["ok"] = r.ok[i];
        p["used"] = (g.cfg.shellyMask >> i) & 1;
      }
      if (r.freq > 0) so["freq"] = roundf(r.freq * 10) / 10;
      if (r.hasEnergy) {
        so["importKwh"] = roundf(static_cast<float>(r.importWh / 100.0)) / 10;
        so["exportKwh"] = roundf(static_cast<float>(r.exportWh / 100.0)) / 10;
      }
      if (r.note[0]) so["note"] = r.note;
    }
  }
  JsonObject w = d["wifi"].to<JsonObject>();
  w["connected"] = g.staConnected;
  w["ssid"] = g.cfg.wifiSsid;
  w["ip"] = g.ip;
  w["rssi"] = g.rssi;
  w["rssiAvg"] = lroundf(g.rssiAvg);
  w["txQdBm"] = txPower;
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
  if (g.safeMode) {
    long left = static_cast<long>(safeModeRetryMinutes()) - static_cast<long>(now / 60000);
    s["safeRetryMin"] = left > 0 ? left : 0;
  }
  s["crash"] = diag::lastCrash();  // leer, wenn der letzte Start kein Absturz war
  {
    JsonArray sa = s["stacks"].to<JsonArray>();  // freier Stapel je Aufgabe (Experte)
    diag::StackInfo st[8];
    int n = diag::stacks(st, 8);
    for (int i = 0; i < n; ++i) {
      JsonArray e = sa.add<JsonArray>();
      e.add(st[i].name);
      e.add(st[i].freeBytes);
      e.add(st[i].sizeBytes);
    }
  }
  {
    JsonObject t = s["trace"].to<JsonObject>();
    t["on"] = g.trace.active;
    t["leftS"] = g.trace.leftS;
    t["bytes"] = g.trace.bytes;
    t["dropped"] = g.trace.dropped;
    t["end"] = g.trace.end;
  }
  s["partition"] = runningPartitionLabel();
  s["validated"] = firmwareValidated();
  s["updRejected"] = firmwareRejected();
  s["lux"] = g.lux < 0 ? -1 : (g.lux < 1 ? roundf(g.lux * 1000) / 1000 : g.lux < 10 ? roundf(g.lux * 100) / 100 : roundf(g.lux * 10) / 10);
  s["ldrMv"] = roundf(g.ldrMv);
  s["ldrMvAssist"] = roundf(g.ldrMvAssist);
  s["ldrPullR"] = roundf(g.ldrPullR / 100) * 100;
  s["ldrAssist"] = g.ldrAssistState;
  s["ldrAssistUsed"] = g.ldrAssistUsed;
  s["ldrSat"] = g.ldrSaturated;
  s["ledPct"] = g.ledPct;
  s["ledLit"] = g.ledLit;
  s["ledCond"] = g.ledCond;
  s["ledStates"] = g.ledStates;
  s["dlog"] = dlog::statusText();
  JsonObject lc = d["lcd"].to<JsonObject>();
  lc["rom"] = g.lcdRom;
  lc["hold"] = g.lcdHold;  // Pause nach Blättern: -1 keine, -2 angehalten, sonst Sekunden
  lc["slot"] = g.lcdSlot;  // Seite in der Folge (Platz-Code)
  lc["pos"] = g.lcdPos;    // Nummer in der Folge (0-basiert, -1 = Vorschau)
  lc["page"] = g.lcdPage;  // tatsächlich gezeigt (auch Meldung, Einrichtung …)
  lc["big"] = g.lcdBig;
  // Zeilen und Sonderzeichen als Hex-Text (eine Zeichenkette statt 20 bzw. 8 Zahlen: spart ca. 2 KB je Abfrage)
  static const char kHex[] = "0123456789abcdef";
  JsonArray rows = lc["rows"].to<JsonArray>();
  for (int r = 0; r < 4; ++r) {
    char h[41];
    for (int x = 0; x < 20; ++x) {
      h[2 * x] = kHex[g.lcdCells[r][x] >> 4];
      h[2 * x + 1] = kHex[g.lcdCells[r][x] & 15];
    }
    h[40] = 0;
    rows.add(h);
  }
  JsonArray gl = lc["glyphs"].to<JsonArray>();
  for (int i = 0; i < g.lcdGlyphCount && i < 8; ++i) {
    char h[17];
    for (int k = 0; k < 8; ++k) {
      h[2 * k] = kHex[g.lcdGlyphs[i][k] >> 4];
      h[2 * k + 1] = kHex[g.lcdGlyphs[i][k] & 15];
    }
    h[16] = 0;
    gl.add(h);
  }
  s["ldrFault"] = g.ldrFault;
  s["backlight"] = g.pwmPct;
  s["displayOn"] = g.displayOn;
  JsonObject sm = d["sim"].to<JsonObject>();
  sm["active"] = g.sim.active;
  if (g.sim.active) {
    sm["scenario"] = g.sim.scenario;
    sm["name"] = pv::simScenarioName(g.sim.scenario);
    sm["speed"] = g.sim.speed;
    sm["autoOffMin"] = g.sim.autoOffMin;
    sm["startMin"] = g.sim.startMin;
    if (g.sim.autoOffMin) {
      uint64_t end = g.sim.sinceMs + g.sim.autoOffMin * 60000ULL;
      sm["leftS"] = end > now ? static_cast<uint32_t>((end - now) / 1000) : 0;
    }
    sm["clockMin"] = lroundf(g.sim.clockMin);
    sm["cloud"] = lroundf(g.sim.cloud * 100);
    sm["device"] = g.sim.device;
  }
  if (lastErr[0]) s["lastError"] = lastErr;
  l.release();  // langsamer Browser darf Anzeige und Messung nie aufhalten
  sendJson(200, d);
}

void handleGetConfig() {
  if (!guard(false)) return;
  JsonDocument d;
  {
    StateLock l;
    pv::settingsToJson(g.cfg, d.to<JsonObject>());
  }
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
  sendRaw(200, "application/json", out.c_str(), out.length());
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
  std::string out;
  if (jobPoll(JobKind::Discover, out, true)) return sendRaw(200, "application/json", out.data(), out.size());
  sendPending();
}

void handleShellyTestStart() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  {
    JobLock l;
    if (job.state == 1) return sendPending();  // es läuft schon etwas
    snprintf(job.host, sizeof job.host, "%s", in["host"] | "");
    snprintf(job.user, sizeof job.user, "%s", in["user"] | "admin");
    const char* p = in["password"] | "";
    if (!p[0]) {  // leer = gespeichertes Passwort benutzen
      StateLock s;
      snprintf(job.pass, sizeof job.pass, "%s", g.cfg.shellyPass);
    } else {
      snprintf(job.pass, sizeof job.pass, "%s", p);
    }
    job.kind = JobKind::ShellyTest;
    job.state = 1;
    job.result.clear();
    jobLaunch();
  }
  sendPending();
}

void handleShellyTestResult() {
  if (!guard(false)) return;
  std::string out;
  if (jobPoll(JobKind::ShellyTest, out, false)) return sendRaw(200, "application/json", out.data(), out.size());
  sendPending();
}

void logLine(const char* line, void*) {
  chunk.add(line);
  chunk.add("\n");
}

void handleLog() {
  if (!guard(false)) return;
  chunk.begin("text/plain; charset=utf-8", "pv-monitor-protokoll.txt");
  char head[640];
  const char* lastErr = lastErrorCached();
  {
    StateLock l;
    snprintf(head, sizeof head,
             "PV Monitor %s | Laufzeit %llus | Neustartgrund %s | Starts %u | abgesichert %s | WLAN %d dBm\n"
             "EcoFlow %s%s%s%s | Shelly %s%s%s%s\n"
             "Speicher frei %u (min %u), Block %u | Letzte Störung: %s\n"
             "Letzter Absturz: %s\n"
             "(Protokoll enthält keine Passwörter, Schlüssel oder E-Mail-Adressen. Kurzfassung: nur wichtige Zeilen;\n"
             " alles zeigt das ausführliche Protokoll unter Diagnose → Fernhilfe)\n\n",
             PV_FW_VERSION, static_cast<unsigned long long>(nowMs() / 1000), resetReasonText(g.resetReason),
             static_cast<unsigned>(g.bootCount), g.safeMode ? "ja (E10)" : "nein", g.rssi, srcStateText(g.ef.state),
             g.ef.detail[0] ? " (" : "", g.ef.detail, g.ef.detail[0] ? ")" : "", srcStateText(g.shelly.state),
             g.shelly.detail[0] ? " (" : "", g.shelly.detail, g.shelly.detail[0] ? ")" : "",
             static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(g.minFreeHeap),
             static_cast<unsigned>(ESP.getMaxAllocHeap()), lastErr[0] ? lastErr : "keine",
             diag::lastCrash()[0] ? diag::lastCrash() : "keiner seit dem letzten Einschalten");
  }
  chunk.add(head);
  logDump(logLine, nullptr);
  chunk.end();
}

// Ausführliches Protokoll: starten (min 5/15/30) oder beenden (min 0)
void handleTraceSet() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  int m = (in["delete"] | false) ? -2 : (in["min"] | -1);
  if (m != -2 && m != 0 && m != 5 && m != 15 && m != 30) return sendMsg(400, "Dauer 5, 15 oder 30 Minuten");
  {
    StateLock l;
    g.trace.reqMin = static_cast<int16_t>(m);
  }
  sendMsg(200, m == -2 ? "Ausführliches Protokoll wird gelöscht" : m ? "Ausführliches Protokoll startet" : "Ausführliches Protokoll wird beendet");
}

// Ausführliches Protokoll herunterladen (stückweise aus dem Datenbereich, Sperre nur je Stück)
void handleTraceGet() {
  if (!guard(false)) return;
  size_t size = dlog::traceSize();
  if (!size) return sendMsg(404, "Noch kein ausführliches Protokoll aufgezeichnet");
  chunk.begin("text/plain; charset=utf-8", "pv-monitor-protokoll-ausfuehrlich.txt");
  char head[200];
  snprintf(head, sizeof head,
           "PV Monitor %s | ausführliches Protokoll, %u Bytes | Laufzeit jetzt %llus\n"
           "(enthält keine Passwörter, Schlüssel oder E-Mail-Adressen)\n\n",
           PV_FW_VERSION, static_cast<unsigned>(size), static_cast<unsigned long long>(nowMs() / 1000));
  chunk.add(head);
  uint8_t buf[512];
  for (size_t off = 0; off < size && chunk.ok();) {
    size_t n = dlog::traceReadAt(off, buf, sizeof buf);
    if (!n) break;
    chunk.add(reinterpret_cast<const char*>(buf), n);
    off += n;
  }
  chunk.end();
}

void handleBackup() {
  if (!guard(false)) return;
  JsonDocument d;
  d["type"] = "pv-monitor-backup";
  d["firmware"] = PV_FW_VERSION;
  d["note"] = "Ohne Passwörter, Schlüssel und E-Mail. Diese nach dem Wiederherstellen neu eingeben.";
  {
    StateLock l;
    pv::settingsToJson(g.cfg, d["settings"].to<JsonObject>());
  }
  addHeader("Content-Disposition", "attachment; filename=\"pv-monitor-sicherung.json\"");
  sendJson(200, d);
}

void handleRestore() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in) || strcmp(in["type"] | "", "pv-monitor-backup") != 0 || !in["settings"].is<JsonObjectConst>())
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
  char fw[17];
  snprintf(fw, sizeof fw, "%s", in["firmware"] | "?");
  for (char* p = fw; *p; ++p)
    if (*p < 32) *p = '?';  // keine Steuerzeichen ins Protokoll
  LOGI("web", "Einstellungen aus Sicherung (Firmware %s) wiederhergestellt", fw);
  bool needSecrets = s.efMode != pv::EcoflowMode::Off && !s.ecoflowConfigured();
  sendMsg(200, needSecrets ? "Einstellungen wiederhergestellt. Bitte noch die EcoFlow-Zugangsdaten (und ggf. das "
                             "Shelly-Passwort) unter Einstellungen eingeben."
                           : "Einstellungen wiederhergestellt");
}

// Archivsicherung: alle Dateien des Datenarchivs als eine Datei
void handleArchiveBackup() {
  if (!guard(false)) return;
  if (!dlog::available()) return sendMsg(503, "Datenarchiv nicht verfügbar");
  char fn[48];
  uint32_t date;
  {
    StateLock l;
    date = g.today.date;
  }
  snprintf(fn, sizeof fn, "pv-monitor-archiv-%lu.bin", static_cast<unsigned long>(date));
  chunk.begin("application/octet-stream", fn);
  dlog::exportAll([](const uint8_t* p, size_t n) { return chunk.add(reinterpret_cast<const char*>(p), n); });
  chunk.end();
}

void handleArchiveRestore() {
  if (!guard(true)) return;
  if (!dlog::available()) {
    closeAfter = true;
    return sendMsg(503, "Datenarchiv nicht verfügbar");
  }
  if (R->content_len > 512 * 1024) {
    closeAfter = true;
    return sendMsg(413, "Datei zu groß");
  }
  dlog::Importer imp;
  char buf[1024];
  size_t left = R->content_len;
  int timeouts = 0;
  bool ok = true;
  while (left && ok) {
    int r = httpd_req_recv(R, buf, left < sizeof buf ? left : sizeof buf);
    if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 3) continue;
    if (r <= 0) {
      ok = false;
      break;
    }
    left -= r;
    g.hbWeb = nowMs();
    ok = imp.feed(reinterpret_cast<uint8_t*>(buf), r);
  }
  if (left) closeAfter = true;
  if (ok && !left && imp.finish()) {
    char m[96];
    snprintf(m, sizeof m, "Archiv wiederhergestellt (%d Dateien)", imp.files());
    return sendMsg(200, m);
  }
  sendMsg(400, imp.error()[0] ? imp.error() : "Übertragung abgebrochen");
}

void handleHistory() {
  if (!guard(false)) return;
  JsonDocument d;
  {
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
  }
  sendJson(200, d);
}

// Zeile mit Komma statt Punkt (deutsches Excel)
void sendCsvLine(char* line) {
  for (char* p = line; *p; ++p)
    if (*p == '.') *p = ',';
  chunk.add(line);
}

void handleHistoryCsv() {
  if (!guard(false)) return;
  pv::DayHistory h;
  {
    StateLock l;
    h = g.history;
  }
  chunk.begin("text/csv; charset=utf-8", "pv-monitor-tageswerte.csv");
  chunk.add("Datum;Sonne kWh;Verbrauch kWh;Bezug kWh;Einspeisung kWh;Datenlücke\n");
  for (int i = h.count - 1; i >= 0; --i) {
    const auto& x = h.days[i];
    char line[96];
    snprintf(line, sizeof line, "%04u-%02u-%02u;%.2f;%.2f;%.2f;%.2f;%s\n", static_cast<unsigned>(x.date / 10000),
             static_cast<unsigned>(x.date / 100 % 100), static_cast<unsigned>(x.date % 100), x.sunWh / 1000,
             x.houseWh / 1000, x.importWh / 1000, x.exportWh / 1000, x.hasGap() ? "ja" : "nein");
    sendCsvLine(line);
  }
  chunk.end();
}

// ------------------------------------------------------------ Datenarchiv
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
  uint32_t nu = 0, nt = 0;
  if (store::nvsUsage(nu, nt)) {
    d["nvsUsed"] = nu;
    d["nvsTotal"] = nt;
  }
  d["uptimeS"] = static_cast<uint32_t>(nowMs() / 1000);
  sendJson(200, d);
}

void handleLogCurves() {
  if (!guard(false)) return;
  chunk.begin("application/json");
  chunk.add("[");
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
    chunk.add(b);
    first = false;
    hadToday |= dt == today;
  });
  if (today && !hadToday) {
    char b[16];
    snprintf(b, sizeof b, "%s%lu", first ? "" : ",", static_cast<unsigned long>(today));
    chunk.add(b);
  }
  chunk.add("]");
  chunk.end();
}

void handleLogCurve() {
  if (!guard(false)) return;
  // Puffer nur während der Anfrage (früher 2,9 KB fest belegt)
  std::unique_ptr<pv::CurveSample[]> hold(new (std::nothrow) pv::CurveSample[pv::kCurveSlots]);
  if (!hold) return sendMsg(503, "Gerät ist beschäftigt (zu wenig freier Speicher) – bitte gleich noch einmal");
  pv::CurveSample* buf = hold.get();
  uint32_t date = argU("d", 0);
  int n = 0;
  bool sim = false;  // Kurve der laufenden Simulation (nur im Arbeitsspeicher, nach dem Beenden weg)
  {
    StateLock l;
    if (!date) date = g.curveDate;
    if (date && date == g.curveDate) {
      memcpy(buf, g.curveToday, sizeof(pv::CurveSample) * pv::kCurveSlots);
      n = g.curveLast + 1;
      sim = g.curveSim;
    }
  }
  if (!n && date) n = dlog::loadCurve(date, buf);
  bool csv = hasArg("csv");
  if (csv) {
    char fn[40];
    snprintf(fn, sizeof fn, "pv-monitor-kurve-%lu%s.csv", static_cast<unsigned long>(date), sim ? "-simuliert" : "");
    chunk.begin("text/csv; charset=utf-8", fn);
    chunk.add("Uhrzeit;Sonne W;Haus W;Netz W (+Bezug);Akku W (+lädt);Akkustand %\n");
  } else {
    chunk.begin("application/json");
    char h[80];
    snprintf(h, sizeof h, "{\"date\":%lu,\"slotMin\":%d,\"sim\":%s,\"s\":[", static_cast<unsigned long>(date),
             pv::kCurveSlotMin, sim ? "true" : "false");
    chunk.add(h);
  }
  for (int i = 0; i < n && chunk.ok(); ++i) {
    const auto& c = buf[i];
    char b[64];
    if (csv) {
      if (c.missing()) continue;
      char soc[6] = "";
      if (c.soc != 255) snprintf(soc, sizeof soc, "%u", c.soc);
      snprintf(b, sizeof b, "%02d:%02d;%d;%d;%d;%d;%s\n", i * 5 / 60, i * 5 % 60, c.sunW, c.houseW, c.gridW, c.battW, soc);
    } else if (c.missing()) {
      snprintf(b, sizeof b, "%snull", i ? "," : "");
    } else {
      snprintf(b, sizeof b, "%s[%d,%d,%d,%d,%d]", i ? "," : "", c.sunW, c.houseW, c.gridW, c.battW,
               c.soc == 255 ? -1 : c.soc);
    }
    chunk.add(b);
  }
  if (!csv) chunk.add("]}");
  chunk.end();
}

void handleLogDays() {
  if (!guard(false)) return;
  uint16_t year;
  {
    StateLock l;
    year = g.today.date ? g.today.date / 10000 : 0;
  }
  year = static_cast<uint16_t>(argU("y", year));
  bool csv = hasArg("csv");
  if (csv) {
    char fn[40];
    snprintf(fn, sizeof fn, "pv-monitor-tage-%u.csv", year);
    chunk.begin("text/csv; charset=utf-8", fn);
    chunk.add(
        "Datum;Sonne kWh;Verbrauch kWh;Bezug kWh;Einspeisung kWh;Akku geladen kWh;Akku geliefert kWh;"
        "Spitze Sonne W;Spitze Haus W;Akku min %;Akku max %;Autarkie %;Datenlücke min\n");
  } else {
    chunk.begin("application/json");
    chunk.add("{\"years\":[");
    bool f = true;
    dlog::listYears([&](uint16_t y) {
      char b[8];
      snprintf(b, sizeof b, "%s%u", f ? "" : ",", y);
      chunk.add(b);
      f = false;
    });
    char b[32];
    snprintf(b, sizeof b, "],\"year\":%u,\"days\":[", year);
    chunk.add(b);
  }
  bool first = true;
  dlog::readDays(year, [&](const pv::DayTotals& x) {
    char b[400];
    if (csv) {
      char smin[6] = "", smax[6] = "";
      if (x.socMin != 255) {
        snprintf(smin, sizeof smin, "%u", x.socMin);
        snprintf(smax, sizeof smax, "%u", x.socMax);
      }
      snprintf(b, sizeof b, "%04lu-%02lu-%02lu;%.2f;%.2f;%.2f;%.2f;%.2f;%.2f;%u;%u;%s;%s;%d;%u\n",
               static_cast<unsigned long>(x.date / 10000), static_cast<unsigned long>(x.date / 100 % 100),
               static_cast<unsigned long>(x.date % 100), x.sunWh / 1000, x.houseWh / 1000, x.importWh / 1000,
               x.exportWh / 1000, x.battInWh / 1000, x.battOutWh / 1000, x.peakSunW, x.peakHouseW, smin, smax,
               pv::autarkyPct(x.houseWh, x.importWh), x.gapMin);
      sendCsvLine(b);
    } else {
      b[0] = first ? ' ' : ',';
      dayJson(x, b + 1, sizeof b - 1);
      chunk.add(b);
    }
    first = false;
  });
  if (!csv) chunk.add("]}");
  chunk.end();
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
  if (hasArg("csv")) {
    chunk.begin("text/csv; charset=utf-8", "pv-monitor-monate.csv");
    chunk.add("Monat;Sonne kWh;Verbrauch kWh;Bezug kWh;Einspeisung kWh;Akku geladen kWh;Akku geliefert kWh;Tage;Autarkie %\n");
    for (const auto& m : months) {
      char b[200];
      snprintf(b, sizeof b, "%04lu-%02lu;%.1f;%.1f;%.1f;%.1f;%.1f;%.1f;%u;%d\n", static_cast<unsigned long>(m.key / 100),
               static_cast<unsigned long>(m.key % 100), m.sunWh / 1000, m.houseWh / 1000, m.importWh / 1000,
               m.exportWh / 1000, m.battInWh / 1000, m.battOutWh / 1000, m.days, pv::autarkyPct(m.houseWh, m.importWh));
      sendCsvLine(b);
    }
    chunk.end();
    return;
  }
  chunk.begin("application/json");
  chunk.add("{\"months\":[");
  for (size_t i = 0; i < months.size(); ++i) {
    char b[300];
    b[0] = i ? ',' : ' ';
    periodJson(months[i], b + 1, sizeof b - 1);
    chunk.add(b);
  }
  chunk.add("],\"years\":[");
  for (size_t i = 0; i < years.size(); ++i) {
    char b[300];
    b[0] = i ? ',' : ' ';
    periodJson(years[i], b + 1, sizeof b - 1);
    chunk.add(b);
  }
  chunk.add("]}");
  chunk.end();
}

// Sicherheitsnetz: Fehlt mitten in einer Anfrage der Speicher (std::bad_alloc), wird nur diese Anfrage
// abgebrochen und die Verbindung geschlossen – nie das ganze Gerät (bis 0.9.8: Absturz, siehe E10)
void webOutOfMemory(httpd_req_t* r) {
  closeAfter = true;
  sendBuf.discard();
  static uint32_t n = 0;
  if (n++ % 20 == 0)
    LOGW("web", "Zu wenig Speicher: Anfrage %.40s abgebrochen (frei %u, Block %u)", r->uri,
         static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
}

// Jede Anfrage ins ausführliche Protokoll (Debug); die häufige Statusabfrage nur, wenn sie langsam war
void webTrace(httpd_req_t* r, uint32_t ms) {
  if (ms < 300 && (strncmp(r->uri, "/api/status", 11) == 0 || strncmp(r->uri, "/api/session", 12) == 0)) return;
  char u[48];
  size_t i = 0;
  for (; r->uri[i] && r->uri[i] != '?' && i < sizeof u - 1; ++i) u[i] = r->uri[i];  // ohne Abfrageteil
  u[i] = 0;
  LOGD("web", "%s %s %u ms%s", http_method_str(static_cast<enum http_method>(r->method)), u,
       static_cast<unsigned>(ms), closeAfter ? " (Verbindung geschlossen)" : "");
}

// Abgesicherten Modus beenden: Fehlstartzähler löschen, normal neu starten
void handleSafeExit() {
  if (!guard(true)) return;
  LOGW("sys", "Abgesicherter Modus: normaler Neustart auf Wunsch");
  sendMsg(200, "Neustart im Normalbetrieb ...");
  safeModeExit();
}

void handleReboot() {
  if (!guard(true)) return;
  sendMsg(200, "Neustart ...");
  StateLock l;
  g.reqReboot = true;
}

void handleLedTest() {
  if (!guard(true)) return;
  JsonDocument in;
  bool hasBody = R->content_len > 0 && parseBody(in);
  {
    StateLock l;
    g.ledTestUntil = nowMs() + 5000;
    g.ledTestPattern = 4;
    if (hasBody && in["pattern"].is<int>()) {
      int p = in["pattern"].as<int>();
      if (p >= 1 && p < pv::kLedPatterns) g.ledTestPattern = static_cast<uint8_t>(p);
    }
  }
  sendMsg(200, "LED zeigt das Muster jetzt 5 Sekunden.");
}

// Display-Seite aus dem Webinterface weiterblättern (Pfeile am Display-Spiegel)
void handlePage() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  int dir = in["dir"] | 0;
  if (dir == 0) {  // Automatik fortsetzen: immer erlaubt
    g.webPageCmd = 2;
    return sendMsg(200, "ok");
  }
  bool allowed;
  {
    StateLock l;
    allowed = g.cfg.webPageNav;
  }
  if (!allowed) return sendMsg(403, "Blättern im Webinterface ist ausgeschaltet (Einstellungen → Anzeige)");
  if (dir != 1 && dir != -1) return sendMsg(400, "Ungültige Richtung");
  g.webPageCmd = static_cast<int8_t>(dir);
  sendMsg(200, "ok");
}

// Simulation („Freies Spiel“, Experte): an, ändern, aus. Nur im Arbeitsspeicher (app_state.h).
void handleSim() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in)) return sendMsg(400, "Ungültige Anfrage");
  if (!(in["on"] | false)) {
    simStop("Webinterface");
    return sendMsg(200, "Simulation aus. Simulierte Werte und Aufzeichnungen sind verworfen, echte Werte kommen wieder.");
  }
  int sc = in["scenario"] | 0;
  if (sc < 0 || sc >= pv::kSimScenarios) return sendMsg(400, "Unbekanntes Szenario");
  int speed = in["speed"] | 1;
  int off = in["autoOffMin"] | 60;
  int start = in["startMin"] | -1;
  if (off < 0 || off > 1440) return sendMsg(400, "Selbstabschaltung: 0 bis 1440 Minuten");
  if (!simStart(static_cast<uint8_t>(sc), static_cast<uint16_t>(speed), static_cast<uint16_t>(off),
                static_cast<int16_t>(start)))
    return sendMsg(503, "Simulation konnte nicht starten (zu wenig freier Speicher) – bitte gleich noch einmal");
  sendMsg(200, "Simulation läuft. Echte Werte werden so lange nicht genommen und nichts gespeichert.");
}

// Aufgezeichnete (echte) Daten löschen. what: "curves", "days", "recent", "all"; confirm: "LOESCHEN"
void handleDataDelete() {
  if (!guard(true)) return;
  JsonDocument in;
  if (!parseBody(in) || strcmp(in["confirm"] | "", "LOESCHEN") != 0) return sendMsg(400, "Bitte bestätigen");
  const char* w = in["what"] | "";
  uint8_t m = 0;
  if (!strcmp(w, "curves")) m = kDelCurves;
  else if (!strcmp(w, "days")) m = kDelDays;
  else if (!strcmp(w, "recent")) m = kDelRecent;
  else if (!strcmp(w, "all")) m = kDelCurves | kDelDays | kDelRecent;
  else if (!strcmp(w, "range")) {
    uint32_t a = in["from"] | 0u, b = in["to"] | 0u;
    auto valid = [](uint32_t d) { return d >= 20200101 && d <= 21001231 && d / 100 % 100 >= 1 && d / 100 % 100 <= 12 && d % 100 >= 1 && d % 100 <= 31; };
    if (!valid(a) || !valid(b) || a > b) return sendMsg(400, "Bitte einen gültigen Zeitraum angeben (von – bis)");
    StateLock l;
    if (g.reqDataDelete) return sendMsg(409, "Es wird gerade schon gelöscht – bitte gleich noch einmal");
    g.delFrom = a;
    g.delTo = b;
    m = kDelRange | kDelRecentRange;
  }
  else return sendMsg(400, "Was soll gelöscht werden?");
  if ((m & (kDelCurves | kDelDays)) && !dlog::available() && m != (kDelCurves | kDelDays | kDelRecent))
    return sendMsg(503, "Datenarchiv nicht verfügbar");
  {
    StateLock l;
    g.reqDataDelete = static_cast<uint8_t>(g.reqDataDelete | m);
  }
  LOGI("web", "Daten löschen angefordert: %s", w);
  sendMsg(200, "Wird gelöscht – in wenigen Sekunden erledigt. Einstellungen bleiben erhalten.");
}

// Zugang zum Einrichtungs-Hotspot für den QR-Zettel (steht auch offen auf dem Display, sobald der Hotspot offen ist)
void handleHotspot() {
  if (!guard(false)) return;
  JsonDocument d;
  {
    StateLock l;
    d["ssid"] = g.apSsid;
    d["pass"] = g.apPass;
  }
  sendJson(200, d);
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
// Die Seite schickt firmware.bin als rohen Rumpf (kein Formular).
void handleUpdate() {
  if (!guard(true)) {
    closeAfter = true;
    return;
  }
  size_t total = R->content_len;
  if (total < 1024 || total > 0x1D0000) {
    closeAfter = true;
    return sendMsg(400, "Datei hat eine unpassende Größe – bitte firmware.bin wählen");
  }
  LOGI("update", "Update gestartet (%u Bytes)", static_cast<unsigned>(total));
  if (!Update.begin(total, U_FLASH)) {
    closeAfter = true;
    char m[80];
    snprintf(m, sizeof m, "Update nicht möglich: %s", Update.errorString());
    return sendMsg(400, m);
  }
  constexpr size_t kBuf = 2048;  // nur während des Updates belegt
  std::unique_ptr<uint8_t[]> hold(new (std::nothrow) uint8_t[kBuf]);
  if (!hold) {
    Update.abort();
    closeAfter = true;
    return sendMsg(503, "Zu wenig freier Speicher für das Update – bitte neu starten und noch einmal versuchen");
  }
  uint8_t* buf = hold.get();
  size_t left = total;
  int timeouts = 0;
  const char* err = nullptr;
  while (left) {
    int r = httpd_req_recv(R, reinterpret_cast<char*>(buf), left < kBuf ? left : kBuf);
    if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts < 5) continue;
    if (r <= 0) {
      err = "Übertragung abgebrochen";
      break;
    }
    timeouts = 0;
    g.hbWeb = nowMs();
    if (Update.write(buf, r) != static_cast<size_t>(r)) {
      err = "Schreibfehler";
      break;
    }
    left -= r;
  }
  char m[96];
  if (err) {
    Update.abort();
    closeAfter = true;
    snprintf(m, sizeof m, "%s: %s", err, Update.errorString());
    LOGW("update", "%s", m);
    return sendMsg(400, m);
  }
  if (!Update.end(true)) {  // prüft Größe, Magic und SHA-256 des Abbilds
    snprintf(m, sizeof m, "Datei ungültig: %s", Update.errorString());
    LOGW("update", "%s", m);
    return sendMsg(400, m);
  }
  LOGI("update", "Update gespeichert - Neustart. Startet die neue Version nicht sauber, kommt die alte zurück.");
  sendMsg(200, "Update erfolgreich. Das Gerät startet neu (ca. 20 s).");
  StateLock l;
  g.reqReboot = true;
}

// Captive Portal: fremde Hostnamen auf die Einrichtungsseite umleiten
esp_err_t notFound(httpd_req_t* r, httpd_err_code_t) {
  Scope sc(r);
  char host[96] = "";
  getHeader("Host", host, sizeof host);
  bool ap;
  {
    StateLock l;
    ap = g.apActive;
  }
  if (ap && host[0] && strcmp(host, "192.168.4.1") != 0 && !strstr(host, "pvmonitor")) {
    httpd_resp_set_status(r, "302 Found");
    httpd_resp_set_hdr(r, "Location", "http://192.168.4.1/");
    httpd_resp_send(r, nullptr, 0);
    return sc.finish();
  }
  sendRaw(404, "text/plain", "Nicht gefunden", 14);
  return sc.finish();
}

void on(const char* uri, httpd_method_t method, esp_err_t (*fn)(httpd_req_t*)) {
  httpd_uri_t u = {};
  u.uri = uri;
  u.method = method;
  u.handler = fn;
  if (httpd_register_uri_handler(srv, &u) != ESP_OK) LOGE("web", "Adresse %s nicht registriert", uri);
}

#define H(fn)                          \
  [](httpd_req_t* r) -> esp_err_t {    \
    Scope sc(r);                       \
    g.hbWeb = nowMs();                 \
    diag::mark(diag::kWeb, r->uri);    \
    uint32_t t0_ = millis();           \
    try {                              \
      fn();                            \
    } catch (...) {                    \
      webOutOfMemory(r);               \
    }                                  \
    esp_err_t res_ = sc.finish();      \
    g.hbWeb = nowMs();                 \
    webTrace(r, millis() - t0_);       \
    diag::mark(diag::kWeb, "frei");    \
    return res_;                       \
  }

}  // namespace

void webHashPassword(const char* pass, const char* salt, char out[65]) {
  uint8_t key[32];
  mbedtls_pkcs5_pbkdf2_hmac_ext(MBEDTLS_MD_SHA256, reinterpret_cast<const unsigned char*>(pass), strlen(pass),
                                reinterpret_cast<const unsigned char*>(salt), strlen(salt), 10000, sizeof key, key);
  pv::toHex(key, sizeof key, out);
  memset(key, 0, sizeof key);
}

void webHeartbeat() {
  if (!srv) return webBegin();  // Start war nicht möglich (Speicher): alle 10 s erneut versuchen
  // Läuft in der Server-Aufgabe, über denselben Weg wie jede Anfrage: hängt sie oder fehlt lwIP der Speicher, bleibt
  // das Lebenszeichen aus. Belegt keine Verbindung.
  httpd_queue_work(srv, [](void*) { g.hbWeb = nowMs(); }, nullptr);
}

void webBegin() {
  if (!job.m) job.m = xSemaphoreCreateMutex();
  // Hilfsaufgabe "webjob" entsteht erst mit einem Auftrag (jobLaunch)

  httpd_config_t c = HTTPD_DEFAULT_CONFIG();
  c.server_port = 80;
  c.max_uri_handlers = 48;
  c.max_open_sockets = 4;  // je offene Verbindung kann lwIP bis 5,7 KB Sendepuffer belegen (0.9.10: 6 -> 4)     // Handy + PC + ... (LWIP: 16 Sockets insgesamt, MQTT/Shelly brauchen auch welche)
  c.lru_purge_enable = true;  // bei Bedarf älteste Verbindung schließen statt neue abzuweisen
  c.recv_wait_timeout = 5;
  c.send_wait_timeout = 5;
  c.stack_size = 8192;  // gemessen 0.9.22 nach 22 h: nur 1,8 KB von 7 KB frei
  c.open_fn = onOpen;
  c.task_priority = 2;
  c.keep_alive_enable = true;  // tote Verbindungen (Handy weg) nach ~15 s erkennen
  c.keep_alive_idle = 5;
  c.keep_alive_interval = 5;
  c.keep_alive_count = 3;
  if (httpd_start(&srv, &c) != ESP_OK) {
    LOGE("web", "Webserver startet nicht");
    srv = nullptr;
    return;
  }
  on("/", HTTP_GET, H(handleIndex));
  on("/icon.png", HTTP_GET, H(handleIcon));
  // Typische Prüfadressen der Handys für das Captive Portal
  for (const char* p : {"/generate_204", "/gen_204", "/hotspot-detect.html", "/connecttest.txt", "/ncsi.txt"})
    on(p, HTTP_GET, H(handleIndex));
  on("/api/session", HTTP_GET, H(handleSession));
  on("/api/login", HTTP_POST, H(handleLogin));
  on("/api/logout", HTTP_POST, H(handleLogout));
  on("/api/logout-all", HTTP_POST, H(handleLogoutAll));
  on("/api/password", HTTP_POST, H(handleSetPassword));
  on("/api/status", HTTP_GET, H(handleStatus));
  on("/api/config", HTTP_GET, H(handleGetConfig));
  on("/api/config", HTTP_POST, H(handlePostConfig));
  on("/api/wifi/scan", HTTP_GET, H(handleScan));
  on("/api/ecoflow/test", HTTP_POST, H(handleEcoflowTest));
  on("/api/shelly/discover", HTTP_GET, H(handleShellyDiscover));
  on("/api/shelly/test", HTTP_POST, H(handleShellyTestStart));
  on("/api/shelly/test", HTTP_GET, H(handleShellyTestResult));
  on("/api/log", HTTP_GET, H(handleLog));
  on("/api/trace", HTTP_GET, H(handleTraceGet));
  on("/api/trace", HTTP_POST, H(handleTraceSet));
  on("/api/backup", HTTP_GET, H(handleBackup));
  on("/api/restore", HTTP_POST, H(handleRestore));
  on("/api/archive/backup", HTTP_GET, H(handleArchiveBackup));
  on("/api/archive/restore", HTTP_POST, H(handleArchiveRestore));
  on("/api/history", HTTP_GET, H(handleHistory));
  on("/api/history.csv", HTTP_GET, H(handleHistoryCsv));
  on("/api/log/info", HTTP_GET, H(handleLogInfo));
  on("/api/log/curves", HTTP_GET, H(handleLogCurves));
  on("/api/log/curve", HTTP_GET, H(handleLogCurve));
  on("/api/log/days", HTTP_GET, H(handleLogDays));
  on("/api/log/periods", HTTP_GET, H(handleLogPeriods));
  on("/api/reboot", HTTP_POST, H(handleReboot));
  on("/api/safe/exit", HTTP_POST, H(handleSafeExit));
  on("/api/led/test", HTTP_POST, H(handleLedTest));
  on("/api/page", HTTP_POST, H(handlePage));
  on("/api/factory", HTTP_POST, H(handleFactory));
  on("/api/hotspot", HTTP_GET, H(handleHotspot));
  on("/api/sim", HTTP_POST, H(handleSim));
  on("/api/data/delete", HTTP_POST, H(handleDataDelete));
  on("/api/update", HTTP_POST, H(handleUpdate));
  httpd_register_err_handler(srv, HTTPD_404_NOT_FOUND, notFound);
  g.hbWeb = nowMs();
  LOGI("web", "Webserver bereit (bis zu %u Verbindungen)", static_cast<unsigned>(c.max_open_sockets));
}
