#include "status_led.h"

namespace pv {

uint8_t StatusLed::update(const LedSettings& s, const Model& m, const LedInput& in) {
  uint8_t maxPct = s.maxPct > 100 ? 100 : s.maxPct;
  if (in.testActive) return (in.nowMs / 250) % 2 ? maxPct : 0;  // 2 Hz, unabhängig von allem anderen

  // Zustand der gewählten Anzeige
  switch (s.mode) {
    case LedMode::Surplus: lit_ = in.tipActive; break;
    case LedMode::GridImport:
      // Hysterese: an ab importOnW Bezug, aus unter importOffW (kein Flackern um 0 W herum)
      if (m.grid.fresh != Fresh::Ok) importOn_ = false;
      else if (m.grid.w > s.importOnW) importOn_ = true;
      else if (m.grid.w < s.importOffW) importOn_ = false;
      lit_ = importOn_;
      break;
    case LedMode::Charging: lit_ = m.battDir == BattDir::Charging && m.soc.fresh != Fresh::Missing; break;
    default: lit_ = false; break;
  }
  if (s.mode == LedMode::Off) return 0;

  // Helligkeit: mit der Beleuchtung mitdimmen; ist das Display aus (dunkel/Nacht), bleibt auch die LED aus
  uint8_t pct = maxPct;
  if (s.followDisplay) {
    if (!in.displayOn || in.displayPct == 0) return 0;
    uint32_t p = static_cast<uint32_t>(maxPct) * in.displayPct / 100u;
    pct = static_cast<uint8_t>(p < 3 ? 3 : p);  // ganz schwach bleibt sichtbar
    if (pct > maxPct) pct = maxPct;
  }

  // Störung: kurzes Aufblitzen alle 2 s hat Vorrang (auch in den anderen Modi)
  bool fault = in.message != E_NONE;
  if (fault && (s.faultBlink || s.mode == LedMode::FaultOnly)) return (in.nowMs % 2000) < 150 ? pct : 0;
  if (s.mode == LedMode::FaultOnly) return 0;
  return lit_ ? pct : 0;
}

}  // namespace pv
