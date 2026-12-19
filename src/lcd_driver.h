// HD44780 (4-Bit) über PCF8574-I²C-Adapter. Schreibt nur geänderte Zellen
// (kein Flackern), lädt eigene Zeichen nur, wenn sich der Zeichensatz der
// Seite ändert, und kann sich jederzeit neu initialisieren (Zeichensalat).
#pragma once
#include <Wire.h>

#include "lcd_screen.h"

class LcdDriver {
 public:
  // addr 0 = automatisch (0x27, 0x3F und übrige PCF8574-Adressen)
  bool begin(TwoWire& wire, uint8_t addr);
  bool present() const { return addr_ != 0; }
  uint8_t address() const { return addr_; }
  // Überträgt den Puffer (nur Unterschiede). Gibt false bei I²C-Fehler.
  bool show(const pv::LcdScreen& s);
  // Neuinitialisierung ohne "clear" (kein sichtbares Flackern), danach alles neu schreiben
  bool reinit();
  void displayOn(bool on);
  uint32_t i2cErrors() const { return errors_; }

 private:
  bool initSequence();
  bool write4(uint8_t nibbleWithFlags);
  bool send(uint8_t value, bool data);
  bool command(uint8_t c) { return send(c, false); }
  bool setCursor(int row, int col);
  TwoWire* wire_ = nullptr;
  uint8_t addr_ = 0;
  uint8_t shadow_[pv::kRows][pv::kCols];
  bool shadowValid_ = false;
  uint32_t glyphId_ = 0;
  bool glyphValid_ = false;
  bool on_ = true;
  uint32_t errors_ = 0;
};
