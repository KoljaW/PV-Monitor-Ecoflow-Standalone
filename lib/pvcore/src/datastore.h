// Zusammengeführte Messwerte mit Zeitstempel je Wert.
// EcoFlow schickt oft nur Teilmengen; jeder Wert merkt sich, wann er kam.
#pragma once
#include <cstdint>
#include <ctime>

#include "fields.h"

namespace pv {

struct StoredValue {
  float value = 0;
  uint64_t monoMs = 0;  // monotone Zeit des Empfangs (ms seit Start, 64 Bit -> kein 49-Tage-Überlauf)
  time_t epoch = 0;     // Uhrzeit des Empfangs (0 = Uhr noch nicht gestellt)
  bool has = false;
};

class DataStore {
 public:
  void set(Field f, float v, uint64_t monoMs, time_t epoch) {
    auto& s = v_[static_cast<int>(f)];
    s.value = v;
    s.monoMs = monoMs;
    s.epoch = epoch;
    s.has = true;
  }
  const StoredValue& get(Field f) const { return v_[static_cast<int>(f)]; }
  void clear(Field f) { v_[static_cast<int>(f)] = StoredValue(); }
  void clearAll() {
    for (auto& s : v_) s = StoredValue();
  }
  // Alter in ms; sehr groß, wenn nie empfangen.
  uint64_t ageMs(Field f, uint64_t nowMs) const {
    const auto& s = get(f);
    if (!s.has) return UINT64_MAX;
    return nowMs >= s.monoMs ? nowMs - s.monoMs : 0;
  }

 private:
  StoredValue v_[kFieldCount];
};

}  // namespace pv
