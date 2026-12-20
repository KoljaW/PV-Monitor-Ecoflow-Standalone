#include "shelly_client.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>

#include <cmath>
#include <HTTPClient.h>
#include <NetworkClient.h>
#include <esp_random.h>

#include "api_parsers.h"
#include "app_state.h"
#include "control.h"
#include "ecoflow_source.h"
#include "logger.h"

namespace {

struct DigestCache {
  pv::DigestChallenge ch;
  uint32_t nc = 0;
  bool valid = false;
};

// Ein GET mit Basic- (Gen1) oder Digest-Anmeldung (Gen2+). Kurzer Timeout.
int shellyGet(const char* host, const char* path, const char* user, const char* pass, int gen, DigestCache& dc,
              String& body, uint16_t timeoutMs) {
  for (int attempt = 0; attempt < 2; ++attempt) {
    NetworkClient client;
    HTTPClient h;
    h.setConnectTimeout(timeoutMs);
    h.setTimeout(timeoutMs);
    h.setReuse(false);
    char url[128];
    snprintf(url, sizeof url, "http://%s%s", host, path);
    if (!h.begin(client, url)) return -1;
    const char* hdrs[] = {"WWW-Authenticate"};
    h.collectHeaders(hdrs, 1);
    if (pass && pass[0]) {
      if (gen == 1) {
        h.setAuthorization(user, pass);
      } else if (dc.valid) {
        char auth[512], cnonce[17];
        snprintf(cnonce, sizeof cnonce, "%08x%08x", static_cast<unsigned>(esp_random()), static_cast<unsigned>(esp_random()));
        if (pv::buildDigestAuthorization(dc.ch, "admin", pass, "GET", path, cnonce, ++dc.nc, auth, sizeof auth))
          h.addHeader("Authorization", auth);
      }
    }
    int code = h.GET();
    if (code == 200) {
      body = h.getString();
      h.end();
      return code;
    }
    if (code == 401 && gen != 1 && pass && pass[0] && attempt == 0) {
      String w = h.header("WWW-Authenticate");
      h.end();
      dc.valid = pv::parseDigestChallenge(w.c_str(), dc.ch);
      dc.nc = 0;
      if (dc.valid) continue;  // mit frischer Nonce erneut
      return 401;
    }
    h.end();
    return code;
  }
  return 401;
}

bool readPower(const char* host, const char* user, const char* pass, int gen, DigestCache& dc, float& w, int& http) {
  String body;
  if (gen == 1) {
    http = shellyGet(host, "/status", user, pass, 1, dc, body, 1500);
    return http == 200 && pv::parseShellyGen1Status(body.c_str(), body.length(), w);
  }
  http = shellyGet(host, "/rpc/EM.GetStatus?id=0", user, pass, gen, dc, body, 1500);
  return http == 200 && pv::parseShellyEmStatus(body.c_str(), body.length(), w);
}

int detectGen(const char* host, pv::ShellyInfo& info) {
  String body;
  DigestCache dc;
  int code = shellyGet(host, "/shelly", "", "", 2, dc, body, 3000);  // /shelly braucht nie Anmeldung
  if (code != 200 || !pv::parseShellyInfo(body.c_str(), body.length(), info)) return 0;
  return info.gen;
}

void setShelly(SrcState st, const char* detail) {
  StateLock l;
  if (g.sim.active) return;  // Simulation meldet den Zustand selbst
  g.shelly.state = st;
  strncpy(g.shelly.detail, detail, sizeof g.shelly.detail - 1);
  g.shelly.detail[sizeof g.shelly.detail - 1] = 0;
}

void shellyTask(void*) {
  pv::Settings cfg;
  uint32_t seenGen = UINT32_MAX;
  int gen = 0;
  DigestCache dc;
  pv::Backoff backoff(3000, 60000);
  uint64_t nextMs = 0;
  uint32_t failsInRow = 0;
  for (;;) {
    g.hbShelly = nowMs();
    bool sim, safe, reconnect;
    {
      StateLock l;
      if (g.cfgGen != seenGen) {
        bool hostChanged = strcmp(cfg.shellyHost, g.cfg.shellyHost) != 0 || cfg.shellyGen != g.cfg.shellyGen;
        seenGen = g.cfgGen;
        cfg = g.cfg;
        if (hostChanged) gen = 0;
        dc.valid = false;
      }
      sim = g.sim.active;  // Simulation liefert die Shelly-Werte selbst
      safe = g.safeMode;
      reconnect = g.reqShellyReconnect;
      g.reqShellyReconnect = false;
    }
    if (reconnect) {
      gen = 0;
      nextMs = 0;
    }
    if (!cfg.shellyEnabled || !cfg.shellyHost[0] || sim || safe) {
      if (!sim) setShelly(SrcState::Off, cfg.shellyEnabled ? "keine Adresse" : "nicht genutzt");
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    uint64_t now = nowMs();
    if (!wifiUp() || now < nextMs) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    if (gen == 0) {
      if (cfg.shellyGen == pv::ShellyGenPref::Gen1) gen = 1;
      else if (cfg.shellyGen == pv::ShellyGenPref::Gen2Plus) gen = 2;
      else {
        pv::ShellyInfo info;
        gen = detectGen(cfg.shellyHost, info);
        if (gen) {
          StateLock l;
          g.shellyGen = gen;
          strncpy(g.shellyModel, info.model, sizeof g.shellyModel - 1);
          LOGI("shelly", "Gefunden: %s, Generation %d", info.model, gen);
        }
      }
      if (!gen) {
        setShelly(SrcState::Error, "Shelly antwortet nicht");
        nextMs = now + backoff.next((esp_random() & 0xFFFF) / 65536.0f);
        continue;
      }
    }
    float w = 0;
    int http = 0;
    if (readPower(cfg.shellyHost, cfg.shellyUser, cfg.shellyPass, gen, dc, w, http)) {
      if (std::isfinite(w) && fabsf(w) < 60000) {
        StateLock l;
        if (g.sim.active) continue;  // Simulation wurde gerade eingeschaltet: echten Wert verwerfen
        g.ds.set(pv::Field::ShellyGrid, w, nowMs(), wallClock());
        g.shelly.messages++;
        g.shelly.lastDataMs = nowMs();
        g.shelly.lastDataEpoch = wallClock();
        g.shelly.lastTransportOkMs = g.shelly.lastDataMs;
        g.shelly.state = SrcState::Online;
        g.shelly.detail[0] = 0;
        g.shelly.lastHttp = 200;
      } else {
        StateLock l;
        g.shelly.badMessages++;
      }
      backoff.reset();
      failsInRow = 0;
      nextMs = now + cfg.shellyPollMs;
    } else {
      {
        StateLock l;
        g.shelly.lastHttp = http;
      }
      failsInRow++;
      if (http == 401) {
        setShelly(SrcState::AuthError, "Shelly-Passwort falsch");
        nextMs = now + 60000;  // nicht hämmern (Shelly sperrt sonst)
      } else {
        setShelly(SrcState::Error, http <= 0 ? "Shelly antwortet nicht" : "Shelly-Antwort unerwartet");
        nextMs = now + (failsInRow < 3 ? cfg.shellyPollMs : backoff.next((esp_random() & 0xFFFF) / 65536.0f));
        if (failsInRow == 10) gen = 0;  // evtl. Gerät getauscht -> neu erkennen
      }
      if (failsInRow == 1 || failsInRow % 100 == 0) LOGW("shelly", "Abfrage fehlgeschlagen (HTTP %d)", http);
    }
  }
}

}  // namespace

void startShellyTask() { xTaskCreate(shellyTask, "shelly", 6144, nullptr, 1, nullptr); }

ShellyTestResult shellyTest(const char* host, const char* user, const char* pass) {
  ShellyTestResult r;
  pv::ShellyInfo info;
  int gen = detectGen(host, info);
  if (!gen) {
    snprintf(r.message, sizeof r.message, "Kein Shelly unter %s gefunden", host);
    return r;
  }
  r.gen = gen;
  r.authNeeded = info.authEnabled;
  strncpy(r.model, info.model, sizeof r.model - 1);
  DigestCache dc;
  int http = 0;
  float w = 0;
  if (readPower(host, user, pass, gen, dc, w, http)) {
    r.ok = true;
    r.totalW = w;
    snprintf(r.message, sizeof r.message, "%s (Gen %d): %.0f W gesamt", info.model, gen, w);
  } else if (http == 401) {
    snprintf(r.message, sizeof r.message, "Shelly verlangt ein Passwort (oder es ist falsch)");
  } else if (http == 404) {
    snprintf(r.message, sizeof r.message, "Gerät ist kein 3-Phasen-Energiemesser (HTTP 404)");
  } else {
    snprintf(r.message, sizeof r.message, "Abfrage fehlgeschlagen (HTTP %d)", http);
  }
  return r;
}

void shellyDiscover(String& out) {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  const char* services[][2] = {{"shelly", "tcp"}, {"http", "tcp"}};
  for (auto& sv : services) {
    int n = MDNS.queryService(sv[0], sv[1]);
    for (int i = 0; i < n; ++i) {
      String hn = MDNS.hostname(i);
      String lower = hn;
      lower.toLowerCase();
      if (lower.indexOf("shelly") < 0) continue;
      String ip = MDNS.address(i).toString();
      bool dup = false;
      for (JsonVariant v : arr)
        if (ip == v["ip"].as<const char*>()) dup = true;
      if (dup) continue;
      JsonObject o = arr.add<JsonObject>();
      o["name"] = hn;
      o["ip"] = ip;
    }
  }
  serializeJson(doc, out);
}
