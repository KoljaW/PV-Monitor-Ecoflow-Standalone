#include "energy.h"

#include <cstring>

namespace pv {

bool EnergyCounter::tick(const Model& m, uint32_t localDate, float dtS, DayTotals* finished) {
  if (localDate == 0) return false;
  bool rolled = false;
  if (today_.date != localDate) {
    if (today_.date != 0 && finished) {
      *finished = today_;
      rolled = true;
    }
    today_ = DayTotals();
    today_.date = localDate;
    // Ein Tag, der nicht ab Mitternacht gezählt wurde, ist unvollständig
    if (!rolled) today_.flags |= 1;
  }
  if (dtS <= 0) return rolled;
  if (dtS > 10) {  // Aussetzer (z. B. Netzwerk hing): Lücke, nicht hochrechnen
    today_.flags |= 1;
    gapAccS_ += dtS;
    dtS = 0;
  }
  const float h = dtS / 3600.0f;
  bool missing = false;
  if (m.sun.fresh == Fresh::Ok) today_.sunWh += m.sun.w * h;
  else missing = true;
  if (m.house.fresh == Fresh::Ok) today_.houseWh += m.house.w * h;
  else missing = true;
  if (m.grid.fresh == Fresh::Ok) {
    if (m.grid.w >= 0) today_.importWh += m.grid.w * h;
    else today_.exportWh += -m.grid.w * h;
  } else {
    missing = true;
  }
  if (missing) gapAccS_ += dtS;
  while (gapAccS_ >= 60) {
    gapAccS_ -= 60;
    if (today_.gapMin < 1440) today_.gapMin++;
  }
  if (today_.gapMin >= 5) today_.flags |= 1;  // kurze Aussetzer tolerieren
  return rolled;
}

void DayHistory::push(const DayTotals& d) {
  std::memmove(&days[1], &days[0], sizeof(DayTotals) * (kDays - 1));
  days[0] = d;
  if (count < kDays) count++;
}

DayTotals DayHistory::sum(int lastN) const {
  DayTotals s;
  for (int i = 0; i < lastN && i < count; ++i) {
    s.sunWh += days[i].sunWh;
    s.houseWh += days[i].houseWh;
    s.importWh += days[i].importWh;
    s.exportWh += days[i].exportWh;
    s.gapMin += days[i].gapMin;
    s.flags |= days[i].flags;
  }
  if (lastN > count) s.flags |= 1;
  return s;
}

void SurplusTip::update(const Model& m, float thresholdW, uint16_t minMinutes, float dtS) {
  // Überschuss = Einspeisung, ersatzweise Sonne minus Haus
  bool known = false;
  float surplus = 0;
  if (m.grid.fresh == Fresh::Ok) {
    surplus = -m.grid.w;
    known = true;
  }
  if (m.sun.fresh == Fresh::Ok && m.house.fresh == Fresh::Ok) {
    float s2 = m.sun.w - m.house.w;
    if (!known || s2 > surplus) surplus = s2;
    known = true;
  }
  if (!known) {
    aboveS_ = 0;
    active_ = false;
    return;
  }
  if (surplus >= thresholdW) {
    aboveS_ += dtS;
    belowS_ = 0;
  } else if (surplus < thresholdW * 0.7f) {  // Hysterese
    belowS_ += dtS;
    if (belowS_ > 120) aboveS_ = 0;
  }
  if (!active_ && aboveS_ >= minMinutes * 60.0f) active_ = true;
  if (active_ && belowS_ > 300) active_ = false;  // 5 min unter Schwelle
}

}  // namespace pv
