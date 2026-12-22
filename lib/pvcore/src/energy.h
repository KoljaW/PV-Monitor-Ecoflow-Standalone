// Tageswerte aus der Leistung aufsummieren (Rechteckregel, 1-s-Takt).
// Netzbezug/Einspeisung aus dem SALDIERTEN Gesamtwert aller Phasen,
// so wie deutsche Zähler rechnen.
#pragma once
#include <cstdint>

#include "calc.h"

namespace pv {

// Tageswerte. Das Layout wird im Flash gespeichert (NVS und Datenarchiv):
// neue Felder NUR hinten anfügen, kV1Size bleibt die Größe der ersten Fassung.
struct DayTotals {
  uint32_t date = 0;  // JJJJMMTT, Ortszeit
  float sunWh = 0, houseWh = 0, importWh = 0, exportWh = 0;
  uint16_t gapMin = 0;  // Minuten, in denen Werte fehlten
  uint8_t flags = 0;    // Bit0: Lücke (Gerät aus/Neustart/Werte fehlten)
  uint8_t reserved = 0;
  // --- ab Version 0.9.4
  float battInWh = 0, battOutWh = 0;   // in den Akku geladen / aus dem Akku geliefert
  uint16_t peakSunW = 0, peakHouseW = 0, peakImportW = 0, peakExportW = 0;
  uint8_t socMin = 255, socMax = 0;    // 255/0 = kein Wert
  uint16_t reserved2 = 0;
  static constexpr unsigned kV1Size = 24;
  bool hasGap() const { return flags & 1; }
};
static_assert(sizeof(DayTotals) == 44, "DayTotals-Layout ist im Flash gespeichert");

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
  static constexpr uint16_t kVersion = 2;  // 2: DayTotals mit 44 Byte (ab 0.9.4)
  uint16_t version = kVersion;
  uint16_t count = 0;
  DayTotals days[kDays];  // days[0] = jüngster abgeschlossener Tag
  void push(const DayTotals& d);
  DayTotals sum(int lastN) const;
  bool removeRange(uint32_t from, uint32_t to);  // Tage from..to (JJJJMMTT, einschließlich) entfernen; true = geändert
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
