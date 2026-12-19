// Demo-Modus: simulierte Werte für Anzeige- und Fehlertests ohne Hardware/Konto.
// Szenarien (Einstellung system.demoScenario):
//   0 normaler Tag   1 EcoFlow-Werte veralten   2 Shelly fehlt
//   3 Login abgelehnt   4 Stream offline   5 viel Sonne (Tipp)
#include <cmath>

#include "ecoflow_source.h"

namespace {

class DemoSource : public EcoflowSource {
 public:
  const char* name() const override { return "Demo (simulierte Werte)"; }
  void loop(const pv::Settings& cfg) override {
    uint64_t now = nowMs();
    if (now - last_ < 2000) {
      vTaskDelay(pdMS_TO_TICKS(100));
      return;
    }
    last_ = now;
    int sc = cfg.demoScenario;
    if (sc == 3) {
      efSetState(SrcState::AuthError, "Demo: Login abgelehnt");
      return;
    }
    if (sc == 4) {
      StateLock l;
      g.ef.deviceOffline = true;
      g.ef.state = SrcState::DeviceOffline;
      strcpy(g.ef.detail, "Demo: Stream offline");
      return;
    }
    if (sc == 1 && now > 20000) {  // nach 20 s keine neuen Werte mehr
      efSetState(SrcState::NoData, "Demo: Werte veralten");
      return;
    }
    // Tageskurve: Sonne nach Uhrzeit (oder Laufzeit, falls Uhr fehlt)
    float hour;
    time_t t = wallClock();
    if (t) {
      struct tm tmv;
      localtime_r(&t, &tmv);
      hour = tmv.tm_hour + tmv.tm_min / 60.0f;
    } else {
      hour = 6.0f + fmodf(now / 60000.0f, 14.0f);  // 1 min = 1 h
    }
    float sun = hour > 6 && hour < 20 ? sinf((hour - 6) / 14.0f * 3.14159f) : 0;
    float pv = (sc == 5 ? 1800.0f : 1100.0f) * sun * (0.9f + 0.1f * sinf(now / 7000.0f));
    float house = 280 + 120 * sinf(now / 23000.0f) + (fmodf(now / 1000.0f, 300) < 30 ? 1800 : 0);
    soc_ += (pv - house) * 2.0f / 3600.0f / 19.2f;  // 1,92 kWh
    if (soc_ > 100) soc_ = 100;
    if (soc_ < 5) soc_ = 5;
    float stream = house < 800 ? house : 800;  // Einspeisegrenze 800 W
    float batt = pv - stream;                   // + lädt
    if (soc_ >= 100 && batt > 0) {
      stream = pv < 800 ? pv : 800;
      batt = 0;
    }
    float grid = house - stream;
    pv::EcoflowParseResult r;
    r.frames = 1;
    r.add(pv::Field::EfPvSum, pv);
    r.add(pv::Field::EfPv1, pv * 0.34f);
    r.add(pv::Field::EfPv2, pv * 0.33f);
    r.add(pv::Field::EfPv3, pv * 0.33f);
    r.add(pv::Field::EfCmsBattSoc, soc_);
    r.add(pv::Field::EfBattPower, batt);
    r.add(pv::Field::EfChgDsgState, batt > 10 ? 2 : (batt < -10 ? 1 : 0));
    r.add(pv::Field::EfGridConn, stream);
    r.add(pv::Field::EfSysLoad, house);
    r.add(pv::Field::EfSysGrid, grid);
    r.add(pv::Field::EfMasterState, 1);
    efApplyUpdates(r);
    if (sc != 2) storeValue(pv::Field::ShellyGrid, grid + 15 * sinf(now / 3000.0f));
  }

 private:
  uint64_t last_ = 0;
  float soc_ = 60;
};

}  // namespace

EcoflowSource* createDemoSource() { return new DemoSource(); }
