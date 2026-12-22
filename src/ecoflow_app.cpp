// EcoFlow über den (inoffiziellen) App-Zugang:
//   1. POST https://<host>/auth/login            (E-Mail, Passwort base64)
//   2. GET  https://<host>/iot-auth/app/certification?userId=..  -> MQTT-Zugang
//   3. MQTT über TLS, Abo /app/device/property/<SN> und .../get_reply
//   4. Einzige Sendung: Datenanforderung auf .../thing/property/get
// Ablauf wie in tolwi/hassio-ecoflow-cloud und foxthefox/ioBroker.ecoflow-mqtt.
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <PubSubClient.h>
#include <esp_random.h>
#include <mbedtls/base64.h>

#include "api_parsers.h"
#include "config_store.h"
#include "control.h"
#include "diag.h"
#include "ecoflow_source.h"
#include "logger.h"
#include "tls_bundle.h"

namespace {

// Größte gemessene EcoFlow-Nachricht (Stream Ultra, Dezember 2026): 1854 Bytes. 4 KB lassen gut das Doppelte
// zu; die Diagnose zeigt die größte Nachricht weiter an (efMaxMsg). Größere würde PubSubClient verwerfen.
constexpr size_t kMqttBuffer = 4096;
// Login-Sperre überlebt das Neuerzeugen der Quelle; Reset nur bei neuen Zugangsdaten
pv::AuthGuard g_auth;
uint32_t g_authCredHash = 0;
EcoflowSource* g_active = nullptr;

uint32_t hashStr(const char* a, const char* b) {
  uint32_t h = 2166136261u;
  for (const char* p = a; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
  h = (h ^ 0xFF) * 16777619u;
  for (const char* p = b; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
  return h;
}

float rnd01() { return (esp_random() & 0xFFFF) / 65536.0f; }

// Solange eine TLS-Verbindung aufgebaut wird: Shelly-Abfragen pausieren (Speicherspitze klein halten)
struct TlsBusy {
  explicit TlsBusy(const char* what) {
    diag::reserveRelease();
    g.efTlsBusy = true;
    diag::mark(diag::kEf, what);
  }
  ~TlsBusy() { g.efTlsBusy = false; }
};

// Vor jedem TLS-Aufbau: genug zusammenhängender Arbeitsspeicher? Sonst gar nicht erst versuchen
// (ein Aufbau mit zu wenig Speicher scheitert sicher und belastet das Gerät unnötig).
bool tlsMemoryOk(const char* step) {
  diag::reserveRelease();  // die Reserve ist genau für diesen Moment da
  uint32_t f, b;
  if (diag::tlsHeapOk(&f, &b)) return true;
  static uint32_t n = 0;
  if ((n++ % 10) == 0)
    LOGW("ecoflw", "%s verschoben: zu wenig freier Speicher (frei %u, Block %u)", step, static_cast<unsigned>(f),
         static_cast<unsigned>(b));
  char d[72];
  snprintf(d, sizeof d, "Warte auf freien Speicher (frei %u KB, Block %u KB)", static_cast<unsigned>(f / 1024),
           static_cast<unsigned>(b / 1024));
  efSetState(SrcState::Error, d);
  return false;
}

class AppSource : public EcoflowSource {
 public:
  AppSource() : mqtt_(tls_), loginBackoff_(10000, 30UL * 60UL * 1000UL), mqttBackoff_(5000, 10UL * 60UL * 1000UL) {
    g_active = this;
  }
  ~AppSource() override {
    stop();
    diag::reserveRelease();
    g_active = nullptr;
    cred_ = pv::MqttCredentials();
  }
  const char* name() const override { return "EcoFlow App-Zugang (MQTT)"; }

  void stop() override {
    if (mqtt_.connected()) mqtt_.disconnect();
    tls_.stop();
  }

  void loop(const pv::Settings& cfg) override {
    uint32_t ch = hashStr(cfg.efEmail, cfg.efPassword);
    if (ch != g_authCredHash) {
      g_authCredHash = ch;
      g_auth.credentialsChanged();
    }
    if (!cfg.ecoflowConfigured()) {
      efSetState(SrcState::Off, "Zugangsdaten fehlen");
      vTaskDelay(pdMS_TO_TICKS(1000));
      return;
    }
    if (!wifiUp()) {
      if (mqtt_.connected()) mqtt_.disconnect();
      pv::RecoveryInput off;  // Zeit ohne WLAN nicht als „Netzwerk hängt“ zählen
      off.nowMs = nowMs();
      policy_.step(off);
      vTaskDelay(pdMS_TO_TICKS(500));
      return;
    }
    if (!mqtt_.connected()) diag::reserveTake();  // ohne offene TLS-Verbindung Platz freihalten
    uint64_t now = nowMs();
    supervise(cfg, now);  // Überwachung läuft auch ohne Verbindung (Neustart als letzte Rettung)
    if (!g_auth.mayTry(now)) {
      efSetState(SrcState::AuthError, "Login abgelehnt - Passwort prüfen");
      vTaskDelay(pdMS_TO_TICKS(1000));
      return;
    }
    if (!loggedIn_) {
      if (now < nextLoginMs_) return;
      doLogin(cfg);
      return;
    }
    if (!mqtt_.connected()) {
      if (now < nextMqttMs_) return;
      doConnect(cfg);
      return;
    }
    mqtt_.loop();
  }

 private:
  // ------------------------------------------------------------ Login
  void doLogin(const pv::Settings& cfg) {
    efSetState(SrcState::Connecting, "Anmeldung bei EcoFlow");
    if (mqtt_.connected()) mqtt_.disconnect();
    tls_.stop();  // Speicher für die HTTPS-Verbindung freigeben
    uint64_t now = nowMs();
    if (!tlsMemoryOk("Anmeldung")) {
      nextLoginMs_ = now + 30000;
      return;
    }
    {
      StateLock l;
      g.ef.logins++;
    }
    pv::AppLoginResult* lr = new (std::nothrow) pv::AppLoginResult();
    if (!lr) {
      nextLoginMs_ = now + 30000;
      return;
    }
    int http = 0, tlsErr = 0;
    String body;
    {
      TlsBusy busy("Anmeldung (HTTPS)");
      body = httpsLogin(cfg, http, tlsErr);
    }
    diag::mark(diag::kEf, "Anmeldung auswerten");
    {
      StateLock l;
      g.ef.lastHttp = http;
    }
    if (http == 200) pv::parseAppLogin(body.c_str(), body.length(), *lr);
    body = String();  // Antwort mit Token sofort verwerfen
    // HTTP 401 ist eine Ablehnung; 429/5xx und Zeitüberschreitung nur vorübergehend (kein Zählen)
    if (http == 401) {
      lr->status = pv::ApiStatus::AuthRejected;
      if (!lr->code[0]) strcpy(lr->code, "401");
    }
    if ((http == 200 || http == 401) && lr->status == pv::ApiStatus::AuthRejected) {
      g_auth.rejected(now);
      LOGW("ecoflw", "Login abgelehnt (Code %s), Versuch %u von 3", lr->code, g_auth.fails());
      efSetState(SrcState::AuthError, "Login abgelehnt - Passwort prüfen");
      nextLoginMs_ = now + 60000;
      delete lr;
      return;
    }
    if (http != 200 || lr->status != pv::ApiStatus::Ok) {
      uint32_t wait = loginBackoff_.next(rnd01());
      char why[56], d[72];
      if (http <= 0) {
        diag::httpsFailText(http, tlsErr, why, sizeof why);
        snprintf(d, sizeof d, "Nicht erreichbar: %s", why);
      } else {
        snprintf(why, sizeof why, "HTTP %d", http);
        snprintf(d, sizeof d, "EcoFlow-Server antwortet fehlerhaft (HTTP %d)", http);
      }
      LOGW("ecoflw", "Login fehlgeschlagen: %s (HTTP %d, TLS %d), frei %u, Block %u, neu in %us", why, http, tlsErr,
           static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()),
           static_cast<unsigned>(wait / 1000));
      efSetState(SrcState::Error, d);
      nextLoginMs_ = now + wait;
      delete lr;
      return;
    }
    logAddSecret(lr->token);
    strncpy(userId_, lr->userId, sizeof userId_ - 1);
    // MQTT-Zugang holen
    String cert;
    {
      TlsBusy busy("MQTT-Zugang holen (HTTPS)");
      cert = httpsGetCert(cfg, lr->token, http, tlsErr);
    }
    diag::mark(diag::kEf, "MQTT-Zugang auswerten");
    memset(lr->token, 0, sizeof lr->token);
    delete lr;
    pv::ApiStatus st = http == 200 ? pv::parseMqttCertification(cert.c_str(), cert.length(), cred_) : pv::ApiStatus::Error;
    cert = String();
    if (st != pv::ApiStatus::Ok) {
      uint32_t wait = loginBackoff_.next(rnd01());
      char why[56], d[72];
      if (http <= 0) diag::httpsFailText(http, tlsErr, why, sizeof why);
      else snprintf(why, sizeof why, "HTTP %d", http);
      LOGW("ecoflw", "MQTT-Zugang nicht erhalten: %s (TLS %d)", why, tlsErr);
      snprintf(d, sizeof d, "MQTT-Zugang nicht erhalten: %s", why);
      efSetState(SrcState::Error, d);
      nextLoginMs_ = now + wait;
      return;
    }
    logAddSecret(cred_.pass);
    g_auth.success();
    loginBackoff_.reset();
    loggedIn_ = true;
    nextMqttMs_ = 0;
    {
      StateLock l;
      g.ef.lastTransportOkMs = nowMs();
    }
    LOGI("ecoflw", "Angemeldet, MQTT-Server %s:%u", cred_.host, cred_.port);
  }

  String httpsLogin(const pv::Settings& cfg, int& http, int& tlsErr) {
    NetworkClientSecure c;
    tls::attachBundle(c);
    c.setTimeout(10);
    HTTPClient h;
    h.setConnectTimeout(8000);
    h.setTimeout(10000);
    char url[96];
    snprintf(url, sizeof url, "https://%s/auth/login", cfg.efApiHost);
    if (!h.begin(c, url)) {
      http = -1;
      tlsErr = -1;
      return String();
    }
    h.addHeader("Content-Type", "application/json");
    h.addHeader("lang", "en_US");
    // Passwort base64 (so erwartet es der App-Zugang)
    unsigned char b64[160];
    size_t olen = 0;
    mbedtls_base64_encode(b64, sizeof b64, &olen, reinterpret_cast<const unsigned char*>(cfg.efPassword),
                          strlen(cfg.efPassword));
    b64[olen < sizeof b64 ? olen : sizeof b64 - 1] = 0;
    JsonDocument d;
    d["email"] = cfg.efEmail;
    d["password"] = reinterpret_cast<const char*>(b64);
    d["scene"] = "IOT_APP";
    d["userType"] = "ECOFLOW";
    String body;
    serializeJson(d, body);
    memset(b64, 0, sizeof b64);
    d.clear();
    http = h.POST(body);
    for (size_t i = 0; i < body.length(); ++i) body.setCharAt(i, ' ');
    String resp = http > 0 ? h.getString() : String();
    h.end();
    char e[4];
    tlsErr = c.lastError(e, sizeof e);  // Fehlercode des Verbindungsaufbaus (0 = Name nicht aufgelöst)
    return resp;
  }

  String httpsGetCert(const pv::Settings& cfg, const char* token, int& http, int& tlsErr) {
    NetworkClientSecure c;
    tls::attachBundle(c);
    c.setTimeout(10);
    HTTPClient h;
    h.setConnectTimeout(8000);
    h.setTimeout(10000);
    char url[128];
    snprintf(url, sizeof url, "https://%s/iot-auth/app/certification?userId=%s", cfg.efApiHost, userId_);
    if (!h.begin(c, url)) {
      http = -1;
      tlsErr = -1;
      return String();
    }
    String auth = String("Bearer ") + token;
    h.addHeader("Authorization", auth);
    h.addHeader("lang", "en_US");
    http = h.GET();
    String resp = http > 0 ? h.getString() : String();
    h.end();
    char e[4];
    tlsErr = c.lastError(e, sizeof e);
    return resp;
  }

  // ------------------------------------------------------------ MQTT
  void ensureClientId() {
    if (clientId_[0]) return;
    char stored[96];
    char suffix[40];
    snprintf(suffix, sizeof suffix, "_%s", userId_);
    if (store::loadClientId(stored, sizeof stored)) {
      size_t n = strlen(stored), m = strlen(suffix);
      if (n > m && strcmp(stored + n - m, suffix) == 0) {  // gehört zu diesem Konto
        strcpy(clientId_, stored);
        return;
      }
    }
    // ANDROID_<UUID>_<userId> (Format wie die App/HA-Integration)
    uint8_t r[16];
    esp_fill_random(r, sizeof r);
    snprintf(clientId_, sizeof clientId_,
             "ANDROID_%02X%02X%02X%02X-%02X%02X-4%01X%02X-%01X%01X%02X-%02X%02X%02X%02X%02X%02X_%s", r[0], r[1], r[2], r[3],
             r[4], r[5], r[6] & 0x0F, r[7], 8 | (r[8] & 3), r[8] >> 4, r[9], r[10], r[11], r[12], r[13], r[14], r[15],
             userId_);
    store::saveClientId(clientId_);
    LOGI("ecoflw", "Neue MQTT-Client-ID erzeugt und gespeichert");
  }

  void doConnect(const pv::Settings& cfg) {
    if (!tlsMemoryOk("MQTT-Verbindung")) {
      nextMqttMs_ = nowMs() + 30000;
      return;
    }
    efSetState(SrcState::Connecting, "Verbinde mit EcoFlow-MQTT");
    ensureClientId();
    tls::attachBundle(tls_);
    tls_.setTimeout(15);
    mqtt_.setServer(cred_.host, cred_.port);
    mqtt_.setBufferSize(kMqttBuffer);
    mqtt_.setKeepAlive(60);
    mqtt_.setSocketTimeout(10);
    mqtt_.setCallback([this](char* topic, uint8_t* payload, unsigned int len) { onMessage(topic, payload, len); });
    {
      StateLock l;
      g.ef.reconnects++;
    }
    uint64_t now = nowMs();
    bool ok;
    {
      TlsBusy busy("MQTT verbinden (TLS)");
      ok = mqtt_.connect(clientId_, cred_.user, cred_.pass);
    }
    if (!ok) {
      int rc = mqtt_.state();
      char e[4];
      int tlsErr = tls_.lastError(e, sizeof e);
      uint32_t wait = mqttBackoff_.next(rnd01());
      LOGW("ecoflw", "MQTT-Verbindung fehlgeschlagen (rc=%d, TLS %d), frei %u, Block %u, neu in %us", rc, tlsErr,
           static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()),
           static_cast<unsigned>(wait / 1000));
      diag::mark(diag::kEf, "MQTT wartet auf neuen Versuch");
      tls_.stop();
      nextMqttMs_ = now + wait;
      if (rc == MQTT_CONNECT_BAD_CREDENTIALS || rc == MQTT_CONNECT_UNAUTHORIZED) {
        loggedIn_ = false;  // Zugang evtl. abgelaufen -> neu anmelden (mit Login-Backoff)
        nextLoginMs_ = now + wait;
      }
      char why[56] = "", d[72];
      if (rc == MQTT_CONNECT_FAILED) diag::httpsFailText(HTTPC_ERROR_CONNECTION_REFUSED, tlsErr, why, sizeof why);
      else snprintf(why, sizeof why, "Server lehnt ab (rc=%d)", rc);
      snprintf(d, sizeof d, "MQTT-Verbindung fehlgeschlagen: %s", why);
      efSetState(SrcState::Error, d);
      return;
    }
    diag::mark(diag::kEf, "MQTT verbunden");
    mqttBackoff_.reset();
    snprintf(dataTopic_, sizeof dataTopic_, "/app/device/property/%s", cfg.efSn);
    snprintf(getTopic_, sizeof getTopic_, "/app/%s/%s/thing/property/get", userId_, cfg.efSn);
    snprintf(getReplyTopic_, sizeof getReplyTopic_, "/app/%s/%s/thing/property/get_reply", userId_, cfg.efSn);
    bool subOk = mqtt_.subscribe(dataTopic_, 0) && mqtt_.subscribe(getReplyTopic_, 0);
    LOGI("ecoflw", "MQTT verbunden, Abo %s", subOk ? "ok" : "FEHLER");
    connectedAt_ = now;
    {
      StateLock l;
      g.ef.lastTransportOkMs = now;
      g.ef.state = SrcState::NoData;
      strcpy(g.ef.detail, "verbunden, warte auf Daten");
    }
    policy_ = pv::RecoveryPolicy();
    requestData();
  }

  void requestData() {
    uint8_t buf[64];
    size_t n = pv::buildLatestQuotasRequest(buf, sizeof buf, esp_random() & 0x7FFFFFFF);
    if (n && mqtt_.connected()) {
      mqtt_.publish(getTopic_, buf, n, false);
      LOGD("ecoflw", "Daten angefordert");
    }
  }

  void onMessage(char* topic, uint8_t* payload, unsigned int len) {
    diag::mark(diag::kEf, "Nachricht auswerten");
    {
      StateLock l;
      if (len > g.efMaxMsg) g.efMaxMsg = len;
    }
    // Ins ausführliche Protokoll: jede 20. Nachricht und jede nach einer Pause über 15 s (die Zahl steht in der
    // Zustandsaufnahme), damit 30 min in die Datei passen
    {
      static uint32_t n = 0;
      static uint32_t lastMs = 0;
      uint32_t t = millis();
      if (n++ % 20 == 0 || t - lastMs > 15000)
        LOGD("ecoflw", "MQTT %u Bytes (%s)%s", len, strstr(topic, "get_reply") ? "Antwort" : "Meldung",
             lastMs && t - lastMs > 15000 ? " nach Pause" : "");
      lastMs = t;
    }
    pv::EcoflowParseResult* r = new (std::nothrow) pv::EcoflowParseResult();
    if (!r) return;
    // get_reply kann JSON sein (andere Geräte) -> nur Protobuf auswerten
    if (len > 0 && payload[0] == '{') {
      delete r;
      diag::mark(diag::kEf, "MQTT verbunden");
      return;
    }
    pv::parseEcoflowPayload(payload, len, *r);
    if (r->malformed) {
      static uint32_t n = 0;
      if ((n++ % 50) == 0) LOGW("ecoflw", "Unlesbare Nachricht verworfen (%u Bytes, Thema %s)", len, topic);
    } else if (r->unknownFrames && !r->count) {
      LOGD("ecoflw", "Unbekannter Rahmen cmd %d/%d", r->lastCmdFunc, r->lastCmdId);
    }
    efApplyUpdates(*r);
    if (r->count > 0) policy_.dataReceived();
    if (r->offlineHint) LOGI("ecoflw", "Stream meldet sich offline");
    delete r;
    diag::mark(diag::kEf, "MQTT verbunden");
  }

  void supervise(const pv::Settings& cfg, uint64_t now) {
    if (now - lastSuperviseMs_ < 1000) return;
    lastSuperviseMs_ = now;
    pv::RecoveryInput in;
    bool localOk;
    {
      StateLock l;
      in.lastDataMs = g.ef.lastDataMs;
      in.deviceReportedOffline = g.ef.deviceOffline;
      in.lastTransportOkMs = g.ef.lastTransportOkMs;
      localOk = g.shelly.lastDataMs && ageMs(now, g.shelly.lastDataMs) < 120000;
      if (mqtt_.connected() && !g.ef.lastDataMs && now - connectedAt_ > 300000) {
        g.ef.state = g.ef.deviceOffline ? SrcState::DeviceOffline : SrcState::NoData;
        strcpy(g.ef.detail, g.ef.deviceOffline ? "Speicher offline" : "keine Daten - Seriennummer prüfen");
      } else if (g.ef.deviceOffline && mqtt_.connected()) {
        g.ef.state = SrcState::DeviceOffline;
        strcpy(g.ef.detail, "Speicher offline");
      }
    }
    in.nowMs = now;
    in.wifiUp = true;
    in.authLocked = !g_auth.mayTry(now);  // falsches Passwort heilt kein Neustart
    in.connected = mqtt_.connected();
    in.localNetOk = localOk;
    // Verbindung als Transport-Erfolg werten, solange MQTT steht
    if (in.connected) {
      StateLock l;
      g.ef.lastTransportOkMs = now;
      in.lastTransportOkMs = now;
    }
    switch (policy_.step(in)) {
      case pv::RecoveryAction::RequestData:
        LOGD("ecoflw", "60 s ohne Daten: neu angefordert");
        {
          StateLock l;
          g.netStats.efAsk++;
        }
        requestData();
        break;
      case pv::RecoveryAction::ReconnectMqtt:
        LOGW("ecoflw", "3 min ohne Daten: MQTT neu verbinden");
        mqtt_.disconnect();
        tls_.stop();
        nextMqttMs_ = 0;
        break;
      case pv::RecoveryAction::Relogin:
        LOGW("ecoflw", "10 min ohne Daten: neu anmelden");
        loggedIn_ = false;
        nextLoginMs_ = 0;
        break;
      case pv::RecoveryAction::Reboot: {
        LOGE("ecoflw", "Netzwerk hängt seit 60 min: Neustart angefordert");
        StateLock l;
        g.rebootWhy = "60 min keine Netzverbindung (weder EcoFlow noch Shelly)";
        g.reqReboot = true;
        break;
      }
      default: break;
    }
    (void)cfg;
  }

  NetworkClientSecure tls_;
  PubSubClient mqtt_;
  pv::Backoff loginBackoff_, mqttBackoff_;
  pv::RecoveryPolicy policy_;
  pv::MqttCredentials cred_;
  char userId_[32] = "";
  char clientId_[96] = "";
  char dataTopic_[64] = "", getTopic_[96] = "", getReplyTopic_[112] = "";
  bool loggedIn_ = false;
  uint64_t nextLoginMs_ = 0, nextMqttMs_ = 0, connectedAt_ = 0, lastSuperviseMs_ = 0;
};

}  // namespace

EcoflowSource* createAppSource() { return new (std::nothrow) AppSource(); }
