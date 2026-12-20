// EcoFlow über die offizielle Entwickler-API (developer-eu.ecoflow.com).
// Nur lesende Abfragen per HTTPS:
//   GET /iot-open/sign/device/quota/all?sn=<SN>   (alle Werte als JSON)
//   GET /iot-open/sign/device/list                (online-Status)
// Signatur: HMAC-SHA256 über "sn=..&accessKey=..&nonce=..&timestamp=.." (siehe api_parsers.cpp).
// Vorteil: kein Kontopasswort auf dem Gerät, offizielle und stabile Schnittstelle.
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <esp_random.h>

#include "api_parsers.h"
#include "control.h"
#include "diag.h"
#include "ecoflow_source.h"
#include "logger.h"
#include "tls_bundle.h"

namespace {

pv::AuthGuard g_oaAuth;
uint32_t g_oaCredHash = 0;

class OpenApiSource : public EcoflowSource {
 public:
  OpenApiSource() : backoff_(5000, 15UL * 60UL * 1000UL) {}
  const char* name() const override { return "EcoFlow Open API (offiziell)"; }
  void stop() override {
    tls_.stop();
    diag::reserveRelease();
  }

  void loop(const pv::Settings& cfg) override {
    uint32_t h = 2166136261u;
    for (const char* p = cfg.efAccessKey; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
    for (const char* p = cfg.efSecretKey; *p; ++p) h = (h ^ static_cast<uint8_t>(*p)) * 16777619u;
    if (h != g_oaCredHash) {
      g_oaCredHash = h;
      g_oaAuth.credentialsChanged();
    }
    if (!cfg.ecoflowConfigured()) {
      efSetState(SrcState::Off, "Schlüssel oder Seriennummer fehlen");
      vTaskDelay(pdMS_TO_TICKS(1000));
      return;
    }
    if (!wifiUp()) {
      vTaskDelay(pdMS_TO_TICKS(500));
      return;
    }
    if (wallClock() < 1700000000) {  // Signatur braucht die richtige Uhrzeit
      efSetState(SrcState::Connecting, "warte auf Uhrzeit (NTP)");
      vTaskDelay(pdMS_TO_TICKS(1000));
      return;
    }
    uint64_t now = nowMs();
    if (!g_oaAuth.mayTry(now)) {
      efSetState(SrcState::AuthError, "Schlüssel abgelehnt - Access-/Secret-Key prüfen");
      vTaskDelay(pdMS_TO_TICKS(1000));
      return;
    }
    if (!tls_.connected()) diag::reserveTake();
    if (now >= nextListMs_) {
      nextListMs_ = now + 60000;
      pollDeviceList(cfg);
    }
    if (now >= nextQuotaMs_) {
      pollQuota(cfg);
    }
  }

 private:
  bool request(const pv::Settings& cfg, const char* path, const char* params, String& out, int& http) {
    char nonce[8], ts[16], sign[65];
    snprintf(nonce, sizeof nonce, "%06u", static_cast<unsigned>(100000 + esp_random() % 900000));
    snprintf(ts, sizeof ts, "%llu", static_cast<unsigned long long>(wallClock()) * 1000ULL);
    pv::openApiSign(cfg.efAccessKey, cfg.efSecretKey, nonce, ts, params, sign);
    char url[160];
    snprintf(url, sizeof url, "https://%s/iot-open/sign%s%s%s", cfg.efApiHost, path, params[0] ? "?" : "", params);
    if (!tls_.connected()) diag::reserveRelease();  // Reserve genau für den Aufbau freigeben
    if (!tls_.connected() && !diag::tlsHeapOk()) {  // neuer TLS-Aufbau nur mit genug Speicher
      http = kNoMemory;
      return false;
    }
    tls::attachBundle(tls_);
    tls_.setTimeout(10);
    HTTPClient c;
    c.setReuse(true);  // TLS-Verbindung offen halten: spart Handshakes und Speicher-Spitzen
    c.setConnectTimeout(8000);
    c.setTimeout(10000);
    if (!c.begin(tls_, url)) {
      http = -1;
      return false;
    }
    c.addHeader("accessKey", cfg.efAccessKey);
    c.addHeader("nonce", nonce);
    c.addHeader("timestamp", ts);
    c.addHeader("sign", sign);
    bool fresh = !tls_.connected();
    if (fresh) {
      g.efTlsBusy = true;  // Shelly kurz pausieren, solange der TLS-Aufbau Speicher braucht
      diag::mark(diag::kEf, "Open API: TLS-Aufbau");
    }
    http = c.GET();
    g.efTlsBusy = false;
    diag::mark(diag::kEf, "Open API: Abfrage");
    if (http == 200) out = c.getString();
    c.end();
    char e[4];
    lastTlsErr_ = fresh ? tls_.lastError(e, sizeof e) : 0;
    {
      StateLock l;
      g.ef.lastHttp = http;
      if (http > 0) g.ef.lastTransportOkMs = nowMs();
    }
    return http == 200;
  }

  void failed(int http, const char* what) {
    uint32_t wait = backoff_.next((esp_random() & 0xFFFF) / 65536.0f);
    char why[56], d[72];
    if (http == kNoMemory) {
      uint32_t f, b;
      diag::tlsHeapOk(&f, &b);
      wait = 30000;
      snprintf(why, sizeof why, "zu wenig freier Speicher (frei %u KB, Block %u KB)", static_cast<unsigned>(f / 1024),
               static_cast<unsigned>(b / 1024));
      snprintf(d, sizeof d, "Warte auf freien Speicher (frei %u KB, Block %u KB)", static_cast<unsigned>(f / 1024),
               static_cast<unsigned>(b / 1024));
    } else if (http <= 0) {
      diag::httpsFailText(http, lastTlsErr_, why, sizeof why);
      snprintf(d, sizeof d, "Nicht erreichbar: %s", why);
    } else {
      snprintf(why, sizeof why, "HTTP %d", http);
      snprintf(d, sizeof d, "EcoFlow-Server antwortet fehlerhaft (HTTP %d)", http);
    }
    nextQuotaMs_ = nowMs() + wait;
    LOGW("ecoflw", "%s fehlgeschlagen: %s (HTTP %d, TLS %d), neu in %us", what, why, http, lastTlsErr_,
         static_cast<unsigned>(wait / 1000));
    efSetState(SrcState::Error, d);
    tls_.stop();
  }

  void authRejected() {
    g_oaAuth.rejected(nowMs());
    LOGW("ecoflw", "Open API: Schlüssel abgelehnt, Versuch %u von 3", g_oaAuth.fails());
    efSetState(SrcState::AuthError, "Schlüssel abgelehnt - Access-/Secret-Key prüfen");
    nextQuotaMs_ = nowMs() + 60000;
    nextListMs_ = nextQuotaMs_;
  }

  void pollQuota(const pv::Settings& cfg) {
    char params[40];
    snprintf(params, sizeof params, "sn=%s", cfg.efSn);
    String body;
    int http = 0;
    if (!request(cfg, "/device/quota/all", params, body, http)) {
      failed(http, "Werteabfrage");
      return;
    }
    pv::EcoflowParseResult* r = new (std::nothrow) pv::EcoflowParseResult();
    if (!r) return;
    pv::ApiStatus st = pv::parseOpenApiQuota(body.c_str(), body.length(), *r);
    body = String();
    if (st == pv::ApiStatus::AuthRejected) {
      delete r;
      authRejected();
      return;
    }
    if (st != pv::ApiStatus::Ok) {
      StateLock l;
      g.ef.badMessages++;
      delete r;
      failed(http, "Werteabfrage (Antwort)");
      return;
    }
    g_oaAuth.success();
    backoff_.reset();
    if (online_ == 0) {
      // Gerät offline: Cloud liefert zuletzt bekannte Werte -> nicht als aktuell übernehmen
      efSetState(SrcState::DeviceOffline, "Speicher offline");
      StateLock l;
      g.ef.deviceOffline = true;
      g.ef.messages++;
    } else {
      efApplyUpdates(*r);
    }
    delete r;
    nextQuotaMs_ = nowMs() + static_cast<uint32_t>(cfg.openApiPollS) * 1000UL;
  }

  void pollDeviceList(const pv::Settings& cfg) {
    String body;
    int http = 0;
    if (!request(cfg, "/device/list", "", body, http)) return;  // Fehler zeigt die Werteabfrage
    int online = -1;
    pv::ApiStatus st = pv::parseOpenApiDeviceList(body.c_str(), body.length(), cfg.efSn, online);
    if (st == pv::ApiStatus::AuthRejected) {
      authRejected();
      return;
    }
    if (st == pv::ApiStatus::Ok) {
      if (online == -1) {
        efSetState(SrcState::NoData, "Seriennummer nicht im Konto gefunden");
      }
      online_ = online;
    }
  }

  static constexpr int kNoMemory = -1000;  // eigener Code: Aufbau wegen Speichermangel gar nicht versucht
  int lastTlsErr_ = 0;
  NetworkClientSecure tls_;
  pv::Backoff backoff_;
  uint64_t nextQuotaMs_ = 0, nextListMs_ = 0;
  int online_ = -1;
};

}  // namespace

EcoflowSource* createOpenApiSource() { return new (std::nothrow) OpenApiSource(); }
