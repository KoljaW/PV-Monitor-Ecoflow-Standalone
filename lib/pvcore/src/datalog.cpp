#include "datalog.h"

#include <cmath>

namespace pv {

static int16_t clamp16(double v) {
  if (v > 32000) return 32000;
  if (v < -32000) return -32000;
  return static_cast<int16_t>(std::lround(v));
}

void CurveRecorder::begin(uint32_t date) {
  for (auto& x : s_) x = CurveSample();
  date_ = date;
  slot_ = -1;
  lastDone_ = -1;
  t_ = tSoc_ = 0;
  for (auto& v : sum_) v = 0;
  socSum_ = 0;
}

void CurveRecorder::close() {
  if (slot_ < 0 || slot_ >= kCurveSlots) return;
  CurveSample& c = s_[slot_];
  if (t_ > 0) {
    c.sunW = clamp16(sum_[0] / t_);
    c.houseW = clamp16(sum_[1] / t_);
    c.gridW = clamp16(sum_[2] / t_);
    c.battW = clamp16(sum_[3] / t_);
    c.flags = 0;
  }
  if (tSoc_ > 0) c.soc = static_cast<uint8_t>(std::lround(socSum_ / tSoc_));
  if (slot_ > lastDone_) lastDone_ = slot_;
  t_ = tSoc_ = 0;
  for (auto& v : sum_) v = 0;
  socSum_ = 0;
}

void CurveRecorder::finish() {
  close();
  slot_ = -1;
}

bool CurveRecorder::tick(const Model& m, int minuteOfDay, float dtS, int* doneSlot) {
  if (minuteOfDay < 0) minuteOfDay = 0;
  if (minuteOfDay > 1439) minuteOfDay = 1439;
  int slot = minuteOfDay / kCurveSlotMin;
  bool done = false;
  if (slot != slot_) {
    if (slot_ >= 0) {
      int was = slot_;
      close();
      if (doneSlot) *doneSlot = was;
      done = true;
    }
    slot_ = slot;
  }
  if (dtS <= 0 || dtS > 10) return done;  // Aussetzer nicht hochrechnen
  // Ein Abschnitt gilt als belegt, wenn Sonne oder Haus frisch sind; fehlende Einzelwerte zählen als 0
  bool any = m.sun.fresh == Fresh::Ok || m.house.fresh == Fresh::Ok || m.grid.fresh == Fresh::Ok;
  if (any) {
    if (m.sun.fresh == Fresh::Ok) sum_[0] += m.sun.w * dtS;
    if (m.house.fresh == Fresh::Ok) sum_[1] += m.house.w * dtS;
    if (m.grid.fresh == Fresh::Ok) sum_[2] += m.grid.w * dtS;
    if (m.battPower.fresh == Fresh::Ok) sum_[3] += m.battPower.w * dtS;
    t_ += dtS;
  }
  if (m.soc.fresh == Fresh::Ok) {
    socSum_ += m.soc.w * dtS;
    tSoc_ += dtS;
  }
  return done;
}

void addDay(PeriodTotals& p, const DayTotals& d) {
  p.sunWh += d.sunWh;
  p.houseWh += d.houseWh;
  p.importWh += d.importWh;
  p.exportWh += d.exportWh;
  p.battInWh += d.battInWh;
  p.battOutWh += d.battOutWh;
  p.days++;
  if (d.hasGap()) p.gapDays++;
  if (d.peakSunW > p.peakSunW) p.peakSunW = d.peakSunW;
  if (d.peakHouseW > p.peakHouseW) p.peakHouseW = d.peakHouseW;
}

void addPeriod(PeriodTotals& p, const PeriodTotals& q) {
  p.sunWh += q.sunWh;
  p.houseWh += q.houseWh;
  p.importWh += q.importWh;
  p.exportWh += q.exportWh;
  p.battInWh += q.battInWh;
  p.battOutWh += q.battOutWh;
  p.days += q.days;
  p.gapDays += q.gapDays;
  if (q.peakSunW > p.peakSunW) p.peakSunW = q.peakSunW;
  if (q.peakHouseW > p.peakHouseW) p.peakHouseW = q.peakHouseW;
}

int autarkyPct(float houseWh, float importWh) {
  if (houseWh < 1) return -1;
  float a = 1.0f - importWh / houseWh;
  if (a < 0) a = 0;
  if (a > 1) a = 1;
  return static_cast<int>(std::lround(a * 100));
}

bool WriteBudget::allow(uint64_t nowMs) {
  if (!started_ || nowMs - hourStart_ >= 3600000ULL) {
    if (!started_ || nowMs - dayStart_ >= 24ULL * 3600000ULL) {
      dayStart_ = nowMs;
      nDay_ = 0;
    }
    started_ = true;
    hourStart_ = nowMs;
    n_ = 0;
  }
  if (n_ >= max_ || (maxDay_ && nDay_ >= maxDay_)) {
    denied_++;
    return false;
  }
  n_++;
  nDay_++;
  total_++;
  return true;
}

}  // namespace pv
