// Helligkeitsregelung nach Lichtsensor (LDR), mit Mindest-/Höchstwert,
// sanften Übergängen, Hysterese und verzögerter Dunkelabschaltung.
#pragma once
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
};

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
  BrightnessOut update(float mv, float dtS, const BrightnessSettings& s, bool wake, bool forceOff);
  void reset();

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
