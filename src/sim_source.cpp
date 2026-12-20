// Simulation („Freies Spiel“): ersetzt, solange sie läuft, BEIDE echten Quellen (EcoFlow und Shelly).
// Die Werte kommen aus pv::Simulator (lib/pvcore, am PC getestet) und landen im selben Datenspeicher
// wie echte Werte – Anzeige, Berechnung, LED, Tipp, Tageswerte und Webinterface laufen also unverändert.
// Nichts davon wird in den Flash geschrieben (main.cpp), die Simulation selbst lebt nur im Arbeitsspeicher.
// Ausführlich: docs/Simulation.md
#include <esp_random.h>

#include <cmath>

#include "diag.h"
#include "ecoflow_source.h"
#include "logger.h"
#include "simulator.h"

static void clearAllValues() {
  for (int f = 0; f < pv::kFieldCount; ++f) g.ds.clear(static_cast<pv::Field>(f));
  g.ef = SourceStatus();
  g.shelly = SourceStatus();
  g.shellyHasR = false;
  g.shellyMode[0] = 0;
  g.shellyIp[0] = 0;
  g.shellyFails = 0;
}

static TaskHandle_t g_simTask = nullptr;
static void simTask(void*);

bool simStart(uint8_t scenario, uint16_t speed, uint16_t autoOffMin, int16_t startMin) {
  bool first;
  {
    StateLock l;
    // Eigene Aufgabe, solange die Simulation läuft (unabhängig von EcoFlow, Shelly und abgesichertem Modus)
    if (!g_simTask && xTaskCreate(simTask, "sim", 4096, nullptr, 1, &g_simTask) != pdPASS) {
      g_simTask = nullptr;
      LOGW("sim", "Simulation nicht gestartet: zu wenig freier Speicher (frei %u)", static_cast<unsigned>(ESP.getFreeHeap()));
      return false;
    }
    first = !g.sim.active;
    g.sim.scenario = scenario < pv::kSimScenarios ? scenario : 0;
    g.sim.speed = (speed == 10 || speed == 60 || speed == 360) ? speed : 1;
    g.sim.autoOffMin = autoOffMin > 1440 ? 1440 : autoOffMin;
    g.sim.startMin = (startMin >= 0 && startMin < 1440) ? startMin : -1;
    g.sim.sinceMs = nowMs();  // Selbstabschaltung zählt ab der letzten Änderung
    g.sim.gen++;
    if (first) {
      g.sim.active = true;
      clearAllValues();  // ab jetzt keine echten Werte mehr
    }
  }
  LOGI("sim", "Simulation %s: %s, Zeitraffer %ux", first ? "an" : "geändert", pv::simScenarioName(scenario),
       static_cast<unsigned>(speed));
  return true;
}

void simStop(const char* why) {
  {
    StateLock l;
    if (!g.sim.active) return;
    g.sim.active = false;
    g.sim.gen++;
    g.sim.clockMin = -1;
    g.sim.date = 0;
    g.sim.device[0] = 0;
    clearAllValues();  // simulierte Werte weg, echte Quellen verbinden neu
    g.shellyModel[0] = 0;
    g.reqEfReconnect = true;
    g.reqShellyReconnect = true;
  }
  LOGI("sim", "Simulation aus (%s) - simulierte Aufzeichnungen verworfen", why);
}

