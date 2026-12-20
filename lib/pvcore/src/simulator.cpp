#include "simulator.h"

#include <cmath>

namespace pv {

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kCapWh = 1920;       // Akku (Annahme: eine Stream Ultra, 1,92 kWh)
constexpr float kMaxChargeW = 1200;  // Annahme
constexpr float kMaxOutW = 800;      // Einspeisegrenze am Hausnetz
constexpr float kMinSoc = 10;        // Entladegrenze (Annahme)
constexpr float kEff = 0.95f;        // Lade-/Entladewirkungsgrad (Annahme)

// Eingänge: Spitzenleistung und Ausrichtung (Stunden Versatz zum Mittag: Ost < 0 < West)
constexpr float kPvPeak[4] = {460, 460, 420, 380};
constexpr float kPvOffsetH[4] = {0, 0, -2.5f, 2.5f};
constexpr float kPvMaxW = 500;  // je Eingang (Annahme)

struct Appliance {
  const char* name;
  uint16_t w;
  uint16_t minS, maxS;
  uint8_t fromH, toH;
  float perHour;  // erwartete Starts je Stunde im Zeitfenster
  uint8_t kind;   // 0 gleichmäßig, 1 taktet (Herdplatte), 2 heizt zu Beginn (Waschmaschine), 3 heizt in der Mitte (Spüler)
};

constexpr Appliance kAppl[] = {
    {"Wasserkocher", 2000, 100, 240, 6, 22, 0.30f, 0},
    {"Kaffeemaschine", 1300, 60, 150, 6, 10, 0.60f, 0},
    {"Mikrowelle", 900, 90, 300, 11, 21, 0.20f, 0},
    {"Herd", 1800, 900, 2700, 11, 19, 0.18f, 1},
    {"Waschmaschine", 2100, 3600, 5400, 8, 18, 0.07f, 2},
    {"Spülmaschine", 1950, 2700, 4800, 12, 23, 0.07f, 3},
    {"Staubsauger", 750, 300, 1200, 9, 19, 0.08f, 0},
    {"Föhn", 1600, 120, 420, 6, 23, 0.10f, 0},
    {"Fernseher", 110, 3600, 10800, 17, 23, 0.25f, 0},
    {"Computer", 160, 1800, 9000, 8, 23, 0.15f, 0},
};
constexpr int kApplCount = sizeof kAppl / sizeof kAppl[0];

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

float seasonCos(int doy) { return std::cos(2 * kPi * (doy - 172) / 365.0f); }  // +1 Mittsommer, -1 Mittwinter

float startSoc(uint8_t sc) {
  switch (static_cast<SimScenario>(sc)) {
    case SimScenario::Sunny: return 70;
    case SimScenario::Overcast: return 35;
    case SimScenario::BattLow: return 12;
    case SimScenario::BattFull: return 97;
    default: return 55;
  }
}

float cloudTarget(uint8_t sc) {
  switch (static_cast<SimScenario>(sc)) {
    case SimScenario::Sunny:
    case SimScenario::BattFull: return 0.04f;
    case SimScenario::Overcast: return 0.88f;
    case SimScenario::BattLow: return 0.6f;
    default: return 0.4f;
  }
}

}  // namespace

const char* simScenarioName(uint8_t sc) {
  static const char* const n[] = {"wechselhaft",          "sonniger Tag",       "trüber Tag",
                                  "Akku fast leer",       "Akku voll",          "viel Verbrauch",
                                  "Störung: EcoFlow-Werte veralten", "Störung: Speicher offline",
                                  "Störung: EcoFlow-Zugang abgelehnt", "Störung: Shelly antwortet nicht",
                                  "Speicher als Nebengerät"};
  return sc < kSimScenarios ? n[sc] : "?";
}

SimFaults simFaults(uint8_t sc) {
  SimFaults f;
  switch (static_cast<SimScenario>(sc)) {
    case SimScenario::EfStale: f.efStale = true; break;
    case SimScenario::StreamOffline: f.efOffline = true; break;
    case SimScenario::EfAuth: f.efAuth = true; break;
    case SimScenario::ShellyDown: f.shellyDown = true; break;
    case SimScenario::Slave: f.slave = true; break;
    default: break;
  }
  return f;
}

void Simulator::begin(uint8_t scenario, float startMin, int dayOfYear, uint32_t seed) {
  sc_ = scenario < kSimScenarios ? scenario : 0;
  min_ = clampf(startMin, 0, 1439.9f);
  day_ = 0;
  doy_ = dayOfYear >= 1 && dayOfYear <= 366 ? dayOfYear : 172;
  rng_ = seed ? seed : 0x9E3779B9u;
  cloudTarget_ = cloudTarget(sc_);
  cloud_ = cloudTarget_;
  shadeLeft_ = shadeDepth_ = 0;
  fridgeT_ = rnd() * 2400;
  soc_ = startSoc(sc_);
  out_ = 0;
  rssiDrift_ = 0;
  imp_ = 4321000;  // Zählerstände wie bei einem länger laufenden Shelly
  exp_ = 1234000;
  for (auto& l : loads_) l = Load();
  o_ = SimOutput();
  for (int i = 0; i < 6; ++i) substep(5);  // einschwingen (Regelung, Verbraucher)
}

