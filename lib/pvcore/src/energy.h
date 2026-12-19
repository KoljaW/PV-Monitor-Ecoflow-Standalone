// Tageswerte aus der Leistung aufsummieren (Rechteckregel, 1-s-Takt).
// Netzbezug/Einspeisung aus dem SALDIERTEN Gesamtwert aller Phasen,
// so wie deutsche Zähler rechnen.
#pragma once
#include <cstdint>

#include "calc.h"

namespace pv {

struct DayTotals {
  uint32_t date = 0;  // JJJJMMTT, Ortszeit
  float sunWh = 0, houseWh = 0, importWh = 0, exportWh = 0;
  uint16_t gapMin = 0;  // Minuten, in denen Werte fehlten
  uint8_t flags = 0;    // Bit0: Lücke (Gerät aus/Neustart/Werte fehlten)
  uint8_t reserved = 0;
  bool hasGap() const { return flags & 1; }
};

class EnergyCounter {
 public:
  // localDate == 0: Uhr unbekannt -> nichts zählen
  // Rückgabe true: Tag gewechselt, 'finished' enthält den abgeschlossenen Tag.
  bool tick(const Model& m, uint32_t localDate, float dtS, DayTotals* finished);
  const DayTotals& today() const { return today_; }
  void restore(const DayTotals& t) { today_ = t; }
  void markGap() { today_.flags |= 1; }

 private:
  DayTotals today_;
  float gapAccS_ = 0;
};

// Ring der letzten Tage (für Version 2: 7/30-Tage-Summen, CSV)
struct DayHistory {
  static constexpr int kDays = 31;
  uint16_t version = 1;
  uint16_t count = 0;
  DayTotals days[kDays];  // days[0] = jüngster abgeschlossener Tag
  void push(const DayTotals& d);
  DayTotals sum(int lastN) const;
};

// Tipp "Viel Sonne": Einspeisung (bzw. Überschuss) über Schwelle für eine Mindestdauer.
class SurplusTip {
 public:
  void update(const Model& m, float thresholdW, uint16_t minMinutes, float dtS);
  bool active() const { return active_; }

 private:
  float aboveS_ = 0, belowS_ = 0;
  bool active_ = false;
};

}  // namespace pv
