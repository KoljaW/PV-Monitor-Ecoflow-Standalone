// Simulation („Freies Spiel“): erzeugt dynamische, glaubhafte Werte für alles, was EcoFlow Stream und Shelly
// liefern können – Sonne je Eingang mit Wolken und Jahreszeit, Hausverbrauch mit Geräten (Wasserkocher,
// Waschmaschine, Herd …), Akku mit Ladestand, Einspeisegrenze 800 W, Netz, Steckdosen, WLAN.
//
// Wichtig: Das ist ein vereinfachtes Modell für Anzeige- und Funktionstests, KEIN Abbild des echten
// Regelverhaltens der Stream. Annahmen (z. B. 1,92 kWh Akku, 1200 W Ladeleistung, 10 % Entladegrenze,
// Regelung auf ca. 10 W Netzbezug) stehen in docs/Simulation.md.
//
// Reine Logik ohne Arduino, am PC getestet. Die Firmware (src/sim_source.cpp) ruft step() auf und schreibt
// die Werte in denselben Datenspeicher wie die echten Quellen.
#pragma once
#include <cstdint>

namespace pv {

enum class SimScenario : uint8_t {
  Variable = 0,   // wechselhaft (Wolken ziehen durch)
  Sunny,          // sonniger Tag, viel Überschuss (Tipp)
  Overcast,       // trüber Tag
  BattLow,        // Akku fast leer
  BattFull,       // Akku voll, Einspeisung
  HighLoad,       // viel Verbrauch (viele Geräte)
  EfStale,        // Störung: EcoFlow-Werte veralten
  StreamOffline,  // Störung: Stream offline
  EfAuth,         // Störung: EcoFlow-Zugang abgelehnt
  ShellyDown,     // Störung: Shelly antwortet nicht
  Slave,          // Stream ist Nebengerät im Verbund
  Count
};
constexpr int kSimScenarios = static_cast<int>(SimScenario::Count);
const char* simScenarioName(uint8_t sc);

// Welche Störung zeigt ein Szenario? (setzt die Firmware um)
struct SimFaults {
  bool efStale = false, efOffline = false, efAuth = false, shellyDown = false, slave = false;
};
SimFaults simFaults(uint8_t sc);

struct SimOutput {
  float pv[4] = {};      // Eingänge 1–4 [W]
  float pvSum = 0;       // Summe [W]
  float house = 0;       // Hausverbrauch [W] (ohne Steckdosen der Stream)
  float stream = 0;      // Stream ins Hausnetz [W] (+ = liefert)
  float batt = 0;        // Akku [W] (+ = lädt)
  float soc = 0;         // Ladestand [%]
  float grid = 0;        // Netz am Zähler [W] (+ = Bezug)
  float schuko1 = 0, schuko2 = 0;  // Steckdosen der Stream [W]
  int rssi = -60;        // WLAN der Stream [dBm]
  uint8_t chgState = 0;  // 0 ruht, 1 entlädt, 2 lädt
  float phaseW[3] = {};  // Netz je Phase [W] (Shelly; Stream speist auf L1 ein)
  float phaseV[3] = {};  // Spannung je Phase [V]
  double importWh = 0, exportWh = 0;  // Zählerstände des Shelly
  float cloud = 0;       // Bewölkung 0..1 (für die Anzeige im Web)
  const char* device = "";  // größter laufender Verbraucher (für die Anzeige im Web)
};

class Simulator {
 public:
  // startMin: Uhrzeit (Minute des Tages), dayOfYear 1..366 (0 = Frühsommer), seed: Zufallsstart
  void begin(uint8_t scenario, float startMin, int dayOfYear, uint32_t seed);
  // Simulierte Zeit voranstellen (Sekunden). Große Schritte werden intern in kleine geteilt.
  void step(float simS);
  const SimOutput& out() const { return o_; }
  float minuteOfDay() const { return min_; }
  uint32_t dayIndex() const { return day_; }  // wie oft Mitternacht überschritten wurde
  uint8_t scenario() const { return sc_; }

  // Für Tests: Sonnenfaktor 0..1 ohne Wolken
  float clearSky(float minute) const;

 private:
  static constexpr int kMaxLoads = 6;
  struct Load {
    uint8_t type = 255;  // Index in der Gerätetabelle, 255 = frei
    float left = 0;      // Restdauer [s]
    float age = 0;       // Laufzeit [s]
  };
  void substep(float dt);
  float rnd();  // 0..1
  float houseLoad(float dt);
  uint32_t rng_ = 1;
  uint8_t sc_ = 0;
  float min_ = 720;
  uint32_t day_ = 0;
  int doy_ = 172;
  float cloud_ = 0.3f, cloudTarget_ = 0.3f;
  float shadeLeft_ = 0, shadeDepth_ = 0;
  float fridgeT_ = 0;
  float out_ = 0;  // geregelte Ausgangsleistung (träge)
  float soc_ = 50;
  float rssiDrift_ = 0;
  float ph_[3] = {};  // Hauslast je Phase (houseLoad)
  double imp_ = 0, exp_ = 0;
  Load loads_[kMaxLoads];
  SimOutput o_;
};

}  // namespace pv
