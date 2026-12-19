// Auswahl der Quellen, Vorzeichen-Vereinheitlichung, Glättung, Plausibilität.
// Interne Konventionen:
//   Netz   + = Bezug aus dem Netz,  - = Einspeisung
//   Stream + = Stream liefert ins Haus, - = Stream nimmt aus dem Haus/Netz
//   Akku   + = lädt, - = liefert (entlädt)
#pragma once
#include <cstdint>
#include <ctime>

#include "datastore.h"

namespace pv {

enum class GridSource : uint8_t { Auto = 0, ShellyOnly = 1, EcoflowOnly = 2 };
enum class HouseMode : uint8_t { Auto = 0, Ecoflow = 1, Calculated = 2 };
enum class Fresh : uint8_t { Ok = 0, Old = 1, Missing = 2 };
enum class Origin : uint8_t { None = 0, Shelly = 1, Ecoflow = 2, Calculated = 3 };
enum class BattDir : int8_t { Discharging = -1, Idle = 0, Charging = 1 };

struct CalcSettings {
  GridSource gridSource = GridSource::Auto;
  HouseMode houseMode = HouseMode::Auto;
  bool invertShelly = false;   // Shelly falsch herum eingebaut
  bool invertBattery = false;  // falls Vorzeichen am echten Gerät anders
  bool invertStream = false;
  bool invertEfGrid = false;
  uint16_t efOldS = 90, efMissingS = 300;
  uint16_t shOldS = 15, shMissingS = 60;
  float smoothing = 0.5f;  // 0 = aus ... 0.9 = stark (Anteil alter Wert je Sekunde)
  bool schukoInHouse = false;  // Steckdosen der Stream zum Hausverbrauch zählen
};

struct Quantity {
  float w = 0;  // Watt bzw. Prozent
  Fresh fresh = Fresh::Missing;
  Origin origin = Origin::None;
  time_t lastEpoch = 0;  // Uhrzeit des letzten Empfangs der (ältesten) Eingangsgröße
  bool shown() const { return fresh != Fresh::Missing; }
};

struct Model {
  Quantity sun;     // PV gesamt
  Quantity pv[4];   // Einzeleingänge
  Quantity house;   // Hausverbrauch
  Quantity grid;    // Netz am Hausanschluss
  Quantity stream;  // Stream am Hausnetz
  Quantity battPower;
  Quantity soc;
  Quantity schuko;  // Summe Steckdosen der Stream
  BattDir battDir = BattDir::Idle;
  bool efSlave = false;     // konfigurierte Seriennummer ist Nebengerät
  float efHouseRaw = 0;     // zum Vergleich auf der Diagnoseseite
  float calcHouseRaw = 0;
  bool efHouseValid = false, calcHouseValid = false;
};

class Calculator {
 public:
  // dtS: Sekunden seit letztem Aufruf (für die Glättung)
  Model compute(const DataStore& ds, const CalcSettings& s, uint64_t nowMs, float dtS);
  void reset();

 private:
  struct Ema {
    float v = 0;
    bool init = false;
    float step(float x, float keepPerS, float dtS);
  };
  Ema sun_, house_, grid_, stream_, batt_;
};

Fresh freshness(uint64_t ageMs, uint16_t oldS, uint16_t missingS);

}  // namespace pv
