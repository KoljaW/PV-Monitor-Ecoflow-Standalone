#include "control.h"

#include <algorithm>

namespace pv {

// ---------------------------------------------------------------- Taster
ButtonEvent Button::update(bool rawNow, uint64_t now) {
  if (rawNow != raw_) {
    raw_ = rawNow;
    rawChangeMs_ = now;
  }
  ButtonEvent ev = ButtonEvent::None;
  justPressed_ = false;
  bool stable = (now - rawChangeMs_) >= 30;  // 30 ms Entprellung
  if (stable && raw_ != pressed_) {
    pressed_ = raw_;
    if (pressed_) {
      downMs_ = now;
      holdShown_ = false;
      factoryFired_ = false;
      justPressed_ = true;
      isSecond_ = shortAtMs_ != 0;
      if (isSecond_) {
        shortAtMs_ = 0;
        ev = ButtonEvent::Double;
      }
    } else {
      uint64_t held = now - downMs_;
      if (factoryFired_) ev = ButtonEvent::None;
      else if (held >= 5000) ev = ButtonEvent::SetupRelease;
      else if (isSecond_) ev = ButtonEvent::None;
      else if (doubleMs_) shortAtMs_ = now ? now : 1;  // auf einen zweiten Druck warten
      else ev = ButtonEvent::Short;
      holdShown_ = false;
    }
  }
  if (shortAtMs_ && !pressed_ && !raw_ && now - shortAtMs_ >= doubleMs_) {
    shortAtMs_ = 0;
    ev = ButtonEvent::Short;
  }
  if (pressed_ && !factoryFired_) {
    uint64_t held = now - downMs_;
    if (!holdShown_ && held >= 5000) {
      holdShown_ = true;
      ev = ButtonEvent::HoldStarted;
    }
    if (held >= 15000) {
      factoryFired_ = true;
      ev = ButtonEvent::Factory;
    }
  }
  return ev;
}

// ------------------------------------------------------- Backoff
uint32_t Backoff::next(float jitter01) {
  uint64_t d = base_;
  for (uint32_t i = 0; i < n_ && d < max_; ++i) d *= 2;
  if (d > max_) d = max_;
  if (n_ < 30) n_++;
  float j = 0.8f + 0.4f * jitter01;
  uint64_t r = static_cast<uint64_t>(static_cast<float>(d) * j);
  return static_cast<uint32_t>(r > 0xFFFFFFFFULL ? 0xFFFFFFFFULL : r);
}

// ------------------------------------------------------- AuthGuard
bool AuthGuard::mayTry(uint64_t now) const {
  if (fails_ < 3) return true;
  return lockedSince_ != 0 && now - lockedSince_ >= lockMs_;
}

void AuthGuard::rejected(uint64_t now) {
  if (fails_ < 255) fails_++;
  if (fails_ >= 3) lockedSince_ = now;
  if (fails_ > 3) fails_ = 3;  // nach Ablauf der Sperre genau ein neuer Versuch
}

// ------------------------------------------------------- RecoveryPolicy
RecoveryAction RecoveryPolicy::step(const RecoveryInput& in) {
  if (!in.wifiUp || in.authLocked) {
    stage_ = 0;
    stageStartMs_ = in.nowMs;
    if (in.authLocked) linkSinceMs_ = in.nowMs;
    else if (!downSinceMs_) downSinceMs_ = in.nowMs;
    return RecoveryAction::None;
  }
  if (downSinceMs_) {
    // Kurze Trennungen (auch der WLAN-Neustart des Gesundheitswächters) setzen die 60 min nicht zurück
    if (in.nowMs - downSinceMs_ >= 5 * 60000) linkSinceMs_ = in.nowMs;
    downSinceMs_ = 0;
  }
  if (!linkSinceMs_) linkSinceMs_ = in.nowMs;

  // Letzte Rettung (S6): WLAN da, aber seit langem kein einziger erfolgreicher
  // TLS-Aufbau/Login und auch das Heimnetz antwortet nicht -> Netzwerk-Stack hängt
  // vermutlich. Nie wegen "Akku offline", nie wenn nur das Internet fehlt.
  // Gezählt frühestens ab WLAN-Verbindung bzw. Beginn der Überwachung: sonst Neustart direkt nach jedem
  // Router-Ausfall über 60 min, z. B. nächtlicher WLAN-Abschaltung (bis 0.9.21)
  uint64_t okRef = in.lastTransportOkMs > linkSinceMs_ ? in.lastTransportOkMs : linkSinceMs_;
  uint64_t transportAge = in.nowMs > okRef ? in.nowMs - okRef : 0;
  if (!in.deviceReportedOffline && !in.localNetOk && transportAge >= t_.rebootMs && in.nowMs >= t_.minUptimeForRebootMs)
    return RecoveryAction::Reboot;

  // Stille zählt ab den letzten Daten, frühestens ab Beginn dieser Überwachung (z. B. neue Verbindung nach der
  // Simulation): sonst hielt eine alte Datenzeit die frische Verbindung sofort für „10 min stumm“ (bis 0.9.15)
  if (!stageStartMs_) stageStartMs_ = in.nowMs;
  uint64_t ref = in.lastDataMs > stageStartMs_ ? in.lastDataMs : stageStartMs_;
  uint64_t silent = in.nowMs > ref ? in.nowMs - ref : 0;

  // Dauerhaft stumm (z. B. Stream offline): Stufen nicht endlos wiederholen,
  // sondern nach dem Neuanmelden nur noch alle 10 min neu anfordern.
  if (stage_ >= 3) {
    if (in.nowMs - lastActionMs_ >= t_.reloginMs) {
      lastActionMs_ = in.nowMs;
      relogins_++;
      // alle 6 Runden (1 h) ein frisches Login, sonst nur Anforderung
      return (relogins_ % 6 == 0) ? RecoveryAction::Relogin : RecoveryAction::RequestData;
    }
    return RecoveryAction::None;
  }
  if (!in.connected) return RecoveryAction::None;  // Verbindungsaufbau macht die Quelle selbst

  if (silent >= t_.reloginMs && stage_ < 3) {
    stage_ = 3;
    lastActionMs_ = in.nowMs;
    return RecoveryAction::Relogin;
  }
  if (silent >= t_.reconnectMs && stage_ < 2) {
    stage_ = 2;
    lastActionMs_ = in.nowMs;
    return RecoveryAction::ReconnectMqtt;
  }
  if (silent >= t_.requestMs && in.nowMs - lastActionMs_ >= t_.requestMs) {
    if (stage_ < 1) stage_ = 1;
    lastActionMs_ = in.nowMs;
    return RecoveryAction::RequestData;
  }
  return RecoveryAction::None;
}

HealthAction HealthGuard::step(const HealthInput& in) {
  if (in.busy) {
    lowSince_ = 0;
    webFrom_ = netFrom_ = in.nowMs;
    cause_ = HealthCause::None;
    return HealthAction::None;
  }
  if (!in.netExpected || !netFrom_) netFrom_ = in.nowMs;
  if (in.freeHeap >= kLowHeap) lowSince_ = 0;  // nur dauerhafter Mangel zählt, kurze Spitzen sind normal
  else if (!lowSince_) lowSince_ = in.nowMs;
  uint64_t low = lowSince_ ? in.nowMs - lowSince_ : 0;
  // Während Update, Einrichtung oder WLAN-Ausfall gealterte Zeitstempel nicht mitzählen: sonst würde z. B. eine
  // gerade zurückgekehrte Verbindung sofort wieder getrennt (bis 0.9.21)
  uint64_t web = std::min(in.webAgeMs, in.nowMs - webFrom_);
  uint64_t net = in.netExpected ? std::min(in.netAgeMs, in.nowMs - netFrom_) : 0;

  constexpr uint64_t kMin = 60000;
  cause_ = low >= kMin ? HealthCause::Memory : web >= kMin ? HealthCause::Web
         : net >= 2 * kMin ? HealthCause::Net : HealthCause::None;
  if (cause_ == HealthCause::None) return HealthAction::None;

  // Netz allein nie als Neustartgrund: Router oder Internet können weg sein (dafür RecoveryPolicy, 60 min)
  if ((low >= 5 * kMin || web >= 4 * kMin) && in.nowMs >= 60 * kMin) {
    if (low < 5 * kMin) cause_ = HealthCause::Web;
    return HealthAction::Reboot;
  }
  if (!noted_) {
    noted_ = true;
    return HealthAction::Note;
  }
  // WLAN-Neustart gibt festhängende Sende-/Empfangspuffer des WLAN-Treibers frei; höchstens alle 30 min
  if ((low >= 2 * kMin || web >= 2 * kMin || net >= 3 * kMin) && (!lastReset_ || in.nowMs - lastReset_ >= 30 * kMin)) {
    lastReset_ = in.nowMs;
    return HealthAction::WifiReset;
  }
  return HealthAction::None;
}

bool lastUpdateRejected(uint32_t seqA, uint32_t stateA, uint32_t seqB, uint32_t stateB) {
  constexpr uint32_t kEmpty = 0xFFFFFFFFu;
  if (seqA == kEmpty && seqB == kEmpty) return false;
  bool useA = seqB == kEmpty || (seqA != kEmpty && seqA > seqB);
  uint32_t st = useA ? stateA : stateB;
  return st == 3 || st == 4;
}

}  // namespace pv
