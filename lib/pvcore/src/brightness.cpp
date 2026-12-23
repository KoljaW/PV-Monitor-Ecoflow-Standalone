#include "brightness.h"

#include <cmath>

namespace pv {

float ldrMillivoltsToLux(float mv, const BrightnessSettings& s, float vcc) {
  if (mv < 0) return -1;
  if (mv < 1) mv = 1;
  if (mv > vcc - 1) mv = vcc - 1;
  float r;
  if (!s.sensorInverted) r = s.fixedR * (vcc / mv - 1.0f);  // LDR oben, Festwiderstand unten
  else r = s.fixedR * mv / (vcc - mv);                        // LDR unten
  if (r < 1) r = 1;
  float lux = 10.0f * std::pow(s.ldrR10 / r, 1.0f / s.ldrGamma);
  if (lux > 100000) lux = 100000;
  return lux;
}

float ldrResistance(float mv, const BrightnessSettings& s, float rp, float vcc) {
  if (mv < 0) return -1;
  if (mv < 1) mv = 1;
  if (mv > vcc - 1) mv = vcc - 1;
  // Widerstand der LDR-Seite des Teilers (ggf. LDR parallel zum Pull-Widerstand)
  float side = !s.sensorInverted ? s.fixedR * (vcc / mv - 1.0f)  // LDR oben, Festwiderstand unten
                                 : s.fixedR * mv / (vcc - mv);   // LDR unten
  if (side < 1) side = 1;
  if (rp <= 0) return side;
  if (side >= rp * 0.995f) return 1e9f;  // LDR praktisch offen (völlig dunkel)
  return 1.0f / (1.0f / side - 1.0f / rp);
}

float ldrLuxFromR(float r, const BrightnessSettings& s) {
  if (r < 0) return -1;
  if (r < 1) r = 1;
  float lux = 10.0f * std::pow(s.ldrR10 / r, 1.0f / s.ldrGamma);
  if (lux > 100000) lux = 100000;
  if (lux < 0.001f) lux = 0;
  return lux;
}

bool LdrEstimator::calChanged() const {
  auto differs = [](float a, float b) { return std::fabs(a - b) > 0.03f * (std::fabs(b) + 1.0f); };
  // Der gemessene Widerstand wandert mit dem Tageslicht (21 bis 40 kOhm). Das ist erst eine Änderung, wenn es sich auf die
  // Rechnung auswirkt – sonst würde mehrmals am Tag umsonst gespeichert
  return differs(effective(cal_), effective(saved_)) || cal_.base != saved_.base;
}

float LdrEstimator::update(const LdrSample& x, const BrightnessSettings& s) {
  if (cal_.base != s.pullR) {  // erster Start oder Startwert geändert: neu lernen
    cal_ = LdrCal();
    cal_.rp = cal_.base = s.pullR;
  }
  float& rp = cal_.rp;
  if (x.mvPlain < 0) {
    used_ = false;
    return -1;
  }
  // "LDR-Seite" der Spannung: dunkel = hohe Spannung bei umgekehrtem Anschluss, sonst niedrige
  float dark = s.sensorInverted ? x.mvPlain : 3300 - x.mvPlain;
  sat_ = dark > kAdcSatMv;
  bool haveAssist = x.mvAssist >= 0 && s.ldrAssist != 0;
  float plain = ldrResistance(x.mvPlain, s, 0);
  float side = haveAssist ? ldrResistance(x.mvAssist, s, 0) : -1;
  if (haveAssist) {
    float d = std::fabs(x.mvPlain - x.mvAssist);
    // Wirkung prüfen, wenn der Teiler nicht am Anschlag steht (dort ist auch ohne Wirkung kein Unterschied)
    if (x.mvPlain > 200 && x.mvPlain < 3100) {
      if (d > 15) {
        if (effect_ < 50) ++effect_;
        noEffect_ = 0;
      } else if (d < 4) {
        if (noEffect_ < 200) ++noEffect_;
      }
      if (effect_ >= 20) state_ = 1;
      if (noEffect_ >= 150 && effect_ < 20) state_ = 2;
    }
    // Internen Widerstand nachmessen, wenn beide Messungen im genauen Bereich liegen und der
    // LDR in der Größenordnung des Pull-Widerstands ist (sonst schlecht bestimmbar)
    if (state_ == 1 && dark < 2300 && dark > 300 && plain > 0.2f * rp && side > 0 && side < plain * 0.98f) {
      float m = 1.0f / (1.0f / side - 1.0f / plain);
      if (m > 15000 && m < 150000) rp = rp * 0.95f + m * 0.05f;
    }
    // Dunkelster Zustand: LDR parallel zum internen Widerstand kann nie größer sein als dieser selbst. Der interne Widerstand
    // ist aber keine feste Größe, er steigt mit der Spannung: bei Dämmerlicht gemessen ist er für die Dunkelheit zu klein.
    // Langsam folgen (höchstens 1 % je Sekunde), damit ein einzelner Ausreißer nichts verstellt.
    if (state_ == 1 && sat_ && side > 15000 && side < 140000 && side > cal_.top)
      cal_.top = std::fmin(side, cal_.top > 0 ? cal_.top * 1.001f : std::fmin(side, rp));
  }
  // Übergang zwischen beiden Messungen gleitend (2,0 bis 2,4 V), sonst springt der Wert beim Umschalten
  bool useAssist = haveAssist && (s.ldrAssist == 2 || state_ == 1);
  float w = useAssist ? (dark - 2000) / 400 : 0;
  w = w < 0 ? 0 : w > 1 ? 1 : w;
  used_ = w > 0;
  float r = plain;
  if (used_) {
    // Nie glatt 0: Auch in der dunkelsten bekannten Lage bleibt ein kleiner Wert, darüber sind Unterschiede messbar.
    // Bis 1.0.0 wurde alles ab "side >= rp" zu 0 Lux, je nach Einmessung schon bei Abendlicht.
    float eff = effective(cal_);
    float q = side / eff;
    if (q > 0.95f) q = 0.95f;
    float a = side / (1.0f - q);
    r = std::exp((1 - w) * std::log(plain) + w * std::log(a));
  }
  return ldrLuxFromR(r, s);
}

void BrightnessController::reset() { *this = BrightnessController(); }

BrightnessOut BrightnessController::update(float mv, float dtS, const BrightnessSettings& s, bool wake, bool forceOff,
                                           float luxIn) {
  BrightnessOut o;
  if (dtS <= 0) dtS = 0.05f;

  // --- Sensorüberwachung
  if (!s.sensorEnabled || mv < 0) {
    fault_ = s.sensorEnabled;  // abgeschaltet ist kein Fehler
  } else {
    if (lastMv_ >= 0) {
      float d = std::fabs(mv - lastMv_);
      noise_ = noise_ * 0.98f + d * 0.02f;  // mittlere Sprunghöhe
    }
    lastMv_ = mv;
    // dauerhaft am Anschlag (offen/kurzgeschlossen) oder stark verrauscht (Pin offen)
    bool rail = mv < 15 || mv > 3280;
    railS_ = rail ? railS_ + dtS : 0;
    fault_ = noise_ > 250 || railS_ > 20 * 3600.0f;
  }
  o.sensorFault = fault_;

  bool sensorUsable = s.sensorEnabled && !fault_ && mv >= 0;
  if (sensorUsable) {
    float lux = luxIn >= 0 ? luxIn : ldrMillivoltsToLux(mv, s);
    // Glätten (logarithmisch, Zeitkonstante filterS) gegen kurze Schatten/Flackern
    if (filtLux_ < 0) filtLux_ = lux;
    float a = dtS / ((s.filterS > 0 ? s.filterS : 0) + dtS);
    filtLux_ = std::exp((1 - a) * std::log(filtLux_ + 0.01f) + a * std::log(lux + 0.01f)) - 0.01f;
    if (filtLux_ < 0) filtLux_ = 0;
    o.lux = filtLux_;

    // Dunkelabschaltung mit Verzögerung und Hysterese
    if (!dark_) {
      darkS_ = filtLux_ < s.darkLux ? darkS_ + dtS : 0;
      if (darkS_ >= s.darkDelayS) {
        dark_ = true;
        lightS_ = 0;
      }
    } else {
      float onLux = s.lightLux > s.darkLux ? s.lightLux : s.darkLux;
      lightS_ = filtLux_ > onLux ? lightS_ + dtS : 0;
      if (lightS_ >= s.lightDelayS) {
        dark_ = false;
        darkS_ = 0;
      }
    }

    // Zielhelligkeit logarithmisch zwischen luxLow und luxHigh
    float lo = s.luxLow > 0.1f ? s.luxLow : 0.1f;
    float hi = s.luxHigh > lo * 1.5f ? s.luxHigh : lo * 1.5f;
    float t = (std::log(filtLux_ + 0.1f) - std::log(lo)) / (std::log(hi) - std::log(lo));
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    float tgt = s.minPct + t * (s.maxPct - s.minPct);
    // Hysterese: erst bei > stepPct Unterschied neues Ziel
    if (std::fabs(tgt - target_) > s.stepPct || tgt <= s.minPct || tgt >= s.maxPct) target_ = tgt;
  } else {
    o.lux = -1;
    dark_ = false;
    target_ = s.fallbackPct;
  }

  bool on = !(dark_ || forceOff) || wake;
  if (on && wake && (dark_ || forceOff)) target_ = s.minPct > s.wakePct ? s.minPct : s.wakePct;  // geweckt im Dunkeln: gedämpft
  float goal = on ? target_ : 0;
  // Rampe: höchstens rampPctS %/s, damit Übergänge weich sind
  float step = (s.rampPctS ? s.rampPctS : 1) * dtS;
  if (current_ < goal) current_ = current_ + step > goal ? goal : current_ + step;
  else if (current_ > goal) current_ = current_ - step < goal ? goal : current_ - step;
  o.pwmPct = static_cast<uint8_t>(std::lround(current_));
  o.displayOn = on || current_ > 0.5f;
  return o;
}

}  // namespace pv
