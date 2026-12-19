#include "calc.h"

#include <cmath>

namespace pv {

Fresh freshness(uint64_t ageMs, uint16_t oldS, uint16_t missingS) {
  if (ageMs == UINT64_MAX) return Fresh::Missing;
  if (ageMs > static_cast<uint64_t>(missingS) * 1000ULL) return Fresh::Missing;
  if (ageMs > static_cast<uint64_t>(oldS) * 1000ULL) return Fresh::Old;
  return Fresh::Ok;
}

static Fresh worst(Fresh a, Fresh b) { return static_cast<uint8_t>(a) > static_cast<uint8_t>(b) ? a : b; }
static time_t older(time_t a, time_t b) {
  if (a == 0) return b;
  if (b == 0) return a;
  return a < b ? a : b;
}

float Calculator::Ema::step(float x, float keepPerS, float dtS) {
  if (!init || keepPerS <= 0.0f) {
    v = x;
    init = true;
    return v;
  }
  float keep = std::pow(keepPerS, dtS > 0 ? dtS : 1.0f);
  // Große Sprünge (> 30 %) sofort übernehmen, damit Ein-/Ausschalten nicht "nachläuft"
  float diff = std::fabs(x - v);
  if (diff > 300.0f && diff > 0.3f * std::fabs(v)) keep = 0;
  v = keep * v + (1.0f - keep) * x;
  return v;
}

void Calculator::reset() {
  sun_ = house_ = grid_ = stream_ = batt_ = Ema();
}

namespace {

Quantity efQuantity(const DataStore& ds, Field f, const CalcSettings& s, uint64_t now, float sign = 1.0f) {
  Quantity q;
  const auto& v = ds.get(f);
  q.fresh = freshness(ds.ageMs(f, now), s.efOldS, s.efMissingS);
  if (!v.has) q.fresh = Fresh::Missing;
  q.w = v.value * sign;
  q.origin = Origin::Ecoflow;
  q.lastEpoch = v.epoch;
  return q;
}

}  // namespace

Model Calculator::compute(const DataStore& ds, const CalcSettings& s, uint64_t now, float dtS) {
  Model m;
  // Haupt-/Nebengerät zuerst: Ein Nebengerät sendet die Systemwerte (515-518, 262, 992) als 0,0.
  // Echter Mitschnitt BK11 (Nebengerät): 262 = 0,0, 517 = 0,0 bei 26 % eigenem Akku.
  {
    Quantity ms = efQuantity(ds, Field::EfMasterState, s, now);
    m.efSlave = ms.shown() && ms.w > 1.5f && ms.w < 2.5f;
  }
  const float keep = s.smoothing < 0 ? 0 : (s.smoothing > 0.95f ? 0.95f : s.smoothing);

  // --- Sonne
  m.sun = efQuantity(ds, Field::EfPvSum, s, now);
  if (m.efSlave) m.sun.fresh = Fresh::Missing;  // Systemwert, beim Nebengerät 0,0 -> nicht anzeigen
  if (m.sun.shown()) {
    if (m.sun.w < 0) m.sun.w = 0;  // PV kann nicht negativ sein (Messrauschen)
    if (m.sun.w > 20000) m.sun.fresh = Fresh::Missing;  // unplausibel
  }
  const Field pvF[4] = {Field::EfPv1, Field::EfPv2, Field::EfPv3, Field::EfPv4};
  for (int i = 0; i < 4; ++i) {
    m.pv[i] = efQuantity(ds, pvF[i], s, now);
    if (m.pv[i].w < 0) m.pv[i].w = 0;
  }

  // --- Akku
  Quantity socC = efQuantity(ds, Field::EfCmsBattSoc, s, now);
  Quantity socB = efQuantity(ds, Field::EfBmsBattSoc, s, now);
  Quantity socP = efQuantity(ds, Field::EfPackSoc, s, now);
  // Manche Ultra-Firmware meldet cmsBattSoc = 0 und den echten Wert nur in soc (HA #923);
  // ein Nebengerät meldet 262 immer als 0 -> dann eigener Akku (242), zuletzt BMS-Herzschlag
  if (socC.shown() && socC.w > 0.5f && !m.efSlave) m.soc = socC;
  else if (socB.shown()) m.soc = socB;
  else if (socP.shown()) m.soc = socP;
  else m.soc = socC;
  if (m.soc.shown() && (m.soc.w < 0 || m.soc.w > 100)) m.soc.fresh = Fresh::Missing;

  m.battPower = efQuantity(ds, Field::EfBattPower, s, now, s.invertBattery ? -1.0f : 1.0f);
  if (m.efSlave) m.battPower.fresh = Fresh::Missing;
  Quantity st = efQuantity(ds, Field::EfChgDsgState, s, now);
  if (st.shown() && st.w > 0.5f && st.w < 2.5f) {
    m.battDir = st.w > 1.5f ? BattDir::Charging : BattDir::Discharging;
    // Richtung aus dem Status ist verlässlicher als das Vorzeichen
    m.battPower.w = std::fabs(m.battPower.w) * (m.battDir == BattDir::Charging ? 1.0f : -1.0f);
  } else if (m.battPower.shown()) {
    if (m.battPower.w > 10) m.battDir = BattDir::Charging;
    else if (m.battPower.w < -10) m.battDir = BattDir::Discharging;
    else m.battDir = BattDir::Idle;
  }
  if (st.shown() && st.w < 0.5f) m.battDir = BattDir::Idle;

  // --- Stream am Hausnetz
  m.stream = efQuantity(ds, Field::EfGridConn, s, now, s.invertStream ? -1.0f : 1.0f);
  {
    // Mehrere Streams im Verbund: Das Hauptgerät meldet in 992 die Summe aller Geräte am Hausnetz,
    // 616 nur sein eigenes. Vorzeichen wie 616 angenommen (am Verbund noch zu bestätigen).
    Quantity cnt = efQuantity(ds, Field::EfDeviceCount, s, now);
    Quantity sys = efQuantity(ds, Field::EfSysGridConn, s, now, s.invertStream ? -1.0f : 1.0f);
    if (!m.efSlave && cnt.shown() && cnt.w > 1.5f && sys.fresh == Fresh::Ok) m.stream = sys;
  }

  // --- Steckdosen
  Quantity s1 = efQuantity(ds, Field::EfSchuko1, s, now), s2 = efQuantity(ds, Field::EfSchuko2, s, now);
  m.schuko.w = (s1.shown() ? std::fabs(s1.w) : 0) + (s2.shown() ? std::fabs(s2.w) : 0);
  m.schuko.fresh = (s1.shown() || s2.shown()) ? worst(s1.shown() ? s1.fresh : Fresh::Ok, s2.shown() ? s2.fresh : Fresh::Ok)
                                              : Fresh::Missing;
  m.schuko.origin = Origin::Ecoflow;

  // --- Netz
  Quantity sh;
  {
    const auto& v = ds.get(Field::ShellyGrid);
    sh.fresh = v.has ? freshness(ds.ageMs(Field::ShellyGrid, now), s.shOldS, s.shMissingS) : Fresh::Missing;
    sh.w = v.value * (s.invertShelly ? -1.0f : 1.0f);
    sh.origin = Origin::Shelly;
    sh.lastEpoch = v.epoch;
  }
  Quantity efg = efQuantity(ds, Field::EfSysGrid, s, now, s.invertEfGrid ? -1.0f : 1.0f);
  if (m.efSlave) efg.fresh = Fresh::Missing;
  switch (s.gridSource) {
    case GridSource::ShellyOnly: m.grid = sh; break;
    case GridSource::EcoflowOnly: m.grid = efg; break;
    default:
      // Shelly bevorzugt (lokal, schneller); alt-aber-da schlägt EcoFlow nur, wenn EcoFlow nicht frisch ist
      if (sh.fresh == Fresh::Ok) m.grid = sh;
      else if (efg.fresh == Fresh::Ok) m.grid = efg;
      else if (sh.shown()) m.grid = sh;
      else m.grid = efg;
  }
  if (m.grid.shown() && std::fabs(m.grid.w) > 50000) m.grid.fresh = Fresh::Missing;

  // --- Haus
  Quantity efh = efQuantity(ds, Field::EfSysLoad, s, now);
  if (m.efSlave) efh.fresh = Fresh::Missing;
  m.efHouseValid = efh.shown();
  m.efHouseRaw = efh.w;
  Quantity calc;
  calc.origin = Origin::Calculated;
  if (m.grid.shown() && m.stream.shown()) {
    calc.w = m.grid.w + m.stream.w;
    calc.fresh = worst(m.grid.fresh, m.stream.fresh);
    calc.lastEpoch = older(m.grid.lastEpoch, m.stream.lastEpoch);
    m.calcHouseValid = true;
    m.calcHouseRaw = calc.w;
  }
  switch (s.houseMode) {
    case HouseMode::Ecoflow: m.house = efh; break;
    case HouseMode::Calculated: m.house = calc; break;
    default: m.house = (efh.fresh == Fresh::Ok || !calc.shown()) ? efh : calc;
  }
  if (m.house.shown() && s.schukoInHouse && m.schuko.shown()) m.house.w += m.schuko.w;
  // Plausibilität: leicht negativ = zeitlicher Versatz -> 0; deutlich negativ = nicht anzeigen
  if (m.house.shown()) {
    if (m.house.w < -50) m.house.fresh = Fresh::Missing;
    else if (m.house.w < 0) m.house.w = 0;
    if (m.house.w > 50000) m.house.fresh = Fresh::Missing;
  }


  // --- Glättung (nur frische Werte; bei Fehlen zurücksetzen)
  auto smooth = [&](Quantity& q, Ema& e) {
    if (!q.shown()) {
      e.init = false;
      return;
    }
    q.w = e.step(q.w, keep, dtS);
  };
  smooth(m.sun, sun_);
  smooth(m.house, house_);
  smooth(m.grid, grid_);
  smooth(m.stream, stream_);
  smooth(m.battPower, batt_);
  return m;
}

}  // namespace pv