float Simulator::rnd() {
  rng_ ^= rng_ << 13;
  rng_ ^= rng_ >> 17;
  rng_ ^= rng_ << 5;
  return (rng_ & 0xFFFFFF) / 16777216.0f;
}

float Simulator::clearSky(float minute) const {
  float c = seasonCos(doy_);
  float dayLenH = 12 + 4.2f * c;  // Deutschland: ca. 8 h im Winter, 16 h im Sommer
  float noonH = 13.0f + 0.25f * c;  // Sommerzeit verschiebt den Mittag
  float amp = 0.62f + 0.38f * c;    // Winter: flache Sonne, wenig Leistung
  float h = minute / 60.0f;
  float x = (h - (noonH - dayLenH / 2)) / dayLenH;
  if (x <= 0 || x >= 1) return 0;
  return amp * std::pow(std::sin(kPi * x), 1.25f);
}

void Simulator::step(float simS) {
  while (simS > 0) {
    float d = simS > 5 ? 5 : simS;
    substep(d);
    simS -= d;
  }
}

float Simulator::houseLoad(float dt) {
  bool high = sc_ == static_cast<uint8_t>(SimScenario::HighLoad);
  int hour = static_cast<int>(min_ / 60);
  float w = high ? 180 : 115;  // Grundlast (Router, Bereitschaft …)
  ph_[0] = w * 0.4f;
  ph_[1] = w * 0.35f;
  ph_[2] = w * 0.25f;
  // Kühlschrank: 15 min an, 25 min aus
  fridgeT_ += dt;
  if (fridgeT_ >= 2400) fridgeT_ -= 2400;
  if (fridgeT_ < 900) {
    w += 85;
    ph_[1] += 85;
  }
  // Licht am Abend und am Morgen, wenn es dunkel ist
  if (hour >= 6 && hour < 23 && clearSky(min_) < 0.12f) {
    w += 120;
    ph_[2] += 120;
  }
  // Geräte starten zufällig je nach Tageszeit
  float mult = high ? 3.0f : 1.0f;
  for (int t = 0; t < kApplCount; ++t) {
    const Appliance& a = kAppl[t];
    if (hour < a.fromH || hour >= a.toH) continue;
    if (rnd() >= a.perHour * mult * dt / 3600.0f) continue;
    bool running = false;
    Load* free = nullptr;
    for (auto& l : loads_) {
      if (l.type == t) running = true;
      if (l.type == 255 && !free) free = &l;
    }
    if (running || !free) continue;
    free->type = static_cast<uint8_t>(t);
    free->left = a.minS + rnd() * (a.maxS - a.minS);
    free->age = 0;
  }
  float biggest = 0;
  const char* dev = fridgeT_ < 900 ? "Kühlschrank" : "";
  for (auto& l : loads_) {
    if (l.type == 255) continue;
    const Appliance& a = kAppl[l.type];
    float p = a.w;
    float total = l.age + l.left;
    switch (a.kind) {
      case 1: p = std::fmod(l.age, 90.0f) < 50 ? a.w : 60; break;            // Herdplatte taktet
      case 2: p = l.age < 0.25f * total ? a.w : (std::fmod(l.age, 60.0f) < 40 ? 300 : 40); break;  // Waschen
      case 3: p = (l.age > 0.15f * total && l.age < 0.45f * total) ? a.w : 60; break;            // Spülen
      default: break;
    }
    p *= 0.97f + 0.06f * rnd();
    w += p;
    ph_[l.type % 3] += p;  // jedes Gerät hängt an einer festen Phase
    if (p > biggest) {
      biggest = p;
      dev = a.name;
    }
    l.age += dt;
    l.left -= dt;
    if (l.left <= 0) l.type = 255;
  }
  o_.device = dev;
  return w;
}

