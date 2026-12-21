#include "net.h"

#include <ArduinoJson.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <esp_random.h>
#include <esp_sntp.h>
#include <esp_wifi.h>
#include <esp_task_wdt.h>

#include "app_state.h"
#include "control.h"
#include "diag.h"
#include "logger.h"
#include "web.h"

// WLAN-Puffer begrenzen (per Linker um den Aufruf in der Arduino-Bibliothek gelegt, siehe platformio.ini): erlaubt sind
// dort je 32 Pakete zu ca. 1,6 KB, zusammen ca. 100 KB bei nur ca. 45 KB freiem Speicher. Staut sich das WLAN, wäre der
// ganze Speicher weg. 16/16 ist eine von Espressif dokumentierte Stufe (ESP-IDF, api-guides/wifi, ESP32-C3).
extern "C" esp_err_t __real_esp_wifi_init(const wifi_init_config_t* c);
extern "C" esp_err_t __wrap_esp_wifi_init(const wifi_init_config_t* c) {
  wifi_init_config_t s = *c;
  if (s.dynamic_rx_buf_num > 16) s.dynamic_rx_buf_num = 16;
  if (s.dynamic_tx_buf_num > 16) s.dynamic_tx_buf_num = 16;
  esp_err_t e = __real_esp_wifi_init(&s);
  if (e == ESP_OK) return e;
  LOGW("wifi", "WLAN-Start mit kleinen Puffern nicht möglich (%s), nehme Standard", esp_err_to_name(e));
  return __real_esp_wifi_init(c);
}

