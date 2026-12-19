#include "lcd_driver.h"

#include <Arduino.h>

// Übliche Belegung der PCF8574-Adapter: P0=RS P1=RW P2=E P3=Licht P4..P7=D4..D7
namespace {
constexpr uint8_t RS = 0x01;
constexpr uint8_t EN = 0x04;
constexpr uint8_t BL = 0x08;  // Transistor des Adapters immer an; gedimmt wird per PWM am LED-Jumper
const uint8_t kRowAddr[4] = {0x00, 0x40, 0x14, 0x54};
}  // namespace

bool LcdDriver::begin(TwoWire& wire, uint8_t addr) {
  wire_ = &wire;
  addr_ = 0;
  const uint8_t candidates[] = {0x27, 0x3F, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E};
  if (addr) {
    wire_->beginTransmission(addr);
    if (wire_->endTransmission() == 0) addr_ = addr;
  } else {
    for (uint8_t a : candidates) {
      wire_->beginTransmission(a);
      if (wire_->endTransmission() == 0) {
        addr_ = a;
        break;
      }
    }
  }
  if (!addr_) return false;
  return reinit();
}

bool LcdDriver::write4(uint8_t v) {
  wire_->beginTransmission(addr_);
  wire_->write(v | BL | EN);
  wire_->write((v | BL) & ~EN);  // fallende Flanke übernimmt
  bool ok = wire_->endTransmission() == 0;
  if (!ok) errors_++;
  return ok;
}

bool LcdDriver::send(uint8_t value, bool data) {
  uint8_t f = data ? RS : 0;
  bool ok = write4((value & 0xF0) | f);
  ok &= write4(((value << 4) & 0xF0) | f);
  return ok;
}

bool LcdDriver::initSequence() {
  // Datenblatt HD44780, Abb. 24: dreimal 8-Bit, dann 4-Bit
  delay(50);
  bool ok = write4(0x30);
  delayMicroseconds(4500);
  ok &= write4(0x30);
  delayMicroseconds(150);
  ok &= write4(0x30);
  delayMicroseconds(150);
  ok &= write4(0x20);
  ok &= command(0x28);                   // 4 Bit, 2 Zeilen (=4 bei 2004), 5x8
  ok &= command(on_ ? 0x0C : 0x08);      // Anzeige an/aus, kein Cursor
  ok &= command(0x06);                   // Cursor nach rechts, kein Schieben
  return ok;
}

bool LcdDriver::reinit() {
  if (!addr_) return false;
  bool ok = initSequence();
  shadowValid_ = false;
  glyphValid_ = false;
  return ok;
}

void LcdDriver::displayOn(bool on) {
  if (on == on_ || !addr_) return;
  on_ = on;
  command(on ? 0x0C : 0x08);
}

bool LcdDriver::setCursor(int row, int col) { return command(0x80 | (kRowAddr[row] + col)); }

bool LcdDriver::show(const pv::LcdScreen& s) {
  if (!addr_) return false;
  bool ok = true;
  // Eigene Zeichen nur beim Seitenwechsel/Zeichensatzwechsel laden
  uint32_t gid = s.glyphSetId();
  if (!glyphValid_ || gid != glyphId_) {
    ok &= command(0x40);
    for (int i = 0; i < s.glyphCount(); ++i)
      for (int j = 0; j < 8; ++j) ok &= send(s.glyphPattern(i)[j], true);
    glyphId_ = gid;
    glyphValid_ = ok;
    shadowValid_ = false;  // Zellen mit eigenen Zeichen neu schreiben
  }
  for (int r = 0; r < pv::kRows; ++r) {
    int c = 0;
    while (c < pv::kCols) {
      if (shadowValid_ && shadow_[r][c] == s.code(r, c)) {
        ++c;
        continue;
      }
      ok &= setCursor(r, c);
      while (c < pv::kCols && !(shadowValid_ && shadow_[r][c] == s.code(r, c))) {
        uint8_t v = s.code(r, c);
        if (send(v, true)) shadow_[r][c] = v;
        else ok = false;
        ++c;
      }
    }
  }
  shadowValid_ = ok;
  return ok;
}
