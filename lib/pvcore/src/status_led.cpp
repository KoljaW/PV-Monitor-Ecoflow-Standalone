#include "status_led.h"

#include <cmath>

namespace pv {

LedSettings::LedSettings() {
  for (int i = 0; i < kLedConds; ++i) rules[i].prio = static_cast<uint8_t>(i + 1);
  rules[static_cast<int>(LedCond::Fault)].pattern = LedPattern::Flash;  // Störung: kurzes Aufblitzen
  rules[static_cast<int>(LedCond::Tip)].pattern = LedPattern::On;       // viel Sonne: an (wie die Tipp-Seite)
}

const char* ledCondName(LedCond c) {
  switch (c) {
    case LedCond::Fault: return "Störung (Meldung auf dem Display)";
    case LedCond::NoWifi: return "Kein WLAN";
    case LedCond::Cloud: return "EcoFlow-Verbindung gestört";
    case LedCond::Stale: return "Werte veraltet";
    case LedCond::SetupAp: return "Einrichtungs-Hotspot offen";
    case LedCond::Tip: return "Viel Sonne (Tipp)";
    case LedCond::Export: return "Einspeisung";
    case LedCond::Import: return "Strombezug aus dem Netz";
    case LedCond::SunOn: return "Sonne liefert";
    case LedCond::Charging: return "Akku lädt";
    case LedCond::Discharging: return "Akku liefert";
    case LedCond::SocLow: return "Akku fast leer";
    case LedCond::SocFull: return "Akku voll";
    case LedCond::HouseHigh: return "Hoher Verbrauch";
    case LedCond::Always: return "Immer (Grundzustand)";
    default: return "?";
  }
}

static float pulse(uint64_t t, uint32_t periodMs) {
  float ph = static_cast<float>(t % periodMs) / periodMs;
  float v = 0.5f - 0.5f * std::cos(2.0f * 3.14159265f * ph);  // 0..1..0
  return v;
}

float ledPatternLevel(LedPattern p, uint64_t t, uint8_t dimPct) {
  switch (p) {
    case LedPattern::On: return 1.0f;
    case LedPattern::Dim: return dimPct / 100.0f;
    case LedPattern::BlinkSlow: return (t % 2000) < 1000 ? 1.0f : 0.0f;
    case LedPattern::BlinkFast: return (t % 250) < 125 ? 1.0f : 0.0f;
    case LedPattern::Flash: return (t % 2000) < 150 ? 1.0f : 0.0f;
    case LedPattern::DoubleFlash: {
      uint32_t x = t % 2500;
      return (x < 120 || (x >= 300 && x < 420)) ? 1.0f : 0.0f;
    }
    case LedPattern::PulseSlow: return pulse(t, 4000);
    case LedPattern::PulseFast: return pulse(t, 1500);
    case LedPattern::Heartbeat: {
      uint32_t x = t % 1400;
      if (x < 120) return 1.0f;
      if (x >= 250 && x < 370) return 0.6f;
      return 0.0f;
    }
    default: return 0.0f;
  }
}

// Schwellwert mit Hysterese: an ab 'on', aus unter 'off' (on > off), ungültig -> aus
static bool hyst(bool& st, bool valid, float v, float on, float off) {
  if (!valid) st = false;
  else if (v > on) st = true;
  else if (v < off) st = false;
  return st;
}

uint8_t StatusLed::update(const LedSettings& s, const Model& m, const LedInput& in) {
  uint8_t maxPct = s.maxPct > 100 ? 100 : s.maxPct;

  // --- Bedingungen auswerten
  const uint32_t cloudBits = (1u << E_CLOUD) | (1u << E_AUTH) | (1u << E_STREAM_OFFLINE) | (1u << E_SN);
  bool gridOk = m.grid.fresh == Fresh::Ok;
  bool socOk = m.soc.fresh != Fresh::Missing;
  bool c[kLedConds] = {};
  c[static_cast<int>(LedCond::Fault)] = in.message != E_NONE;
  c[static_cast<int>(LedCond::NoWifi)] = (in.errorMask & (1u << E_WIFI)) != 0;
  c[static_cast<int>(LedCond::Cloud)] = (in.errorMask & cloudBits) != 0;
  c[static_cast<int>(LedCond::Stale)] = m.soc.fresh != Fresh::Ok || m.grid.fresh != Fresh::Ok;
  c[static_cast<int>(LedCond::SetupAp)] = in.apActive;
  c[static_cast<int>(LedCond::Tip)] = in.tipActive;
  // Einspeisung: Netzwert negativ
  c[static_cast<int>(LedCond::Export)] = hyst(exportOn_, gridOk, -m.grid.w, s.exportW, s.exportW * 0.7f);
  c[static_cast<int>(LedCond::Import)] =
      hyst(importOn_, gridOk, m.grid.w, s.importOnW, s.importOffW < s.importOnW ? s.importOffW : s.importOnW);
  c[static_cast<int>(LedCond::SunOn)] = hyst(sunOn_, m.sun.fresh == Fresh::Ok, m.sun.w, s.sunW, s.sunW * 0.7f);
  c[static_cast<int>(LedCond::Charging)] = socOk && m.battDir == BattDir::Charging;
  c[static_cast<int>(LedCond::Discharging)] = socOk && m.battDir == BattDir::Discharging;
  // fast leer: an unter socLowPct, aus ab +3 %
  c[static_cast<int>(LedCond::SocLow)] = hyst(lowOn_, socOk, -m.soc.w, -static_cast<float>(s.socLowPct),
                                              -static_cast<float>(s.socLowPct) - 3.0f);
  c[static_cast<int>(LedCond::SocFull)] =
      hyst(fullOn_, socOk, m.soc.w, s.socFullPct - 0.5f, s.socFullPct - 3.0f);
  c[static_cast<int>(LedCond::HouseHigh)] =
      hyst(houseOn_, m.house.fresh == Fresh::Ok, m.house.w, s.houseHighW, s.houseHighW * 0.9f);
  c[static_cast<int>(LedCond::Always)] = true;

  state_ = 0;
  int best = -1;
  for (int i = 0; i < kLedConds; ++i) {
    if (!c[i]) continue;
    state_ |= 1u << i;
    if (s.rules[i].pattern == LedPattern::Off) continue;
    if (best < 0 || s.rules[i].prio < s.rules[best].prio) best = i;
  }
  active_ = best;

  // --- Grundhelligkeit: mit der Beleuchtung mitdimmen
  uint8_t pct = maxPct;
  bool night = false;
  if (s.followDisplay && !in.testActive) {
    if (!in.displayOn || in.displayPct == 0) {
      // Display aus (dunkel/Nacht): Nachtlicht im Taster (oder aus)
      if (s.nightPct == 0) return 0;
      night = true;
    }
    uint32_t p = static_cast<uint32_t>(maxPct) * in.displayPct / 100u;
    pct = static_cast<uint8_t>(p < 3 ? 3 : p);  // ganz schwach bleibt sichtbar
    if (pct > maxPct) pct = maxPct;
  }

  LedPattern pat = in.testActive ? in.testPattern : (best >= 0 ? s.rules[best].pattern : LedPattern::Off);
  int key = in.testActive ? 100 + static_cast<int>(pat) : best;
  if (key != lastActive_) {  // neues Muster beginnt von vorn (z. B. sofort mit dem Blitz)
    lastActive_ = key;
    since_ = in.nowMs;
  }
  float lvl = ledPatternLevel(pat, in.nowMs - since_, s.dimPct);
  if (night) {
    // ruhiges Glimmen; mit nightPattern schwankt es im Takt des Musters zwischen 35 und 100 %
    uint8_t n = s.nightPct < maxPct ? s.nightPct : maxPct;
    if (n == 0) return 0;
    float k = s.nightPattern && best >= 0 && pat != LedPattern::Off ? 0.35f + 0.65f * lvl : 1.0f;
    long v = std::lround(n * k);
    return static_cast<uint8_t>(v < 1 ? 1 : v);
  }
  return static_cast<uint8_t>(std::lround(pct * lvl));
}

}  // namespace pv
