// EcoFlow-Aufgabe: wählt die Quelle nach Einstellung und lässt sie laufen.
#include <esp_task_wdt.h>

#include "ecoflow_source.h"
#include "logger.h"

// fromSim: Schreiber ist die Simulation. Läuft sie, zählen nur ihre Werte; echte Quellen, die gerade
// noch eine Antwort bekommen, schreiben nicht dazwischen (und umgekehrt nach dem Beenden).
void efSetState(SrcState st, const char* detail, bool fromSim) {
  bool changed = false;
  {
    StateLock l;
    if (g.sim.active != fromSim) return;
    if (g.ef.state != st || strcmp(g.ef.detail, detail) != 0) {
      changed = true;
      g.ef.state = st;
      strncpy(g.ef.detail, detail, sizeof g.ef.detail - 1);
      g.ef.detail[sizeof g.ef.detail - 1] = 0;
    }
  }
  if (changed) LOGD("ecoflw", "Zustand %s: %s", srcStateText(st), detail);
}

void efApplyUpdates(const pv::EcoflowParseResult& r, bool fromSim) {
  uint64_t now = nowMs();
  time_t wc = wallClock();
  StateLock l;
  if (g.sim.active != fromSim) return;
  if (r.malformed) {
    g.ef.badMessages++;
    return;
  }
  g.ef.messages++;
  if (r.offlineHint) g.ef.deviceOffline = true;
  if (r.count == 0) return;
  for (int i = 0; i < r.count; ++i) g.ds.set(r.updates[i].field, r.updates[i].value, now, wc);
  g.ef.lastDataMs = now;
  g.ef.lastDataEpoch = wc;
  g.ef.deviceOffline = false;
  g.ef.state = SrcState::Online;
  g.ef.detail[0] = 0;
}

bool wifiUp() {
  StateLock l;
  return g.staConnected;
}

// Kennung der EcoFlow-relevanten Einstellungen: nur deren Änderung verbindet neu
static uint32_t efConfigHash(const pv::Settings& c, bool safe, bool sim) {
  uint32_t h = 2166136261u;
  auto mix = [&h](const void* d, size_t n) {
    const uint8_t* p = static_cast<const uint8_t*>(d);
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 16777619u;
  };
  mix(&c.efMode, sizeof c.efMode);
  mix(&sim, sizeof sim);
  mix(c.efEmail, strlen(c.efEmail));
  mix(c.efPassword, strlen(c.efPassword));
  mix(c.efAccessKey, strlen(c.efAccessKey));
  mix(c.efSecretKey, strlen(c.efSecretKey));
  mix(c.efSn, strlen(c.efSn));
  mix(c.efApiHost, strlen(c.efApiHost));
  mix(&safe, sizeof safe);
  return h;
}

static void ecoflowTask(void*) {
  EcoflowSource* src = nullptr;
  uint32_t seenGen = UINT32_MAX, curHash = 0;
  bool first = true;
  uint64_t retryMs = 0;
  static pv::Settings cfg;  // 1 KB nicht auf dem Stapel
  for (;;) {
    g.hbEf = nowMs();
    bool force = false, safe = false, sim = false;
    {
      StateLock l;
      if (g.cfgGen != seenGen) {
        seenGen = g.cfgGen;
        cfg = g.cfg;
      }
      if (g.reqEfReconnect) {
        g.reqEfReconnect = false;
        force = true;
      }
      safe = g.safeMode;
      sim = g.sim.active;
    }
    uint32_t h = efConfigHash(cfg, safe, sim);
    if (first || force || h != curHash) {
      first = false;
      curHash = h;
      if (src) {
        src->stop();
        delete src;
        src = nullptr;
      }
      if (!sim) {  // die Simulation hat beim Start selbst geleert und schreibt jetzt ihre Werte
        StateLock l;
        g.ef = SourceStatus();
        for (int f = 0; f <= static_cast<int>(pv::Field::EfWifiRssi); ++f) g.ds.clear(static_cast<pv::Field>(f));
      }
      // Die Simulation läuft in ihrer eigenen Aufgabe "sim" (src/sim_source.cpp): Sie geht immer, auch wenn
      // diese Aufgabe gerade in einem TLS-Aufbau hängt, und auch im abgesicherten Modus.
      if (safe || sim) src = nullptr;
      else if (cfg.efMode == pv::EcoflowMode::AppLogin) src = createAppSource();
      else if (cfg.efMode == pv::EcoflowMode::OpenApi) src = createOpenApiSource();
      bool wanted = !safe && !sim &&
                    (cfg.efMode == pv::EcoflowMode::AppLogin || cfg.efMode == pv::EcoflowMode::OpenApi);
      if (src) {
        LOGI("ecoflw", "Quelle: %s", src->name());
      } else if (wanted) {  // kein Speicher für die Quelle: später noch einmal
        efSetState(SrcState::Error, "Zu wenig freier Speicher - neuer Versuch in 30 s");
        retryMs = nowMs() + 30000;
      } else if (!sim) {
        efSetState(SrcState::Off, safe ? "abgesicherter Modus" : "nicht eingerichtet");
      }
    }
    if (src) {
      try {
        src->loop(cfg);
      } catch (...) {
        // Zu wenig Speicher (std::bad_alloc) mitten im Verbindungsaufbau: Quelle verwerfen und in 30 s neu
        // aufbauen. Bis 0.9.9 hätte das Gerät hier neu gestartet (Absturz).
        LOGW("ecoflw", "Zu wenig Speicher (frei %u, Block %u): Verbindung wird in 30 s neu aufgebaut",
             static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(ESP.getMaxAllocHeap()));
        delete src;
        src = nullptr;
        efSetState(SrcState::Error, "Zu wenig freier Speicher - neuer Versuch in 30 s");
        retryMs = nowMs() + 30000;
      }
    }
    if (!src && retryMs && nowMs() >= retryMs) {
      retryMs = 0;
      StateLock l;
      g.reqEfReconnect = true;  // Quelle neu aufbauen
    }
    vTaskDelay(pdMS_TO_TICKS(src ? 20 : 500));
  }
}

void startEcoflowTask() { xTaskCreate(ecoflowTask, "ecoflow", 10240, nullptr, 1, nullptr); }
