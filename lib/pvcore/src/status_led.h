// Weiße Status-LED (GPIO0 über NPN-Transistor): was sie zeigt und wie hell.
// Reine Logik, am PC getestet. Die Hardware-Ansteuerung macht main.cpp.
#pragma once
#include <cstdint>

#include "calc.h"
#include "pages.h"

namespace pv {

enum class LedMode : uint8_t {
  Off = 0,         // LED immer aus
  Surplus = 1,     // an bei viel Sonne (gleiche Bedingung wie die Tipp-Seite) – Standard
  GridImport = 2,  // an, solange Strom aus dem Netz gekauft wird
  Charging = 3,    // an, solange der Akku lädt
  FaultOnly = 4,   // nur Störungen (blinkt)
};

struct LedSettings {
  LedMode mode = LedMode::Surplus;
  bool faultBlink = true;     // bei Störung (Vollbildmeldung) kurz aufblitzen
  uint8_t maxPct = 60;        // Helligkeit, wenn hell im Raum
  bool followDisplay = true;  // mit der LCD-Beleuchtung mitdimmen; aus, wenn das Display aus ist (Nacht)
  uint16_t importOnW = 50;    // Modus Netzbezug: an ab ... W
  uint16_t importOffW = 20;   // ... aus unter ... W (Hysterese)
};

struct LedInput {
  bool tipActive = false;
  ErrorCode message = E_NONE;  // aktuelle Vollbildmeldung (primaryMessage)
  uint8_t displayPct = 100;    // aktuelle PWM der Beleuchtung
  bool displayOn = true;
  bool testActive = false;     // "LED testen" im Webinterface
  uint64_t nowMs = 0;
};

class StatusLed {
 public:
  // Liefert die Helligkeit 0..100 %.
  uint8_t update(const LedSettings& s, const Model& m, const LedInput& in);
  bool lit() const { return lit_; }  // Zustand der gewählten Anzeige (ohne Blinken/Dimmen), fürs Webinterface

 private:
  bool lit_ = false;
  bool importOn_ = false;
};

}  // namespace pv
