// Helligkeitsregelung nach Lichtsensor (LDR), mit Mindest-/Höchstwert,
// sanften Übergängen, Hysterese und verzögerter Dunkelabschaltung.
#pragma once
#include <cmath>
#include <cstdint>

namespace pv {

struct BrightnessSettings {
  uint8_t minPct = 8;        // Mindesthelligkeit (wenn an)
  uint8_t maxPct = 100;      // Höchsthelligkeit
  float luxLow = 5;          // ab hier Mindesthelligkeit
  float luxHigh = 300;       // ab hier Höchsthelligkeit
  float darkLux = 1.0f;      // darunter: "völlig dunkel" -> Anzeige aus
  uint16_t darkDelayS = 120; // so lange dunkel, bevor abgeschaltet wird
  float lightLux = 2.5f;     // darüber: wieder an (Hysterese; >= darkLux)
  uint16_t lightDelayS = 2;  // so lange hell, bevor wieder eingeschaltet wird
  float filterS = 2.0f;      // Glättung des Sensorwerts (Zeitkonstante)
  uint8_t rampPctS = 40;     // Übergangsgeschwindigkeit der Beleuchtung (%/s)
  uint8_t stepPct = 4;       // neue Zielhelligkeit erst ab diesem Unterschied (Hysterese)
  uint8_t wakePct = 20;      // Helligkeit nach Tastendruck im Dunkeln
  uint16_t wakeS = 30;       // so lange bleibt die Anzeige nach Tastendruck an
  uint8_t fallbackPct = 50;  // Sensor gestört
  bool sensorInverted = false;  // LDR auf der Masseseite statt an 3,3 V
  bool sensorEnabled = true;
  float ldrR10 = 15000;      // LDR-Widerstand bei 10 Lux (GL5528 typ. 10-20 kOhm)
  float ldrGamma = 0.7f;
  float fixedR = 10000;      // Festwiderstand des Spannungsteilers
  // Dunkelbereich erweitern: interner Pull-Widerstand des ESP32 parallel zum LDR.
  // Hält die Spannung im Dunkeln unter der Sättigung des ADC (~2,9 V), damit 0,1–3 Lux unterscheidbar bleiben.
  uint8_t ldrAssist = 1;     // 0 = aus, 1 = automatisch (nur wenn messbar wirksam), 2 = immer
  float pullR = 45000;       // Startwert des internen Widerstands (wird im Betrieb nachgemessen)
};

// Ein Messzyklus des Lichtsensors: ohne und (falls benutzt) mit internem Pull-Widerstand
struct LdrSample {
  float mvPlain = -1;   // Spannung ohne Hilfswiderstand
  float mvAssist = -1;  // Spannung mit Hilfswiderstand (-1 = nicht gemessen)
};

// Gelernte Werte des Lichtsensors. Werden gespeichert, sonst verschiebt sich nach jedem Neustart die Lux-Skala im Dunkeln
// und die eingestellten Schwellen passen nicht mehr (bis 1.0.0)
struct LdrCal {
  float rp = 0;    // interner Widerstand, gemessen bei Dämmerlicht
  float top = 0;   // höchster Teilerwiderstand mit Hilfswiderstand = dunkelster bisher gemessener Zustand
  float base = 0;  // Startwert aus den Einstellungen, zu dem beides gehört
};

// Rechnet Messungen in ca. Lux um, misst den internen Widerstand nach und
// entscheidet, ob der Hilfswiderstand wirkt. Reine Rechnung, PC-getestet.
class LdrEstimator {
 public:
  static constexpr float kTopShare = 0.90f;  // der dunkelste bekannte Zustand liegt bei 90 % des internen Widerstands
  static constexpr float kAdcSatMv = 2400;  // darüber ist der ADC des ESP32-C3 ungenau bzw. gesättigt
  float update(const LdrSample& x, const BrightnessSettings& s);  // -> Lux, -1 = unbekannt
  float pullR() const { return cal_.rp; }
  int assistState() const { return state_; }  // 0 = unbekannt, 1 = wirkt, 2 = wirkt nicht
  bool usingAssist() const { return used_; }
  bool saturated() const { return sat_; }      // ohne Hilfe am Messbereichsende
  void reset() { *this = LdrEstimator(); }
  void restore(const LdrCal& c) { cal_ = saved_ = c; }
  LdrCal cal() const { return cal_; }
  bool calChanged() const;  // seit dem letzten Speichern um mehr als 3 % geändert
  void markSaved() { saved_ = cal_; }

 private:
  static float effective(const LdrCal& c) { return std::fmax(c.rp, c.top / kTopShare); }  // damit wird gerechnet
  LdrCal cal_, saved_;
  int state_ = 0;
  int effect_ = 0, noEffect_ = 0;
  bool used_ = false, sat_ = false;
};

// LDR-Widerstand aus Spannung (mit optional parallelem Pull-Widerstand rp, 0 = keiner).
// Liefert -1 bei ungültigem Wert, sehr großen Wert bei "LDR praktisch offen".
float ldrResistance(float mv, const BrightnessSettings& s, float rp, float vccMv = 3300);
float ldrLuxFromR(float r, const BrightnessSettings& s);

struct BrightnessOut {
  uint8_t pwmPct = 50;   // aktueller (gerampter) PWM-Wert
  bool displayOn = true;
  bool sensorFault = false;
  float lux = -1;        // ca.-Wert, -1 = unbekannt
};

// Umrechnung Spannung -> ca. Lux (LDR-Kennlinie). -1 bei ungültigem Wert.
float ldrMillivoltsToLux(float mv, const BrightnessSettings& s, float vccMv = 3300);

class BrightnessController {
 public:
  // mv < 0: Sensor nicht lesbar. wake: Taster hat für 30 s geweckt.
  // forceOff: Nachtzeit nach Uhr (KANN-Anforderung)
  // luxIn >= 0: bereits berechneter Lux-Wert (LdrEstimator), sonst aus mv berechnet
  BrightnessOut update(float mv, float dtS, const BrightnessSettings& s, bool wake, bool forceOff, float luxIn = -2);
  void reset();
  // Nach einem Neustart im Dunkeln: aus bleiben, statt erst nach der Wartezeit wieder auszugehen
  void startDark() { dark_ = true; current_ = 0; }

 private:
  float filtLux_ = -1;
  float target_ = 50, current_ = 0;
  float darkS_ = 0, lightS_ = 0;
  bool dark_ = false;
  float lastMv_ = -1, noise_ = 0;
  float railS_ = 0;
  bool fault_ = false;
};

}  // namespace pv
