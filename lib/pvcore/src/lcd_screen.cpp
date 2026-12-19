#include "lcd_screen.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace pv {

const uint8_t kGlyphAUml[8] = {0x0A, 0x00, 0x0E, 0x11, 0x1F, 0x11, 0x11, 0x00};
const uint8_t kGlyphOUml[8] = {0x0A, 0x00, 0x0E, 0x11, 0x11, 0x11, 0x0E, 0x00};
const uint8_t kGlyphUUml[8] = {0x0A, 0x00, 0x11, 0x11, 0x11, 0x11, 0x0E, 0x00};
const uint8_t kGlyphHourglass[8] = {0x1F, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x1F, 0x00};
const uint8_t kGlyphWifi[8] = {0x00, 0x0E, 0x11, 0x04, 0x0A, 0x00, 0x04, 0x00};

uint32_t utf8Next(const char*& s) {
  const unsigned char* p = reinterpret_cast<const unsigned char*>(s);
  uint32_t cp;
  int extra;
  if (p[0] < 0x80) {
    cp = p[0];
    extra = 0;
  } else if ((p[0] & 0xE0) == 0xC0) {
    cp = p[0] & 0x1F;
    extra = 1;
  } else if ((p[0] & 0xF0) == 0xE0) {
    cp = p[0] & 0x0F;
    extra = 2;
  } else if ((p[0] & 0xF8) == 0xF0) {
    cp = p[0] & 0x07;
    extra = 3;
  } else {
    s += 1;
    return '?';
  }
  for (int i = 1; i <= extra; ++i) {
    if ((p[i] & 0xC0) != 0x80) {  // abgeschnittene Folge
      s += i;
      return '?';
    }
    cp = (cp << 6) | (p[i] & 0x3F);
  }
  s += 1 + extra;
  return cp;
}

void LcdScreen::clear() {
  std::memset(cells_, ' ', sizeof cells_);
  glyphCount_ = 0;
  std::memset(glyphs_, 0, sizeof glyphs_);
}

void LcdScreen::clearRow(int row) {
  if (row >= 0 && row < kRows) std::memset(cells_[row], ' ', kCols);
}

int LcdScreen::glyph(const uint8_t pattern[8]) {
  for (int i = 0; i < glyphCount_; ++i)
    if (std::memcmp(glyphs_[i], pattern, 8) == 0) return i;
  if (glyphCount_ >= 8) return -1;
  std::memcpy(glyphs_[glyphCount_], pattern, 8);
  return glyphCount_++;
}

uint32_t LcdScreen::glyphSetId() const {
  uint32_t h = 2166136261u ^ static_cast<uint32_t>(glyphCount_);
  for (int i = 0; i < glyphCount_; ++i)
    for (int j = 0; j < 8; ++j) h = (h ^ glyphs_[i][j]) * 16777619u;
  return h;
}

uint8_t LcdScreen::mapCodepoint(uint32_t cp) {
  if (rom_ == LcdRom::A00) {
    if (cp == '\\') return '/';  // A00: 0x5C ist das Yen-Zeichen
    if (cp == '~') return '-';   // A00: 0x7E ist ein Pfeil
    if (cp >= 0x20 && cp < 0x7F) return static_cast<uint8_t>(cp);
    switch (cp) {
      case 0xE4: return 0xE1;  // ä
      case 0xF6: return 0xEF;  // ö
      case 0xFC: return 0xF5;  // ü
      case 0xDF: return 0xE2;  // ß
      case 0xB0: return 0xDF;  // °
      case 0xB5: return 0xE4;  // µ
      case 0xB7: return 0xA5;  // ·
      case 0xC4: { int g = glyph(kGlyphAUml); return g < 0 ? 'A' : static_cast<uint8_t>(g); }
      case 0xD6: { int g = glyph(kGlyphOUml); return g < 0 ? 'O' : static_cast<uint8_t>(g); }
      case 0xDC: { int g = glyph(kGlyphUUml); return g < 0 ? 'U' : static_cast<uint8_t>(g); }
      default: return '?';
    }
  }
  // A02: obere Hälfte entspricht für diese Zeichen ISO-8859-1
  if (cp >= 0x20 && cp < 0x7F) return static_cast<uint8_t>(cp);
  switch (cp) {
    case 0xE4: case 0xF6: case 0xFC: case 0xC4: case 0xD6: case 0xDC: case 0xDF: case 0xB0: case 0xB5: case 0xB7:
      return static_cast<uint8_t>(cp);
    default: return '?';
  }
}

