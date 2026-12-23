// Wann schließt der Einrichtungs-Hotspot von selbst? Nur hier entschieden, damit es prüfbar ist: Bis 0.9.22 schloss er
// sofort wieder, von 0.9.23 bis 0.9.29 nie (die Frist begann in jedem Durchlauf neu). Offen kostet er Arbeitsspeicher
// und Funkzeit, das Webinterface wird langsam.
#pragma once
#include <cstdint>

namespace pv {

class HotspotTimer {
 public:
  static constexpr uint32_t kIdleMs = 5 * 60 * 1000UL;   // niemand verbunden
  static constexpr uint32_t kMaxMs = 20 * 60 * 1000UL;   // auch wenn noch ein Handy daran hängt (verbindet sich oft von selbst)

  // Taste 5 s gedrückt: Frist beginnt neu
  void request(uint64_t now) {
    since_ = now;
    done_ = false;
  }
  // Fertig (Taste kurz oder Pfeil im Webinterface): schließen, sobald niemand mehr verbunden ist
  void done() { done_ = true; }

  // In jedem Durchlauf aufrufen, solange er offen ist; true = jetzt schließen.
  // byUser: bewusst geöffnet (Taste, Ersteinrichtung), sonst wegen WLAN-Ausfall. wlanUp: eingerichtet und verbunden.
  bool tick(uint64_t now, bool byUser, bool wlanUp, int stations) {
    if (!wlanUp) {  // einziger Zugang: bleibt offen, die Frist zählt erst ab der WLAN-Verbindung
      since_ = now;
      return false;
    }
    if (!byUser) return true;
    uint64_t age = now > since_ ? now - since_ : 0;
    return age >= kMaxMs || (stations <= 0 && (done_ || age >= kIdleMs));
  }

 private:
  uint64_t since_ = 0;
  bool done_ = false;
};

}  // namespace pv
