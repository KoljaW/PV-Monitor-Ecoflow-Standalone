// Shelly-Energiemesser lokal abfragen – nur lesend. Aufbau und Gründe: docs/Shelly.md
//
// Robustheit (nichts darf hängen):
//  - Adresse wird einmal aufgelöst und gemerkt (kein DNS/mDNS bei jeder Abfrage), neu erst nach Fehlern.
//  - Jede Anfrage hat ein Zeitlimit für Verbindungsaufbau und Lesen; zu große Antworten werden verworfen.
//  - Bricht die Verbindung mitten in der Antwort ab (Gen1 unter Last), wird genau einmal wiederholt.
//  - Gen1 höchstens alle 2 s (schwacher Webserver im Gerät), Gen2+ höchstens jede Sekunde.
//  - Fehler: steigende Pausen bis 60 s; falsches Passwort: nur alle 60 s (Shelly sperrt sonst).
//  - Die Aufgabe hält während einer Anfrage keine Sperre; Anzeige und Webserver laufen unabhängig weiter.
#include "shelly_client.h"

#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <NetworkClient.h>
#include <WiFi.h>
#include <esp_random.h>

#include <cmath>

#include "api_parsers.h"
#include "app_state.h"
#include "control.h"
#include "diag.h"
#include "ecoflow_source.h"
#include "logger.h"
#include "net.h"

namespace {

constexpr int kMaxBody = 12 * 1024;     // Gen1 /status und Shelly.GetStatus: wenige KB
constexpr int kErrUnexpected = -20;     // Antwort ohne passende Messwerte
constexpr int kErrNoMeter = -21;        // kein Energiemesser-Kanal
constexpr int kErrTooBig = -22;
constexpr int kErrResolve = -23;

struct DigestCache {
  pv::DigestChallenge ch;
  uint32_t nc = 0;
  bool valid = false;
};

bool isZero(const IPAddress& a) { return a[0] == 0 && a[1] == 0 && a[2] == 0 && a[3] == 0; }

// IP direkt; „name.local“ per mDNS; sonst DNS. Wird gemerkt, nicht bei jeder Abfrage nachgeschlagen.
bool resolveHost(const char* host, IPAddress& ip, uint32_t timeoutMs) {
  if (ip.fromString(host)) return true;
  String h(host);
  h.trim();
  if (!h.length()) return false;
  if (h.endsWith(".local")) {
    h.remove(h.length() - 6);
    IPAddress a = MDNS.queryHost(h, timeoutMs);
    if (isZero(a)) return false;
    ip = a;
    return true;
  }
  IPAddress a;
  if (WiFi.hostByName(h.c_str(), a) != 1 || isZero(a)) return false;
  ip = a;
  return true;
}

// Ein GET mit Basic- (Gen1) oder Digest-Anmeldung (Gen2+), mit Zeitlimit. Liefert den HTTP-Code oder < 0.
int getOnce(const IPAddress& ip, const char* path, const char* user, const char* pass, int gen, DigestCache& dc,
            String& body, uint16_t timeoutMs) {
  for (int attempt = 0; attempt < 2; ++attempt) {
    NetworkClient client;
    HTTPClient h;
    h.setConnectTimeout(timeoutMs);
    h.setTimeout(timeoutMs);
    h.setReuse(false);  // „Connection: close“ – Gen1-Webserver verträgt offene Verbindungen schlecht
    char url[96];
    snprintf(url, sizeof url, "http://%s%s", ip.toString().c_str(), path);
    if (!h.begin(client, url)) return -1;
    const char* hdrs[] = {"WWW-Authenticate"};
    h.collectHeaders(hdrs, 1);
    if (pass && pass[0]) {
      if (gen == 1) {
        h.setAuthorization(user && user[0] ? user : "admin", pass);
      } else if (dc.valid) {
        char auth[512], cnonce[17];
        snprintf(cnonce, sizeof cnonce, "%08x%08x", static_cast<unsigned>(esp_random()), static_cast<unsigned>(esp_random()));
        if (pv::buildDigestAuthorization(dc.ch, "admin", pass, "GET", path, cnonce, ++dc.nc, auth, sizeof auth))
          h.addHeader("Authorization", auth);
      }
    }
    int code = h.GET();
    if (code == 200) {
      int size = h.getSize();
      if (size > kMaxBody) {
        h.end();
        return kErrTooBig;
      }
      body = h.getString();
      h.end();
      if (!body.length() || static_cast<int>(body.length()) > kMaxBody) return -3;  // abgebrochen
      return 200;
    }
    if (code == 401 && gen != 1 && pass && pass[0] && attempt == 0) {
      String w = h.header("WWW-Authenticate");
      h.end();
      dc.valid = pv::parseDigestChallenge(w.c_str(), dc.ch);
      dc.nc = 0;  // neue Nonce -> Zähler von vorn
      if (dc.valid) continue;
      return 401;
    }
    h.end();
    return code;
  }
  return 401;
}

// Wie getOnce, aber bei abgebrochener Verbindung genau ein zweiter Versuch
int get(const IPAddress& ip, const char* path, const char* user, const char* pass, int gen, DigestCache& dc,
        String& body, uint16_t timeoutMs, bool* retried = nullptr) {
  int code = getOnce(ip, path, user, pass, gen, dc, body, timeoutMs);
  if (code < 0 && code != kErrTooBig) {
    vTaskDelay(pdMS_TO_TICKS(300));
    code = getOnce(ip, path, user, pass, gen, dc, body, timeoutMs);
    if (retried) *retried = code == 200;
  }
  return code;
}

int detectGen(const IPAddress& ip, pv::ShellyInfo& info, uint16_t timeoutMs, bool retry = true) {
  String body;
  DigestCache dc;
  int code = retry ? get(ip, "/shelly", "", "", 2, dc, body, timeoutMs) : getOnce(ip, "/shelly", "", "", 2, dc, body, timeoutMs);  // /shelly braucht nie Anmeldung
  if (code != 200 || !pv::parseShellyInfo(body.c_str(), body.length(), info)) return 0;
  return info.gen;
}

// Liest einen Shelly-Energiemesser vollständig. Merkt sich Generation, Messart und Zählerstände.
struct Poller {
  IPAddress ip;
  bool ipOk = false;
  int gen = 0;
  uint8_t mode = 0;  // 0 unbekannt, 1 Gen1, 2 EM (3-phasig), 3 EM1 (Einzelkanäle)
  DigestCache dc;
  pv::ShellyReading energy;  // letzte Zählerstände (EMData), alle 60 s
  uint64_t energyAt = 0;
  bool retried = false;