int LcdScreen::measure(const char* s) const {
  int n = 0;
  while (*s) {
    utf8Next(s);
    ++n;
  }
  return n;
}

int LcdScreen::print(int row, int col, const char* s) {
  if (row < 0 || row >= kRows || !s) return 0;
  int n = 0;
  while (*s && col < kCols) {
    uint32_t cp = utf8Next(s);
    if (col >= 0) cells_[row][col] = mapCodepoint(cp);
    ++col;
    ++n;
  }
  return n;
}

void LcdScreen::field(int row, int col, int width, const char* s, Align a) {
  int len = measure(s);
  int start = col;
  if (len < width) {
    if (a == Align::Right) start = col + width - len;
    else if (a == Align::Center) start = col + (width - len) / 2;
  }
  for (int c = col; c < col + width && c < kCols; ++c) putCode(row, c, ' ');
  // nur innerhalb des Feldes schreiben
  int c = start;
  while (*s && c < col + width && c < kCols) {
    uint32_t cp = utf8Next(s);
    putCode(row, c, mapCodepoint(cp));
    ++c;
  }
}

void LcdScreen::rowDebug(int row, char* out) const {
  for (int c = 0; c < kCols; ++c) {
    uint8_t v = cells_[row][c];
    char ch;
    if (v < 8) ch = '#';
    else if (v >= 0x20 && v < 0x7F) ch = static_cast<char>(v);
    else if ((rom_ == LcdRom::A00 && v == 0xE1) || (rom_ == LcdRom::A02 && v == 0xE4)) ch = 'a';
    else if ((rom_ == LcdRom::A00 && v == 0xEF) || (rom_ == LcdRom::A02 && v == 0xF6)) ch = 'o';
    else if ((rom_ == LcdRom::A00 && v == 0xF5) || (rom_ == LcdRom::A02 && v == 0xFC)) ch = 'u';
    else if (v == 0xFF) ch = '#';
    else ch = '%';
    out[c] = ch;
  }
  out[kCols] = 0;
}

void formatPower(float w, char* out, size_t cap) {
  if (!std::isfinite(w)) {
    std::snprintf(out, cap, "--");
    return;
  }
  float a = std::fabs(w);
  if (a < 999.5f) {
    std::snprintf(out, cap, "%d W", static_cast<int>(std::lround(a)));
  } else if (a < 9995.0f) {
    int centi = static_cast<int>(std::lround(a / 10.0f));  // 1234 W -> 123 -> "1,23"
    std::snprintf(out, cap, "%d,%02d kW", centi / 100, centi % 100);
  } else {
    int deci = static_cast<int>(std::lround(a / 100.0f));
    std::snprintf(out, cap, "%d,%d kW", deci / 10, deci % 10);
  }
}

void formatEnergy(float wh, char* out, size_t cap) {
  if (!std::isfinite(wh) || wh < 0) wh = 0;
  float kwh = wh / 1000.0f;
  if (kwh < 99.95f) {
    int d = static_cast<int>(std::lround(kwh * 10));
    std::snprintf(out, cap, "%d,%d kWh", d / 10, d % 10);
  } else {
    std::snprintf(out, cap, "%ld kWh", std::lround(kwh));
  }
}

void formatClock(int h, int m, char* out, size_t cap) { std::snprintf(out, cap, "%02d:%02d", h, m); }

}  // namespace pv