namespace {

DNSServer dns;
bool apUp = false, mdnsUp = false, ntpUp = false;
uint64_t apOpenedMs = 0, lastBeginMs = 0, staLostMs = 0;
pv::Backoff wifiBackoff(5000, 60000);
uint32_t nextBeginDelay = 0;
char curSsid[33] = "";
uint64_t lastResetMs = 0;
volatile uint8_t dropReason = 0;    // letzter Trennungsgrund (wifi_err_reason_t), vom WLAN-Ereignis gesetzt
volatile uint32_t dropCount = 0;

// Echter Verbindungszustand. WiFi.status() allein reicht nicht: Trennt der Router mit Grund 2 („Anmeldung abgelaufen“),
// ändert Arduino (STA.cpp, _onStaArduinoEvent) den Status nicht – er bleibt „verbunden“, obwohl nichts mehr geht. Bis
// 0.9.20 wurde deshalb nie neu verbunden: Webinterface tot, Shelly E05, Anzeige läuft weiter.
bool linkUp() { return WiFi.status() == WL_CONNECTED && WiFi.STA.connected() && WiFi.STA.hasIP(); }
const IPAddress kApIp(192, 168, 4, 1);

void makeApCredentials() {
  StateLock l;
  if (g.apSsid[0]) return;
  uint8_t mac[6];
  WiFi.macAddress(mac);
  snprintf(g.apSsid, sizeof g.apSsid, "PV-Monitor-%02X%02X", mac[4], mac[5]);
  // gut lesbare Zeichen (keine 0/O/1/l/I)
  const char* chars = "abcdefghjkmnpqrstuvwxyz23456789";
  for (int i = 0; i < 8; ++i) g.apPass[i] = chars[esp_random() % strlen(chars)];
  g.apPass[8] = 0;
}

void openAp(const char* why) {
  if (apUp) {
    apOpenedMs = nowMs();
    return;
  }
  makeApCredentials();
  char ssid[33], pass[17];
  {
    StateLock l;
    strcpy(ssid, g.apSsid);
    strcpy(pass, g.apPass);
  }
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(kApIp, kApIp, IPAddress(255, 255, 255, 0));
  WiFi.softAP(ssid, pass, 6, 0, 2);
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dns.start(53, "*", kApIp);
  apUp = true;
  apOpenedMs = nowMs();
  {
    StateLock l;
    g.apActive = true;
  }
  LOGI("wifi", "Hotspot %s geöffnet (%s)", ssid, why);
}

void closeAp() {
  if (!apUp) return;
  dns.stop();
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  apUp = false;
  {
    StateLock l;
    g.apActive = false;
    g.setupMode = false;
  }
  LOGI("wifi", "Hotspot geschlossen");
}

void startNtp(const pv::Settings& cfg) {
  if (ntpUp) return;
  configTzTime(cfg.tz, cfg.ntpServer, "pool.ntp.org", "time.google.com");
  ntpUp = true;
}

// Sendeleistung anwenden (nach jedem WiFi.begin und bei Änderung)
static uint8_t txApplied = 255;
static void applyTxPower(uint8_t q) {
  wifi_power_t p = q ? static_cast<wifi_power_t>(q) : WIFI_POWER_19_5dBm;
  if (WiFi.setTxPower(p)) {
    if (txApplied != q) LOGI("wifi", "Sendeleistung %.1f dBm%s", static_cast<int>(p) / 4.0, q ? "" : " (Standard)");
    txApplied = q;
  }
}

// WLAN-Treiber stoppen und starten (Gesundheitswächter). Gibt festhängende Puffer frei; die Netzschnittstelle und der
// Webserver bleiben bestehen, die Verbindung baut netLoop() danach neu auf.
static void resetWifi() {
  diag::mark(diag::kNet, "WLAN-Neustart");
  LOGW("wifi", "WLAN-Treiber wird neu gestartet");
  WiFi.disconnect(false, false, 1000);
  esp_wifi_stop();
  vTaskDelay(pdMS_TO_TICKS(200));
  esp_err_t e = esp_wifi_start();
  if (e != ESP_OK) {
    LOGE("wifi", "WLAN startet nicht wieder (%s)", esp_err_to_name(e));
    g.wifiResetFailed = true;
    return;
  }
  vTaskDelay(pdMS_TO_TICKS(200));
  WiFi.setSleep(false);
  curSsid[0] = 0;  // sofort neu verbinden
  lastBeginMs = 0;
  nextBeginDelay = 0;
  wifiBackoff.reset();
}

void netLoop() {
  static pv::Settings cfg;  // 1 KB nicht auf dem Stapel (nur diese Aufgabe)
  diag::mark(diag::kNet, "Einstellungen (Sperre)");
  bool wantAp, setupMode;
  {
    StateLock l;
    cfg = g.cfg;
    wantAp = g.reqOpenAp;
    g.reqOpenAp = false;
    setupMode = g.setupMode;
    if (g.reqWifiReconnect) {
      g.reqWifiReconnect = false;
      curSsid[0] = 0;  // neue Zugangsdaten -> sofort neu verbinden
      lastBeginMs = 0;
      nextBeginDelay = 0;
      wifiBackoff.reset();
    }
  }
  uint64_t now = nowMs();
  // WLAN-Treiber neu starten: auf Wunsch des Gesundheitswächters oder nach 10 min ohne WLAN (alle 30 min). Ein nur
  // wegen des Ausfalls geöffneter Hotspot wird dafür kurz geschlossen, außer jemand benutzt ihn gerade.
  bool lostLong = staLostMs && now - staLostMs > 10 * 60 * 1000UL && now - lastResetMs > 30 * 60 * 1000UL;
  if (g.reqWifiReset || lostLong) {
    g.reqWifiReset = false;
    if (!setupMode && cfg.wifiSsid[0] && (!apUp || WiFi.softAPgetStationNum() == 0)) {
      closeAp();
      resetWifi();
      lastResetMs = now = nowMs();
    }
  }
  bool configured = cfg.wifiSsid[0] != 0;
  diag::mark(diag::kNet, "WLAN-Status");
  bool connected = linkUp();
  {
    static uint32_t seenDrops = 0;
    uint32_t d = dropCount;
    if (d != seenDrops) {
      // Eigene Versuche während eines Ausfalls (z. B. Router aus) nicht jedes Mal melden
      static uint64_t lastLog = 0;
      if (g.staConnected || !lastLog || now - lastLog > 10 * 60 * 1000UL) {
        lastLog = now;
        LOGW("wifi", "WLAN getrennt, Grund %u%s", static_cast<unsigned>(dropReason),
             WiFi.status() == WL_CONNECTED && !connected ? " (Status blieb auf verbunden)" : "");
      }
      seenDrops = d;
    }
  }

  if (wantAp) {
    StateLock l;
    g.setupMode = true;
    setupMode = true;
  }
  diag::mark(diag::kNet, "Hotspot prüfen");
  if (!configured || setupMode) openAp(configured ? "Taster" : "Ersteinrichtung");

  // STA verbinden / endlos neu versuchen mit wachsenden Pausen
  // Neue Zugangsdaten (curSsid geleert) auch dann übernehmen, wenn das alte WLAN noch verbunden ist
  bool rejoin = connected && configured && strcmp(curSsid, cfg.wifiSsid) != 0;
  if (configured && (!connected || rejoin)) {
    if (strcmp(curSsid, cfg.wifiSsid) != 0 || now - lastBeginMs >= nextBeginDelay) {
      strcpy(curSsid, cfg.wifiSsid);
      diag::mark(diag::kNet, "WLAN verbinden");
      WiFi.setHostname(cfg.hostname);
      WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
      txApplied = 255;
      applyTxPower(cfg.wifiTxQdBm);
      lastBeginMs = now;
      nextBeginDelay = wifiBackoff.next((esp_random() & 0xFFFF) / 65536.0f);
      connected = false;  // auch beim Wechsel aus einem bestehenden WLAN: erst der nächste Durchlauf prüft neu
    }
    if (!connected && !staLostMs) staLostMs = now;
    // Nach 5 min ohne WLAN zusätzlich Hotspot (z. B. Routertausch)
    if (staLostMs && now - staLostMs > 5 * 60 * 1000UL && !apUp) openAp("WLAN seit 5 min weg");
  }

  // Treiberabfragen ohne Zustandssperre: antwortet der WLAN-Treiber nicht, dürfen Anzeige und Webserver nicht mitwarten
  char ip[sizeof g.ip] = "";
  int rssi = 0;
  if (connected) {
    snprintf(ip, sizeof ip, "%s", WiFi.localIP().toString().c_str());
    rssi = WiFi.RSSI();
  }
  diag::mark(diag::kNet, "Zustand (Sperre)");
  bool was;
  {
    StateLock l;
    was = g.staConnected;
    g.staConnected = connected;
    if (connected) {
      memcpy(g.ip, ip, sizeof g.ip);
      g.rssi = rssi;
      // gleitender Mittelwert (~30 s), die Einzelwerte springen um mehrere dB
      g.rssiAvg = g.rssiAvg == 0 ? g.rssi : g.rssiAvg * 0.97f + g.rssi * 0.03f;
      g.wifiLostSinceMs = 0;
    } else {
      g.ip[0] = 0;
      g.rssi = 0;
      g.rssiAvg = 0;
      if (!g.wifiLostSinceMs && configured) g.wifiLostSinceMs = now ? now : 1;
    }
  }
  if (connected && !was) LOGI("wifi", "Verbunden mit %s, IP %s, %d dBm", cfg.wifiSsid, ip, rssi);
  if (!connected && was) LOGW("wifi", "WLAN-Verbindung verloren");

  if (cfg.wifiTxQdBm != txApplied) applyTxPower(cfg.wifiTxQdBm);  // geändert im Webinterface
  if (connected) {
    staLostMs = 0;
    wifiBackoff.reset();
    nextBeginDelay = 0;
    diag::mark(diag::kNet, "mDNS/NTP");
    if (!mdnsUp && MDNS.begin(cfg.hostname)) {
      MDNS.addService("http", "tcp", 80);
      mdnsUp = true;
    }
    startNtp(cfg);
    // Hotspot schließen, sobald WLAN zurück ist (Einrichtung: nach 15 min Ruhe)
    if (apUp && !setupMode) closeAp();
    if (apUp && setupMode && now - apOpenedMs > 15 * 60 * 1000UL && WiFi.softAPgetStationNum() == 0) closeAp();
  } else if (mdnsUp) {
    diag::mark(diag::kNet, "mDNS beenden");
    MDNS.end();
    mdnsUp = false;
  }

  diag::mark(diag::kNet, "Uhrzeit");
  if (ntpUp) {
    time_t t = time(nullptr);
    StateLock l;
    g.timeValid = t > 1700000000;
  }
}

void netTask(void*) {
  WiFi.persistent(false);  // Zugangsdaten liegen verschlüsselt in unserem Speicher, nicht im WLAN-NVS
  WiFi.setAutoReconnect(false);
  WiFi.onEvent([](arduino_event_t* e) {
    dropReason = e->event_info.wifi_sta_disconnected.reason;
    dropCount = dropCount + 1;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);  // stabilere Verbindung, Webinterface reagiert schneller
  webBegin();
  uint64_t lastNet = 0, lastWeb = 0;
  for (;;) {
    g.hbNet = nowMs();
    uint64_t now = nowMs();
    if (now - lastNet >= 500) {
      lastNet = now;
      try {
        netLoop();
      } catch (...) {  // Speichermangel: nächster Durchlauf in 0,5 s, kein Absturz
        LOGW("wifi", "Zu wenig Speicher im WLAN-Ablauf (frei %u)", static_cast<unsigned>(ESP.getFreeHeap()));
      }
    }
    if (now - lastWeb >= 10000) {
      lastWeb = now;
      diag::mark(diag::kNet, "Webserver-Lebenszeichen");
      webHeartbeat();
    }
    if (apUp) {
      diag::mark(diag::kNet, "Hotspot-DNS");
      dns.processNextRequest();
    }
    diag::mark(diag::kNet, "wartet");
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

}  // namespace

void startNetTask() { xTaskCreate(netTask, "net", 8192, nullptr, 2, nullptr); }

void netRequestAp() {
  StateLock l;
  g.reqOpenAp = true;
}

void netScanJson(String& out) {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_FAILED || n == -2) {
    WiFi.scanNetworks(true);  // asynchron starten
    out = "{\"scanning\":true}";
    return;
  }
  if (n == WIFI_SCAN_RUNNING) {
    out = "{\"scanning\":true}";
    return;
  }
  JsonDocument doc;
  JsonArray arr = doc["networks"].to<JsonArray>();
  for (int i = 0; i < n; ++i) {
    String ssid = WiFi.SSID(i);
    if (!ssid.length()) continue;
    bool dup = false;
    for (JsonVariant v : arr)
      if (ssid == v["ssid"].as<const char*>()) dup = true;
    if (dup) continue;
    JsonObject o = arr.add<JsonObject>();
    o["ssid"] = ssid;
    o["rssi"] = WiFi.RSSI(i);
    o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
  }
  WiFi.scanDelete();
  serializeJson(doc, out);
}