namespace {

uint32_t dateAfterDays(time_t base, uint32_t days) {
  if (!base) return 20000101 + days;  // ohne Uhr: Ersatzdatum (nur im Arbeitsspeicher)
  time_t t = base + static_cast<time_t>(days) * 86400;
  struct tm tmv;
  localtime_r(&t, &tmv);
  return static_cast<uint32_t>((tmv.tm_year + 1900) * 10000 + (tmv.tm_mon + 1) * 100 + tmv.tm_mday);
}

class SimSource {
 public:
  void loop() {
    uint64_t now = nowMs();
    if (last_ && now - last_ < 1000) {
      vTaskDelay(pdMS_TO_TICKS(50));
      return;
    }
    float dtReal = last_ ? (now - last_) / 1000.0f : 0;
    last_ = now;
    SimState st;
    {
      StateLock l;
      st = g.sim;
    }
    if (!st.active) return;
    if (st.gen != gen_) restart(st, now);
    if (dtReal > 5) dtReal = 5;  // nach einer Pause nicht nachholen
    sim_.step(dtReal * st.speed);
    const pv::SimOutput& o = sim_.out();
    pv::SimFaults f = pv::simFaults(st.scenario);
    {
      StateLock l;
      g.sim.clockMin = sim_.minuteOfDay();
      g.sim.date = dateAfterDays(base_, sim_.dayIndex());
      g.sim.cloud = o.cloud;
      strncpy(g.sim.device, o.device, sizeof g.sim.device - 1);
      g.sim.device[sizeof g.sim.device - 1] = 0;
      // Shelly (jede Sekunde, wie das echte Abfragen)
      if (f.shellyDown) {
        g.shelly.state = SrcState::Error;
        strcpy(g.shelly.detail, "Simulation: Shelly antwortet nicht");
        g.shellyHasR = false;
      } else {
        g.ds.set(pv::Field::ShellyGrid, o.grid, now, wallClock());
        g.shelly.state = SrcState::Online;
        strcpy(g.shelly.detail, "Simulation");
        g.shelly.messages++;
        g.shelly.lastDataMs = now;
        g.shelly.lastDataEpoch = wallClock();
        strcpy(g.shellyModel, "simuliert");
        g.shellyGen = 2;
        pv::ShellyReading& sr = g.shellyR;
        sr = pv::ShellyReading();
        sr.n = 3;
        for (int i = 0; i < 3; ++i) {
          sr.w[i] = o.phaseW[i];
          sr.v[i] = o.phaseV[i];
          sr.a[i] = fabsf(o.phaseW[i]) / o.phaseV[i] / 0.97f;
          sr.pf[i] = o.phaseW[i] < 0 ? -0.97f : 0.97f;
          sr.ok[i] = true;
        }
        sr.freq = 50.0f;
        sr.totalW = o.grid;
        sr.hasEnergy = true;
        sr.importWh = o.importWh;
        sr.exportWh = o.exportWh;
        g.shellyHasR = true;
        strcpy(g.shellyMode, "EM");
        strcpy(g.shellyIp, "simuliert");
        g.shellyRttMs = 40;
      }
    }
    // EcoFlow: Störungen wie bei echten Quellen melden
    if (f.efAuth) return efSetState(SrcState::AuthError, "Simulation: Zugang abgelehnt", true);
    if (f.efOffline) {
      StateLock l;
      g.ef.deviceOffline = true;
      g.ef.state = SrcState::DeviceOffline;
      strcpy(g.ef.detail, "Simulation: Speicher offline");
      return;
    }
    if (f.efStale && now - startedMs_ > 30000) return efSetState(SrcState::NoData, "Simulation: keine neuen Werte", true);
    if (efLast_ && now - efLast_ < 3000) return;  // EcoFlow meldet seltener als der Shelly
    efLast_ = now;
    pv::EcoflowParseResult& r = res_;
    r = pv::EcoflowParseResult();
    r.frames = 1;
    for (int i = 0; i < 4; ++i) r.add(static_cast<pv::Field>(static_cast<int>(pv::Field::EfPv1) + i), roundf(o.pv[i]));
    r.add(pv::Field::EfPvSum, roundf(o.pvSum));
    r.add(pv::Field::EfCmsBattSoc, roundf(o.soc));
    r.add(pv::Field::EfBmsBattSoc, roundf(o.soc));
    r.add(pv::Field::EfPackSoc, roundf(o.soc));
    r.add(pv::Field::EfBattPower, roundf(o.batt));
    r.add(pv::Field::EfChgDsgState, o.chgState);
    r.add(pv::Field::EfSysGrid, roundf(o.grid));
    r.add(pv::Field::EfSysLoad, roundf(o.house));
    r.add(pv::Field::EfGridConn, roundf(o.stream));
    r.add(pv::Field::EfSysGridConn, roundf(o.stream));
    r.add(pv::Field::EfSchuko1, roundf(o.schuko1));
    r.add(pv::Field::EfSchuko2, roundf(o.schuko2));
    r.add(pv::Field::EfMasterState, f.slave ? 2 : 1);
    r.add(pv::Field::EfDeviceCount, 1);
    r.add(pv::Field::EfWifiRssi, o.rssi);
    efApplyUpdates(r, true);
    efSetState(SrcState::Online, "Simulation", true);
  }

 private:
  void restart(const SimState& st, uint64_t now) {
    gen_ = st.gen;
    base_ = wallClock();
    float startMin = 12 * 60;
    int doy = 0;
    if (base_) {
      struct tm tmv;
      localtime_r(&base_, &tmv);
      startMin = tmv.tm_hour * 60 + tmv.tm_min;
      doy = tmv.tm_yday + 1;
    }
    if (st.startMin >= 0) startMin = st.startMin;
    sim_.begin(st.scenario, startMin, doy, esp_random());
    startedMs_ = now;
    efLast_ = 0;
  }
  pv::Simulator sim_;
  pv::EcoflowParseResult res_;  // nicht auf dem (kleinen) Stapel der Aufgabe
  uint64_t last_ = 0, startedMs_ = 0, efLast_ = 0;
  uint32_t gen_ = UINT32_MAX;
  time_t base_ = 0;
};

}  // namespace

static void simTask(void*) {
  SimSource* s = new (std::nothrow) SimSource();
  LOGI("sim", "Simulations-Aufgabe läuft");
  for (;;) {
    {
      StateLock l;
      if (!g.sim.active || !s) {  // unter Sperre: simStart sieht dann sicher, dass es eine neue Aufgabe braucht
        g_simTask = nullptr;
        break;
      }
    }
    diag::mark(diag::kEf, "Simulation");
    s->loop();
  }
  if (!s) simStop("zu wenig freier Speicher");
  delete s;
  vTaskDelete(nullptr);
}
