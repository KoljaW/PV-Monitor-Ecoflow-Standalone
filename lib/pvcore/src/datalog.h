// Datenarchiv: Tageskurve im 5-Minuten-Raster, Monats-/Jahressummen und eine
// Schreibbremse, die den Flash vor Fehlern (Schreibschleifen) schützt.
// Reine Logik ohne Dateisystem, am PC getestet. Die Dateien schreibt src/datalog_store.cpp.
// Hintergrund und Lebensdauer-Rechnung: docs/Datenhaltung.md
#pragma once
#include <cstdint>

#include "calc.h"
#include "energy.h"

namespace pv {

constexpr int kCurveSlotMin = 5;                    // Raster der Tageskurve
constexpr int kCurveSlots = 24 * 60 / kCurveSlotMin; // 288 Werte pro Tag

#pragma pack(push, 1)
// Ein Kurvenpunkt = Mittelwert über 5 Minuten. Layout liegt im Flash: nicht ändern.
struct CurveSample {
  int16_t sunW = 0, houseW = 0, gridW = 0, battW = 0;  // Netz + = Bezug, Akku + = lädt
  uint8_t soc = 255;                                    // 255 = kein Wert
  uint8_t flags = 1;                                    // Bit0: keine Daten in diesem Abschnitt
  bool missing() const { return flags & 1; }
};
#pragma pack(pop)
static_assert(sizeof(CurveSample) == 10, "CurveSample-Layout ist im Flash gespeichert");

// Sammelt die Werte eines Tages und bildet je 5 Minuten einen Mittelwert.
class CurveRecorder {
 public:
  void begin(uint32_t date);
  // Liefert true, wenn ein Abschnitt abgeschlossen wurde (Index in *doneSlot).
  // minuteOfDay: 0..1439 Ortszeit. Wechselt das Datum, zuerst finish() und begin() aufrufen.
  bool tick(const Model& m, int minuteOfDay, float dtS, int* doneSlot);
  void finish();  // laufenden Abschnitt abschließen (Tageswechsel, Neustart)
  uint32_t date() const { return date_; }
  const CurveSample* samples() const { return s_; }
  CurveSample* samples() { return s_; }
  int lastDone() const { return lastDone_; }  // höchster abgeschlossener Abschnitt, -1 = keiner

 private:
  void close();
  CurveSample s_[kCurveSlots];
  uint32_t date_ = 0;
  int slot_ = -1, lastDone_ = -1;
  double sum_[4] = {};
  double socSum_ = 0;
  float t_ = 0, tSoc_ = 0;
};

// Summe über einen Zeitraum (Monat: key = JJJJMM, Jahr: key = JJJJ). Layout liegt im Flash.
struct PeriodTotals {
  uint32_t key = 0;
  float sunWh = 0, houseWh = 0, importWh = 0, exportWh = 0, battInWh = 0, battOutWh = 0;
  uint16_t days = 0;     // Anzahl Tage mit Daten
  uint16_t gapDays = 0;  // davon Tage mit Lücke
  uint16_t peakSunW = 0, peakHouseW = 0;
};
static_assert(sizeof(PeriodTotals) == 36, "PeriodTotals-Layout ist im Flash gespeichert");

void addDay(PeriodTotals& p, const DayTotals& d);
void addPeriod(PeriodTotals& p, const PeriodTotals& q);
// Autarkie in Prozent (Anteil des Verbrauchs ohne Netzbezug), -1 = unbekannt
int autarkyPct(float houseWh, float importWh);

// Schreibbremse: höchstens maxPerHour Schreibvorgänge pro Stunde.
// Normalbetrieb braucht < 10 pro Stunde; die Grenze greift nur bei Fehlern.
class WriteBudget {
 public:
  // maxPerDay = 0: keine Tagesgrenze. Die Tagesgrenze sichert die Lebensdauer auch bei Dauerfehlern (> 10 Jahre)
  explicit WriteBudget(uint16_t maxPerHour = 60, uint16_t maxPerDay = 0) : max_(maxPerHour), maxDay_(maxPerDay) {}
  bool allow(uint64_t nowMs);  // zählt mit, wenn erlaubt
  uint32_t total() const { return total_; }
  uint32_t denied() const { return denied_; }
  uint16_t thisHour() const { return n_; }

 private:
  uint16_t max_, maxDay_, n_ = 0, nDay_ = 0;
  uint64_t hourStart_ = 0, dayStart_ = 0;
  bool started_ = false;
  uint32_t total_ = 0, denied_ = 0;
};

}  // namespace pv