  void reset() {
    ipOk = false;
    gen = 0;
    mode = 0;
    dc.valid = false;
    energyAt = 0;
    energy = pv::ShellyReading();
  }
  const char* modeName() const { return mode == 1 ? "Gen1" : mode == 2 ? "EM" : mode == 3 ? "EM1" : ""; }

  int read(const char* user, const char* pass, uint8_t kind, uint8_t mask, pv::ShellyReading& r, uint16_t timeoutMs) {
    String body;
    retried = false;
    if (gen == 1) {
      mode = 1;
      int code = get(ip, "/status", user, pass, 1, dc, body, timeoutMs, &retried);
      if (code != 200) return code;
      return pv::parseShellyGen1Full(body.c_str(), body.length(), mask, r) ? 200 : kErrUnexpected;
    }
    if (mode == 0) mode = kind == 2 ? 3 : 2;  // automatisch: erst dreiphasig versuchen
    if (mode == 2) {
      int code = get(ip, "/rpc/EM.GetStatus?id=0", user, pass, gen, dc, body, timeoutMs, &retried);
      if (code == 200 && pv::parseShellyEmFull(body.c_str(), body.length(), mask, r)) {
        uint64_t now = nowMs();
        if (mask == 7 && (!energyAt || now - energyAt >= 60000)) {  // Zählerstände selten holen
          energyAt = now;
          String b2;
          pv::ShellyReading e;
          if (get(ip, "/rpc/EMData.GetStatus?id=0", user, pass, gen, dc, b2, timeoutMs) == 200 &&
              pv::parseShellyEmData(b2.c_str(), b2.length(), e))
            energy = e;
        }
        if (mask == 7 && energy.hasEnergy) {
          r.hasEnergy = true;
          r.importWh = energy.importWh;
          r.exportWh = energy.exportWh;
        }
        return 200;
      }
      if (kind == 0 && (code == 404 || code == 200)) {
        mode = 3;  // kein EM-Baustein: Einzelkanäle versuchen
        LOGI("shelly", "Kein dreiphasiger Messbaustein (EM) - versuche Einzelkanäle (EM1)");
      } else {
        return code == 200 ? kErrUnexpected : code;
      }
    }
    int code = get(ip, "/rpc/Shelly.GetStatus", user, pass, gen, dc, body, timeoutMs, &retried);
    if (code != 200) return code;
    return pv::parseShellyEm1Full(body.c_str(), body.length(), mask, r) ? 200 : kErrNoMeter;
  }
};

const char* errText(int http) {
  switch (http) {
    case 401: return "Shelly-Passwort falsch oder nötig";
    case 404: return "Shelly kennt die Abfrage nicht (kein Energiemesser?)";
    case kErrUnexpected: return "Shelly-Antwort ohne Messwerte";
    case kErrNoMeter: return "Kein Energiemesser-Kanal im Shelly gefunden";
    case kErrTooBig: return "Shelly-Antwort zu groß";
    case kErrResolve: return "Shelly-Adresse nicht gefunden";
    default: return http <= 0 ? "Shelly antwortet nicht" : "Shelly-Antwort unerwartet";
  }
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
  Poller p;
  pv::Backoff backoff(3000, 60000);
  uint64_t nextMs = 0;
  uint32_t failsInRow = 0;
  bool reported = false;  // Störung im Protokoll gemeldet, Ende steht noch aus
  for (;;) {
    g.hbShelly = nowMs();
    try {  // Sicherheitsnetz: Speichermangel bricht nur diese Abfrage ab, nie das Gerät
    bool sim, safe, reconnect;
    {
      StateLock l;
      if (g.cfgGen != seenGen) {
        bool changed = strcmp(cfg.shellyHost, g.cfg.shellyHost) != 0 || cfg.shellyGen != g.cfg.shellyGen ||
                       cfg.shellyKind != g.cfg.shellyKind || cfg.shellyMask != g.cfg.shellyMask;
        seenGen = g.cfgGen;
        cfg = g.cfg;
        if (changed) {
          p.reset();
          nextMs = 0;
        }
        p.dc.valid = false;  // Passwort evtl. geändert
      }
      sim = g.sim.active;  // Simulation liefert die Shelly-Werte selbst
      safe = g.safeMode;
      reconnect = g.reqShellyReconnect;
      g.reqShellyReconnect = false;
    }
    if (reconnect) {
      p.reset();
      nextMs = 0;
      failsInRow = 0;
    }
    if (!cfg.shellyEnabled || !cfg.shellyHost[0] || sim || safe) {
      if (!sim) {
        setShelly(SrcState::Off, cfg.shellyEnabled ? "keine Adresse" : "nicht genutzt");
        StateLock l;
        g.shellyHasR = false;
      }
      vTaskDelay(pdMS_TO_TICKS(1000));
      continue;
    }
    uint64_t now = nowMs();
    // Während EcoFlow eine TLS-Verbindung aufbaut, kurz warten: der Aufbau braucht viel
    // zusammenhängenden Arbeitsspeicher (efTlsBusy ist höchstens die Dauer eines Verbindungsaufbaus gesetzt)
    if (!wifiUp() || now < nextMs || g.efTlsBusy) {
      diag::mark(diag::kShelly, "wartet");
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    diag::mark(diag::kShelly, p.gen ? "Abfrage" : "Suche/Erkennung");
    auto fail = [&](int http) {
      {
        StateLock l;
        g.shelly.lastHttp = http;
        g.shellyFails = ++failsInRow;
        g.netStats.shellyMiss++;
      }
      // Einzelner Aussetzer: Liegt es am Shelly oder am eigenen WLAN? Kurz den Router fragen (nur beim ersten Fehlschlag)
      if (failsInRow == 1 && http < 0 && http > kErrUnexpected) {
        int ms = netPingRouter(700);
        LOGD("shelly", "Aussetzer (%d), Router %s %d ms", http, ms >= 0 ? "antwortet nach" : "antwortet nicht,", ms);
        StateLock l;
        if (ms >= 0) g.netStats.gwOk++;
        else g.netStats.gwMiss++;
      }
      // Bis zu zwei verlorene Abfragen bei noch frischem Wert sind im Funknetz normal: keine Störung (E05) melden
      uint64_t lastOk;
      {
        StateLock l;
        lastOk = g.shelly.lastDataMs;
      }
      bool blip = http < 0 && http > kErrUnexpected && failsInRow < 3 && lastOk && ageMs(nowMs(), lastOk) < 20000;
      if (http == 401) {
        setShelly(SrcState::AuthError, errText(http));
        nextMs = nowMs() + 60000;  // nicht hämmern (Shelly sperrt sonst)
      } else {
        if (!blip) setShelly(SrcState::Error, errText(http));
        nextMs = nowMs() + (failsInRow < 3 ? cfg.shellyPollMs : backoff.next((esp_random() & 0xFFFF) / 65536.0f));
        if (failsInRow % 5 == 0) p.ipOk = false;  // Name evtl. auf neue IP gewandert
        if (failsInRow % 10 == 0) p.reset();      // Gerät getauscht? -> neu erkennen
      }
      if (!blip && (!reported || failsInRow % 100 == 0)) {
        reported = true;
        LOGW("shelly", "Abfrage fehlgeschlagen: %s (%d)", errText(http), http);
      }
    };
    if (!p.ipOk) {
      p.ipOk = resolveHost(cfg.shellyHost, p.ip, 2000);
      StateLock l;
      snprintf(g.shellyIp, sizeof g.shellyIp, "%s", p.ipOk ? p.ip.toString().c_str() : "");
    }
    if (!p.ipOk) {
      fail(kErrResolve);
      continue;
    }
    if (p.gen == 0) {
      if (cfg.shellyGen == pv::ShellyGenPref::Gen1) p.gen = 1;
      else if (cfg.shellyGen == pv::ShellyGenPref::Gen2Plus) p.gen = 2;
      else {
        pv::ShellyInfo info;
        p.gen = detectGen(p.ip, info, 2500);
        if (p.gen) {
          StateLock l;
          g.shellyGen = p.gen;
          snprintf(g.shellyModel, sizeof g.shellyModel, "%s", info.model);
          LOGI("shelly", "Gefunden: %s, Generation %d, Anmeldung %s", info.model, p.gen, info.authEnabled ? "an" : "aus");
        }
      }
      if (!p.gen) {
        fail(-1);
        continue;
      }
    }
    pv::ShellyReading r;
    uint32_t t0 = millis();
    int http = p.read(cfg.shellyUser, cfg.shellyPass, cfg.shellyKind, cfg.shellyMask, r, 1500);
    uint16_t rtt = static_cast<uint16_t>(millis() - t0);
    // Ins ausführliche Protokoll: jede 10. gute Abfrage, jede langsame, wiederholte oder fehlerhafte
    static uint32_t okCount = 0;
    if (http == 200 && (okCount++ % 10 == 0 || rtt > 1000 || p.retried || r.meterFailure))
      LOGD("shelly", "%u ms%s: %.0f W (%.0f/%.0f/%.0f)%s", rtt, p.retried ? " (2. Versuch)" : "", r.totalW, r.w[0],
           r.w[1], r.w[2], r.meterFailure ? " Messfehler" : "");
    else if (http != 200)
      LOGD("shelly", "Abfrage HTTP %d nach %u ms", http, rtt);
    if (http != 200) {
      fail(http);
      continue;
    }
    bool good = std::isfinite(r.totalW) && fabsf(r.totalW) < 60000 && !r.meterFailure;
    {
      StateLock l;
      if (g.sim.active) continue;  // Simulation wurde gerade eingeschaltet: echten Wert verwerfen
      g.shellyR = r;
      g.shellyHasR = true;
      g.shellyRttMs = rtt;
      g.shellyFails = 0;
      if (p.retried) g.shellyRetries++;
      g.netStats.shellyOk++;
      if (p.retried) g.netStats.shellyRetry++;
      snprintf(g.shellyMode, sizeof g.shellyMode, "%s", p.modeName());
      g.shelly.lastHttp = 200;
      g.shelly.lastTransportOkMs = nowMs();
      if (good) {
        g.ds.set(pv::Field::ShellyGrid, r.totalW, nowMs(), wallClock());
        g.shelly.messages++;
        g.shelly.lastDataMs = nowMs();
        g.shelly.lastDataEpoch = wallClock();
        g.shelly.state = SrcState::Online;
        g.shelly.detail[0] = 0;
      } else {
        // Shelly meldet selbst einen Messfehler: Wert nicht nehmen (fällt nach shOldS/shMissingS auf EcoFlow zurück)
        g.shelly.badMessages++;
        g.shelly.state = SrcState::Error;
        snprintf(g.shelly.detail, sizeof g.shelly.detail, "Shelly meldet Messfehler (%s)", r.note[0] ? r.note : "?");
      }
    }
    if (reported) LOGI("shelly", "Shelly antwortet wieder (nach %u Fehlschlägen)", static_cast<unsigned>(failsInRow));
    reported = false;
    backoff.reset();
    failsInRow = 0;
    uint16_t minMs = p.gen == 1 ? 2000 : 1000;
    nextMs = now + (cfg.shellyPollMs < minMs ? minMs : cfg.shellyPollMs);
    } catch (...) {
      LOGW("shelly", "Zu wenig Speicher: Abfrage abgebrochen (frei %u)", static_cast<unsigned>(ESP.getFreeHeap()));
      p.reset();
      nextMs = nowMs() + 5000;
    }
  }
}

}  // namespace

void startShellyTask() { xTaskCreate(shellyTask, "shelly", 7168, nullptr, 1, nullptr); }

ShellyTestResult shellyTest(const char* host, const char* user, const char* pass) {
  ShellyTestResult r;
  uint8_t kind, mask;
  {
    StateLock l;
    kind = g.cfg.shellyKind;
    mask = g.cfg.shellyMask;
  }
  Poller p;
  if (!resolveHost(host, p.ip, 2000)) {
    snprintf(r.message, sizeof r.message, "Adresse „%s“ nicht gefunden. Tipp: IP-Adresse statt Name eintragen.", host);
    return r;
  }
  p.ipOk = true;
  pv::ShellyInfo info;
  int gen = detectGen(p.ip, info, 2500);
  if (!gen) {
    snprintf(r.message, sizeof r.message, "Kein Shelly unter %s gefunden (antwortet nicht auf /shelly)",
             p.ip.toString().c_str());
    return r;
  }
  p.gen = gen;
  r.gen = gen;
  r.authNeeded = info.authEnabled;
  snprintf(r.model, sizeof r.model, "%s", info.model);
  pv::ShellyReading rd;
  uint32_t t0 = millis();
  int http = p.read(user, pass, kind, mask, rd, 2000);
  r.rttMs = static_cast<uint16_t>(millis() - t0);
  snprintf(r.mode, sizeof r.mode, "%s", p.modeName());
  if (http == 200) {
    r.ok = !rd.meterFailure;
    r.totalW = rd.totalW;
    r.phases = rd.n;
    for (int i = 0; i < 3; ++i) r.phaseW[i] = rd.w[i];
    if (rd.meterFailure)
      snprintf(r.message, sizeof r.message, "%s (Gen %d) meldet einen Messfehler: %s", info.model, gen, rd.note);
    else
      snprintf(r.message, sizeof r.message, "%s (Gen %d, %d %s): %.0f W gesamt, Antwort in %u ms", info.model, gen,
               rd.n, rd.n == 1 ? "Kanal" : "Kanäle", rd.totalW, static_cast<unsigned>(r.rttMs));
  } else if (http == 401) {
    snprintf(r.message, sizeof r.message, "%s verlangt eine Anmeldung – Passwort%s prüfen", info.model,
             gen == 1 ? " und Benutzer" : "");
  } else {
    snprintf(r.message, sizeof r.message, "%s: %s (%d)", info.model, errText(http), http);
  }
  return r;
}

void shellyDiscover(String& out) {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  const char* services[][2] = {{"shelly", "tcp"}, {"http", "tcp"}};
  for (auto& sv : services) {
    int n = MDNS.queryService(sv[0], sv[1]);  // wartet höchstens ca. 3 s
    for (int i = 0; i < n && arr.size() < 8; ++i) {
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
  // Jeden Fund kurz nach Modell/Generation fragen (je höchstens ca. 1 s)
  for (JsonObject o : arr) {
    IPAddress ip;
    pv::ShellyInfo info;
    if (ip.fromString(o["ip"].as<const char*>()) && detectGen(ip, info, 1000, false)) {
      o["model"] = info.model;
      o["gen"] = info.gen;
      o["auth"] = info.authEnabled;
    }
  }
  serializeJson(doc, out);
}