void Simulator::substep(float dt) {
  // --- Uhr
  min_ += dt / 60.0f;
  if (min_ >= 1440) {
    min_ -= 1440;
    ++day_;
    doy_ = doy_ >= 365 ? 1 : doy_ + 1;
  }

  // --- Wetter: Bewölkung wandert langsam, einzelne Wolken ziehen durch
  cloud_ += (cloudTarget_ - cloud_) * clampf(dt / 1800.0f, 0, 1) + (rnd() - 0.5f) * 0.04f * std::sqrt(dt / 60.0f);
  cloud_ = clampf(cloud_, 0, 1);
  if (shadeLeft_ > 0) {
    shadeLeft_ -= dt;
  } else if (rnd() < 12 * cloudTarget_ * (1 - cloudTarget_) * dt / 3600.0f + 0.2f * dt / 3600.0f) {
    shadeLeft_ = 40 + rnd() * 360;
    shadeDepth_ = 0.3f + rnd() * 0.45f;
  }
  float trans = 1 - 0.85f * cloud_;
  if (shadeLeft_ > 0) trans *= 1 - shadeDepth_;
  if (trans < 0.12f) trans = 0.12f;  // Streulicht

  // --- Sonne je Eingang
  float c = seasonCos(doy_);
  float dayLenH = 12 + 4.2f * c, noonH = 13.0f + 0.25f * c;
  float cs = clearSky(min_);
  float pvSum = 0;
  float pv[4];
  for (int i = 0; i < 4; ++i) {
    float rel = (min_ / 60.0f - noonH - kPvOffsetH[i]) / (dayLenH / 2);
    float dir = std::cos(kPi / 2 * clampf(rel, -1, 1));
    float p = cs > 0 ? kPvPeak[i] * cs * (0.3f + 0.7f * dir) * trans * (0.99f + 0.02f * rnd()) : 0;
    if (sc_ == static_cast<uint8_t>(SimScenario::Sunny) || sc_ == static_cast<uint8_t>(SimScenario::BattFull))
      p *= 1.1f;
    pv[i] = clampf(p, 0, kPvMaxW);
    pvSum += pv[i];
  }

  // --- Verbraucher
  float house = houseLoad(dt);
  // Gefriertruhe an Steckdose 1 der Stream: 20 min an, 40 min aus
  float sch1 = std::fmod(fridgeT_ + 600, 3600.0f) < 1200 ? 70 * (0.97f + 0.06f * rnd()) : 0;
  float sch2 = 0;

  // --- Stream: regelt auf ca. 10 W Netzbezug, höchstens 800 W, Akku puffert (vereinfachtes Modell)
  bool canDis = soc_ > kMinSoc;
  float target = clampf(house - 10, 0, kMaxOutW);
  if (soc_ >= 99.9f) target = clampf(target > pvSum - sch1 ? target : pvSum - sch1, 0, kMaxOutW);  // voll: einspeisen
  float maxOut = clampf(pvSum - sch1 + (canDis ? 2000 : 0), 0, kMaxOutW);
  if (target > maxOut) target = maxOut;
  out_ += (target - out_) * clampf(dt / 6.0f, 0, 1);  // Regelung ist träge (Lastsprünge sieht man kurz im Netz)
  if (out_ > maxOut) out_ = maxOut;
  float batt = pvSum - sch1 - out_;
  if (batt > kMaxChargeW || (soc_ >= 99.9f && batt > 0)) {  // Akku nimmt nicht mehr auf: Sonne wird abgeregelt
    float keep = soc_ >= 99.9f ? 0 : kMaxChargeW;
    float use = pvSum - (batt - keep);
    float k = pvSum > 0 ? use / pvSum : 0;
    for (auto& p : pv) p *= k;
    pvSum = use;
    batt = keep;
  }
  if (!canDis && batt < 0) {  // leer: nur noch, was die Sonne liefert
    out_ = clampf(pvSum - sch1, 0, kMaxOutW);
    if (pvSum < sch1) sch1 = pvSum;
    batt = 0;
  }
  float e = batt * dt / 3600.0f;
  soc_ += (batt > 0 ? e * kEff : e / kEff) / kCapWh * 100;
  soc_ = clampf(soc_, 0, 100);

  // --- WLAN der Stream
  rssiDrift_ = clampf(rssiDrift_ + (rnd() - 0.5f) * 0.6f * std::sqrt(dt), -6, 6);

  for (int i = 0; i < 4; ++i) o_.pv[i] = pv[i];
  o_.pvSum = pvSum;
  o_.house = house;
  o_.stream = out_;
  o_.batt = batt;
  o_.soc = soc_;
  float noise = (rnd() - 0.5f) * 12;
  o_.grid = house - out_ + noise;
  // Shelly je Phase: Stream speist auf L1 ein (Annahme), der Zähler saldiert die Summe
  o_.phaseW[0] = ph_[0] - out_ + noise;
  o_.phaseW[1] = ph_[1];
  o_.phaseW[2] = ph_[2];
  for (int i = 0; i < 3; ++i) o_.phaseV[i] = 231.5f + (i - 1) * 0.8f + rssiDrift_ * 0.3f - o_.phaseW[i] * 0.0015f;
  if (o_.grid > 0) imp_ += o_.grid * dt / 3600.0;
  else exp_ += -o_.grid * dt / 3600.0;
  o_.importWh = imp_;
  o_.exportWh = exp_;
  o_.schuko1 = sch1;
  o_.schuko2 = sch2;
  o_.rssi = static_cast<int>(std::lround(-58 + rssiDrift_ + (rnd() - 0.5f) * 3));
  o_.chgState = batt > 10 ? 2 : (batt < -10 ? 1 : 0);
  o_.cloud = cloud_;
}

}  // namespace pv
