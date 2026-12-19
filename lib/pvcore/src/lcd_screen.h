// 4x20-Bildschirmpuffer in LCD-Codes plus Verwaltung der 8 eigenen Zeichen.
// UTF-8-Text wird je nach Zeichensatz (ROM A00 = japanisch, A02 = europäisch)
// umgesetzt. Fehlende Großumlaute werden als eigene Zeichen angelegt.
#pragma once
#include <cstddef>
#include <cstdint>

namespace pv {

enum class LcdRom : uint8_t { A00 = 0, A02 = 1 };
enum class Align : uint8_t { Left, Right, Center };

constexpr int kRows = 4;
constexpr int kCols = 20;

class LcdScreen {
 public:
  explicit LcdScreen(LcdRom rom = LcdRom::A00) : rom_(rom) { clear(); }
  void setRom(LcdRom r) { rom_ = r; }
  LcdRom rom() const { return rom_; }
  void clear();
  void clearRow(int row);

  // Schreibt UTF-8-Text ab Spalte col; schneidet am Zeilenende ab.
  // Gibt die Anzahl geschriebener Zellen zurück.
  int print(int row, int col, const char* utf8);
  // Schreibt Text in ein Feld [col, col+width) mit Ausrichtung.
  void field(int row, int col, int width, const char* utf8, Align a);
  void putCode(int row, int col, uint8_t code) {
    if (row >= 0 && row < kRows && col >= 0 && col < kCols) cells_[row][col] = code;
  }
  uint8_t code(int row, int col) const { return cells_[row][col]; }

  // Eigene Zeichen: gibt Code 0..7 zurück (gleiches Muster wird geteilt), -1 wenn voll.
  int glyph(const uint8_t pattern[8]);
  int glyphCount() const { return glyphCount_; }
  const uint8_t* glyphPattern(int i) const { return glyphs_[i]; }
  // Kennung des Zeichensatzes: ändert sich nur, wenn sich die Muster ändern.
  uint32_t glyphSetId() const;

  // Anzahl Zellen, die utf8 belegen würde (für Ausrichtung)
  int measure(const char* utf8) const;

  // Hilfsfunktion für Tests/Debug: Zeile als ASCII (eigene Zeichen als '#', Umlaute als a/o/u)
  void rowDebug(int row, char* out21) const;

 private:
  // Setzt einen Unicode-Codepunkt in einen LCD-Code um (ggf. eigenes Zeichen).
  uint8_t mapCodepoint(uint32_t cp);
  uint8_t cells_[kRows][kCols];
  uint8_t glyphs_[8][8];
  int glyphCount_ = 0;
  LcdRom rom_;
};

// Dekodiert das nächste UTF-8-Zeichen; ungültige Bytes werden zu '?'.
uint32_t utf8Next(const char*& s);

// Formatierung --------------------------------------------------------------
// Leistung: "642 W", ab 1000 W "1,23 kW" (ab 10 kW "12,3 kW")
void formatPower(float w, char* out, size_t cap);
// Energie in kWh mit einer Nachkommastelle: "3,2 kWh" (ab 100 kWh ganzzahlig)
void formatEnergy(float wh, char* out, size_t cap);
// Uhrzeit "14:32"
void formatClock(int hour, int minute, char* out, size_t cap);

// Glyphenmuster
extern const uint8_t kGlyphAUml[8];
extern const uint8_t kGlyphOUml[8];
extern const uint8_t kGlyphUUml[8];
extern const uint8_t kGlyphHourglass[8];  // Kennzeichen "Wert ist alt"
extern const uint8_t kGlyphWifi[8];

}  // namespace pv
