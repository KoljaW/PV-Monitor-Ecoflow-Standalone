// Weiße Status-LED (GPIO0 über NPN-Transistor): was sie zeigt und wie.
// Zuordnungs-Matrix: jede Bedingung (Zeile) bekommt ein Leuchtmuster (Spalte)
// und einen Vorrang. Von allen erfüllten Bedingungen gewinnt die mit dem
// kleinsten Vorrang (bei Gleichstand die weiter oben stehende).
// Reine Logik, am PC getestet. Die Hardware-Ansteuerung macht main.cpp.
#pragma once
#include <cstdint>

#include "calc.h"
#include "pages.h"

namespace pv {

enum class LedPattern : uint8_t {
  Off = 0,          // aus
  On = 1,           // dauernd an
  Dim = 2,          // dauernd schwach (dimPct)
  BlinkSlow = 3,    // 1 s an, 1 s aus
  BlinkFast = 4,    // 4x pro Sekunde
  Flash = 5,        // kurzer Blitz alle 2 s
  DoubleFlash = 6,  // Doppelblitz alle 2,5 s
  PulseSlow = 7,    // sanftes "Atmen", 4 s
  PulseFast = 8,    // schnelles Pulsieren, 1,5 s
  Heartbeat = 9,    // Herzschlag (zwei Schläge, Pause)
  Count
};

enum class LedCond : uint8_t {
  Fault = 0,      // irgendeine Vollbildmeldung (E01 … E12) oder abgesicherter Modus
  NoWifi,         // kein WLAN (E01)
  Cloud,          // EcoFlow-Verbindung gestört (E02, E03, E04, E07)
  Stale,          // Werte veraltet / fehlen
  SetupAp,        // Einrichtungs-Hotspot offen
  Tip,            // viel Sonne – Tipp aktiv
  Export,         // Einspeisung ins Netz
  Import,         // Strombezug aus dem Netz
  SunOn,          // Sonne liefert
  Charging,       // Akku lädt
  Discharging,    // Akku liefert
  SocLow,         // Akku fast leer
  SocFull,        // Akku voll
  HouseHigh,      // hoher Verbrauch im Haus
  Always,         // Grundzustand (immer erfüllt)
  Count
};

constexpr int kLedConds = static_cast<int>(LedCond::Count);
constexpr int kLedPatterns = static_cast<int>(LedPattern::Count);

struct LedRule {
  LedPattern pattern = LedPattern::Off;
  uint8_t prio = 5;  // 1 = wichtigste
};

struct LedSettings {
  LedRule rules[kLedConds];
  uint8_t maxPct = 60;        // Helligkeit, wenn hell im Raum
  uint8_t dimPct = 25;        // Muster "schwach": Anteil von maxPct
  bool followDisplay = true;  // mit der LCD-Beleuchtung mitdimmen
  // Nachtlicht: Ist das Display aus (dunkel/Nacht), glimmt die LED im Taster mit nightPct % (absolut, 0 = aus).
  // So findet man den Taster im Dunkeln. nightPattern: Muster (z. B. Störung) auch nachts zeigen, schwach.
  uint8_t nightPct = 3;
  bool nightPattern = false;
  uint16_t importOnW = 50;    // Bezug: an ab ... W
  uint16_t importOffW = 20;   // ... aus unter ... W (Hysterese)
  uint16_t exportW = 100;     // Einspeisung ab ... W (aus unter 70 %)
  uint16_t sunW = 50;         // Sonne liefert ab ... W
  uint16_t houseHighW = 2500; // hoher Verbrauch ab ... W
  uint8_t socLowPct = 20;     // Akku fast leer unter ... %
  uint8_t socFullPct = 98;    // Akku voll ab ... %
  LedSettings();
};

struct LedInput {
  bool tipActive = false;
  ErrorCode message = E_NONE;  // aktuelle Vollbildmeldung (primaryMessage)
  uint32_t errorMask = 0;      // alle Fehlercodes (Bit n = ErrorCode n)
  bool apActive = false;       // Einrichtungs-Hotspot offen
  uint8_t displayPct = 100;    // aktuelle PWM der Beleuchtung
  bool displayOn = true;
  bool testActive = false;     // "LED testen" im Webinterface
  LedPattern testPattern = LedPattern::BlinkFast;
  uint64_t nowMs = 0;
};

// Helligkeitsanteil 0..1 eines Musters zum Zeitpunkt tMs
float ledPatternLevel(LedPattern p, uint64_t tMs, uint8_t dimPct);
const char* ledCondName(LedCond c);

class StatusLed {
 public:
  // Liefert die Helligkeit 0..100 %.
  uint8_t update(const LedSettings& s, const Model& m, const LedInput& in);
  bool lit() const { return active_ >= 0; }  // eine Bedingung mit Muster ist aktiv
  int activeCond() const { return active_; } // -1 = keine
  uint32_t states() const { return state_; }
  bool condState(LedCond c) const { return (state_ >> static_cast<int>(c)) & 1u; }

 private:
  int active_ = -1;
  uint32_t state_ = 0;
  bool importOn_ = false, exportOn_ = false, sunOn_ = false, houseOn_ = false, lowOn_ = false, fullOn_ = false;
  uint64_t since_ = 0;  // Muster beginnt beim Wechsel der Bedingung von vorn
  int lastActive_ = -2;
};

}  // namespace pv
