#include "pages.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace pv {

const char* errorShortText(ErrorCode e) {
  switch (e) {
    case E_NONE: return "Alles in Ordnung";
    case E_WIFI: return "Kein WLAN";
    case E_CLOUD: return "EcoFlow-Cloud nicht erreichbar";
    case E_AUTH: return "EcoFlow-Zugang abgelehnt";
    case E_STREAM_OFFLINE: return "Speicher meldet sich nicht";
    case E_SHELLY: return "Shelly nicht erreichbar";
    case E_SHELLY_AUTH: return "Shelly-Passwort falsch";
    case E_SN: return "Keine Daten zur Seriennummer";
    case E_TIME: return "Uhrzeit nicht gestellt";
    case E_LDR: return "Lichtsensor gestört";
    case E_SAFE: return "Abgesicherter Modus";
    case E_NOCONFIG: return "Einrichtung fehlt";
    case E_SLAVE: return "Nebengerät eingetragen";
    case E_BADDATA: return "Viele unlesbare Nachrichten";
    case E_MEMORY: return "Speicher knapp";
    default: return "?";
  }
}

ErrorCode primaryMessage(uint32_t mask) {
  // Reihenfolge = Wichtigkeit für die Nutzerin / den Nutzer
  const ErrorCode order[] = {E_NOCONFIG, E_WIFI, E_AUTH, E_CLOUD, E_STREAM_OFFLINE, E_SN, E_SLAVE};
  for (ErrorCode e : order)
    if (mask & (1u << e)) return e;
  return E_NONE;  // Shelly, Uhr, Sensor usw. nur als kleiner Hinweis
}

namespace {

// Eine Zeile "Label   Wert" mit Kennzeichnung alter/fehlender Werte
void valueRow(LcdScreen& s, int row, const char* label, const Quantity& q, bool power = true) {
  s.clearRow(row);
  int lw = s.print(row, 0, label);
  if (q.fresh == Fresh::Missing) {
    if (q.lastEpoch != 0) {
      // "-- seit 14:32" mit Uhrzeit des letzten Empfangs
      time_t t = q.lastEpoch;
      struct tm tmv;
#if defined(_WIN32)
      localtime_s(&tmv, &t);
#else
      localtime_r(&t, &tmv);
#endif
      char b[24];
      std::snprintf(b, sizeof b, "-- seit %02d:%02d", tmv.tm_hour, tmv.tm_min);
      s.field(row, lw, kCols - lw, b, Align::Right);
    } else {
      s.field(row, lw, kCols - lw, "--", Align::Right);
    }
    return;
  }
  char v[16];
  if (power) formatPower(q.w, v, sizeof v);
  else std::snprintf(v, sizeof v, "%d %%", static_cast<int>(std::lround(q.w)));
  int vw = s.measure(v);
  s.field(row, kCols - vw, vw, v, Align::Right);
  if (q.fresh == Fresh::Old) {
    int g = s.glyph(kGlyphHourglass);
    int col = kCols - vw - 2;
    if (col < lw) col = lw;  // zur Not direkt hinter das Label
    if (g >= 0 && col < kCols - vw) s.putCode(row, col, static_cast<uint8_t>(g));
  }
}

void renderMain(const UiContext& c, LcdScreen& s) {
  const Model& m = c.model;
  valueRow(s, 0, "Sonne:", m.sun);
  valueRow(s, 1, "Haus:", m.house);

  // Akku
  s.clearRow(2);
  s.print(2, 0, "Akku:");
  if (!m.soc.shown()) {
    valueRow(s, 2, "Akku:", m.soc, false);
  } else {
    const char* dir = m.battDir == BattDir::Charging ? "lädt" : (m.battDir == BattDir::Discharging ? "liefert" : "ruht");
    char soc[8];
    std::snprintf(soc, sizeof soc, "%d %%", static_cast<int>(std::lround(m.soc.w)));
    bool done = false;
    if (c.showBattPower && m.battPower.shown() && m.battDir != BattDir::Idle) {
      // Kompakte Leistung ("200W", "1,2kW") nur, wenn alles in die Zeile passt
      char p[12];
      float a = std::fabs(m.battPower.w);
      if (a < 999.5f) std::snprintf(p, sizeof p, "%dW", static_cast<int>(std::lround(a)));
      else {
        int d = static_cast<int>(std::lround(a / 100.0f));
        std::snprintf(p, sizeof p, "%d,%dkW", d / 10, d % 10);
      }
      int socV = static_cast<int>(std::lround(m.soc.w));
      char line[40];
      std::snprintf(line, sizeof line, "Akku: %d%% %s %s", socV, dir, p);
      if (s.measure(line) > kCols) std::snprintf(line, sizeof line, "Akku %d%% %s %s", socV, dir, p);
      if (s.measure(line) <= kCols) {
        s.clearRow(2);
        s.print(2, 0, line);
        done = true;
      }
    }
    if (!done) {
      s.field(2, 5, 7, soc, Align::Right);
      s.field(2, 13, 7, dir, Align::Right);
    }
    if (m.soc.fresh == Fresh::Old) {
      int g = s.glyph(kGlyphHourglass);
      if (g >= 0) s.putCode(2, 5, static_cast<uint8_t>(g));
    }
  }

  // Netz
  if (!m.grid.shown()) {
    valueRow(s, 3, "Netz:", m.grid);
    if (c.shellyConfigured && m.grid.lastEpoch == 0) s.field(3, 5, 15, "Shelly fehlt", Align::Right);
  } else {
    bool feed = m.grid.w < -0.5f;
    Quantity q = m.grid;
    q.w = std::fabs(q.w);
    valueRow(s, 3, feed ? "Einspeisung:" : "Netzbezug:", q);
  }
}

void renderToday(const UiContext& c, LcdScreen& s) {
  const DayTotals& t = c.today;
  char v[16];
  struct Row {
    const char* label;
    float wh;
  } rows[4] = {{"Sonne heute:", t.sunWh}, {"Verbrauch:", t.houseWh}, {"Bezug:", t.importWh}, {"Einspeisung:", t.exportWh}};
  for (int r = 0; r < 4; ++r) {
    s.print(r, 0, rows[r].label);
    if (t.date == 0) {
      s.field(r, 12, 8, "--", Align::Right);
      continue;
    }
    formatEnergy(rows[r].wh, v, sizeof v);
    s.field(r, 12, 8, v, Align::Right);
  }
  if (t.hasGap() && s.code(0, 12) == ' ') s.putCode(0, 12, '*');  // Tag mit Datenlücke
}

// --- Großziffern: 3 Spalten x 4 Zeilen, 8 Halbzeilen pro Ziffer
const uint8_t kBigDigits[10][8] = {
    {7, 5, 5, 5, 5, 5, 5, 7},  // 0
    {6, 2, 2, 2, 2, 2, 2, 7},  // 1
    {7, 1, 1, 7, 4, 4, 4, 7},  // 2
    {7, 1, 1, 7, 1, 1, 1, 7},  // 3
    {5, 5, 5, 7, 1, 1, 1, 1},  // 4
    {7, 4, 4, 7, 1, 1, 1, 7},  // 5
    {7, 4, 4, 7, 5, 5, 5, 7},  // 6
    {7, 1, 1, 1, 1, 1, 1, 1},  // 7
    {7, 5, 5, 7, 5, 5, 5, 7},  // 8
    {7, 5, 5, 7, 1, 1, 1, 7},  // 9
};
const uint8_t kUpper[8] = {0x1F, 0x1F, 0x1F, 0x1F, 0, 0, 0, 0};
const uint8_t kLower[8] = {0, 0, 0, 0, 0x1F, 0x1F, 0x1F, 0x1F};
const uint8_t kFull[8] = {0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F};

struct BigGlyphs {
  int up, lo, full;
};

void bigHalfRows(LcdScreen& s, const BigGlyphs& g, int col, const uint8_t rows[8], int width) {
  for (int r = 0; r < 4; ++r) {
    for (int x = 0; x < width; ++x) {
      int bit = width - 1 - x;
      bool top = (rows[2 * r] >> bit) & 1;
      bool bot = (rows[2 * r + 1] >> bit) & 1;
      uint8_t code = ' ';
      if (top && bot) code = static_cast<uint8_t>(g.full);
      else if (top) code = static_cast<uint8_t>(g.up);
      else if (bot) code = static_cast<uint8_t>(g.lo);
      s.putCode(r, col + x, code);
    }
  }
}

const uint8_t kGlyphBarEmpty[8] = {0x1F, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x1F};

// Breite (Spalten, ohne Abstand nach dem letzten Zeichen) von "123", "1,2", "14:32"
int bigWidth(const char* txt) {
  int w = 0;
  for (const char* p = txt; *p; ++p) {
    if ((*p >= '0' && *p <= '9') || *p == '-') w += 4;
    else if (*p == ',' || *p == ':') w += 2;
  }
  return w > 0 ? w - 1 : 0;
}

// Zeichnet "123", "1,2", "--" oder "14:32" ab Spalte col; gibt die Endspalte (exklusiv) zurück
int bigNumber(LcdScreen& s, const BigGlyphs& g, const char* txt, int col = 0) {
  for (const char* p = txt; *p; ++p) {
    if (*p >= '0' && *p <= '9') {
      bigHalfRows(s, g, col, kBigDigits[*p - '0'], 3);
      col += 4;
    } else if (*p == ',') {
      const uint8_t comma[8] = {0, 0, 0, 0, 0, 0, 1, 1};
      bigHalfRows(s, g, col, comma, 1);
      col += 2;
    } else if (*p == ':') {
      const uint8_t colon[8] = {0, 0, 1, 0, 0, 1, 0, 0};
      bigHalfRows(s, g, col, colon, 1);
      col += 2;
    } else if (*p == '-') {
      const uint8_t dash[8] = {0, 0, 0, 7, 0, 0, 0, 0};
      bigHalfRows(s, g, col, dash, 3);
      col += 4;
    }
  }
  return col;
}

}  // namespace

const char* bigFieldName(BigField f) {
  switch (f) {
    case BigField::Sun: return "Sonne jetzt";
    case BigField::House: return "Haus jetzt";
    case BigField::Grid: return "Netz (Bezug/Einspeisung)";
    case BigField::Soc: return "Akkustand";
    case BigField::BattPower: return "Akku-Leistung";
    case BigField::Stream: return "Speicher ans Haus";
    case BigField::Surplus: return "Überschuss";
    case BigField::Clock: return "Uhrzeit";
    case BigField::SunToday: return "Sonne heute (kWh)";
    case BigField::HouseToday: return "Verbrauch heute (kWh)";
    case BigField::ImportToday: return "Bezug heute (kWh)";
    case BigField::ExportToday: return "Einspeisung heute (kWh)";
    case BigField::Autarky: return "Autarkie heute (%)";
    default: return "?";
  }
}

static float surplusW(const UiContext& c) {
  const Model& m = c.model;
  if (m.grid.shown() && m.grid.w < 0) return -m.grid.w;
  if (m.sun.shown() && m.house.shown() && m.sun.w > m.house.w) return m.sun.w - m.house.w;
  return 0;
}

static bool todayValid(const UiContext& c) { return c.timeValid && c.today.date != 0; }

bool bigFieldUseful(BigField f, const UiContext& c, bool skipIdle) {
  const Model& m = c.model;
  switch (f) {
    case BigField::Clock: return c.timeValid;
    case BigField::SunToday:
    case BigField::HouseToday:
    case BigField::ImportToday:
    case BigField::ExportToday: return todayValid(c);
    case BigField::Autarky: return todayValid(c) && c.today.houseWh > 50;
    default: break;
  }
  if (!skipIdle) return true;
  switch (f) {
    case BigField::Sun: return m.sun.shown() && m.sun.w >= 20;  // nachts überspringen
    case BigField::Grid: return m.grid.shown();
    case BigField::Soc: return m.soc.shown();
    case BigField::BattPower: return m.battPower.shown() && m.battDir != BattDir::Idle;
    case BigField::Stream: return m.stream.shown() && std::fabs(m.stream.w) >= 20;
    case BigField::Surplus: return surplusW(c) >= 20;
    default: return true;
  }
}

BigField BigCycler::tick(float dtS, uint16_t mask, uint16_t cycleS, bool skipIdle, const UiContext& c) {
  if (mask == 0) mask = 1;
  t_ += dtS;
  auto inMask = [&](int i) { return i >= 0 && i < kBigFields && ((mask >> i) & 1u); };
  bool curOk = inMask(idx_) && bigFieldUseful(static_cast<BigField>(idx_), c, skipIdle);
  if (!curOk || (cycleS > 0 && t_ >= cycleS)) {
    int start = idx_ < 0 ? kBigFields - 1 : idx_;
    int found = -1;
    for (int k = 1; k <= kBigFields; ++k) {
      int i = (start + k) % kBigFields;
      if (inMask(i) && bigFieldUseful(static_cast<BigField>(i), c, skipIdle)) {
        found = i;
        break;
      }
    }
    if (found < 0) {  // nichts "Sinnvolles": ersten gewählten Wert trotzdem zeigen
      for (int i = 0; i < kBigFields; ++i)
        if (inMask(i)) {
          found = i;
          break;
        }
    }
    if (found != idx_ || !curOk) t_ = 0;
    if (cycleS > 0 && t_ >= cycleS) t_ = 0;
    idx_ = found;
  }
  return static_cast<BigField>(idx_ < 0 ? 0 : idx_);
}

namespace {

static void bigPower(float w, char* num, size_t cap, const char*& unit) {
  float a = std::fabs(w);
  unit = "Watt";
  if (a < 999.5f) {
    std::snprintf(num, cap, "%d", static_cast<int>(std::lround(a)));
  } else if (a < 9950.0f) {
    int d = static_cast<int>(std::lround(a / 100.0f));
    std::snprintf(num, cap, "%d,%d", d / 10, d % 10);
    unit = "kW";
  } else {
    std::snprintf(num, cap, "%d", static_cast<int>(std::lround(a / 1000.0f)));
    unit = "kW";
  }
}

static void bigEnergy(float wh, char* num, size_t cap) {
  float kwh = (std::isfinite(wh) && wh > 0) ? wh / 1000.0f : 0;
  if (kwh < 99.95f) {
    int d = static_cast<int>(std::lround(kwh * 10));
    std::snprintf(num, cap, "%d,%d", d / 10, d % 10);
  } else {
    std::snprintf(num, cap, "%d", static_cast<int>(std::lround(kwh)));
  }
}

static const char* battWord(BattDir d) {
  return d == BattDir::Charging ? "lädt" : d == BattDir::Discharging ? "liefert" : "ruht";
}

void renderBig(const UiContext& c, LcdScreen& s) {
  BigGlyphs g{s.glyph(kUpper), s.glyph(kLower), s.glyph(kFull)};
  const Model& m = c.model;
  char num[12] = "--";
  const char* label = "";
  const char* unit = "";
  char x1[24] = "", x2[24] = "";
  int bar = -1;  // 0..100: Balken in Zeile 3 des Infobereichs
  const Quantity* q = nullptr;
  auto power = [&](const Quantity& qq) {
    q = &qq;
    if (qq.shown()) bigPower(qq.w, num, sizeof num, unit);
  };
  auto energy = [&](float wh, const char* lb) {
    label = lb;
    std::snprintf(x1, sizeof x1, "heute");
    unit = "kWh";
    if (todayValid(c)) bigEnergy(wh, num, sizeof num);
  };

  switch (c.bigField) {
    case BigField::Clock: {
      if (c.timeValid) {
        formatClock(c.hour, c.minute, num, sizeof num);
        int w = bigWidth(num);
        bigNumber(s, g, num, (kCols - w) / 2);
      } else {
        s.field(1, 0, 20, "Uhrzeit noch", Align::Center);
        s.field(2, 0, 20, "nicht gestellt", Align::Center);
      }
      return;
    }
    case BigField::Sun:
      label = "Sonne";
      power(m.sun);
      if (todayValid(c)) {
        std::snprintf(x1, sizeof x1, "heute");
        formatEnergy(c.today.sunWh, x2, sizeof x2);
      }
      break;
    case BigField::House:
      label = "Haus";
      power(m.house);
      if (todayValid(c)) {
        std::snprintf(x1, sizeof x1, "heute");
        formatEnergy(c.today.houseWh, x2, sizeof x2);
      }
      break;
    case BigField::Grid: {
      bool exp = m.grid.shown() && m.grid.w < -0.5f;
      label = exp ? "Einsp." : "Bezug";
      power(m.grid);
      if (todayValid(c)) {
        std::snprintf(x1, sizeof x1, "heute");
        formatEnergy(exp ? c.today.exportWh : c.today.importWh, x2, sizeof x2);
      }
      break;
    }
    case BigField::Soc:
      label = "Akku";
      q = &m.soc;
      if (m.soc.shown()) {
        int v = static_cast<int>(std::lround(m.soc.w));
        if (v > 100) v = 100;
        if (v < 0) v = 0;
        std::snprintf(num, sizeof num, "%d", v);
        unit = "%";
        bar = v;
        if (m.battDir != BattDir::Idle) std::snprintf(x1, sizeof x1, "%s", battWord(m.battDir));
      }
      break;
    case BigField::BattPower:
      label = "Akku";
      power(m.battPower);
      if (m.battPower.shown()) std::snprintf(x1, sizeof x1, "%s", battWord(m.battDir));
      if (m.soc.shown()) std::snprintf(x2, sizeof x2, "%d %%", static_cast<int>(std::lround(m.soc.w)));
      break;
    case BigField::Stream:
      label = "Speicher";
      power(m.stream);
      std::snprintf(x1, sizeof x1, "ans Haus");
      break;
    case BigField::Surplus: {
      label = "Übersch.";
      bool any = m.grid.shown() || (m.sun.shown() && m.house.shown());
      if (any) bigPower(surplusW(c), num, sizeof num, unit);
      if (c.tipActive) {
        std::snprintf(x1, sizeof x1, "Jetzt");
        std::snprintf(x2, sizeof x2, "waschen!");
      }
      break;
    }
    case BigField::SunToday: energy(c.today.sunWh, "Sonne"); break;
    case BigField::HouseToday: energy(c.today.houseWh, "Haus"); break;
    case BigField::ImportToday: energy(c.today.importWh, "Bezug"); break;
    case BigField::ExportToday: energy(c.today.exportWh, "Einsp."); break;
    case BigField::Autarky:
      label = "Autarkie";
      std::snprintf(x1, sizeof x1, "heute");
      unit = "%";
      if (todayValid(c) && c.today.houseWh > 50) {
        float a = 1.0f - c.today.importWh / c.today.houseWh;
        int v = static_cast<int>(std::lround((a < 0 ? 0 : a > 1 ? 1 : a) * 100));
        std::snprintf(num, sizeof num, "%d", v);
        bar = v;
      }
      break;
    default: break;
  }
  if (q && !q->shown()) {
    std::snprintf(num, sizeof num, "--");
    unit = "";
    x1[0] = x2[0] = 0;
    bar = -1;
  }

  // Zahl rechtsbündig vor dem Infobereich (8 Spalten, bei breiten Zahlen schmaler)
  int w = bigWidth(num);
  int infoW = kCols - w - 1;
  if (infoW > 8) infoW = 8;
  if (infoW < 0) infoW = 0;
  int infoCol = kCols - infoW;
  int numCol = infoCol - 1 - w;
  if (numCol < 0) numCol = 0;
  bigNumber(s, g, num, numCol);
  if (infoW <= 0) return;
  s.field(0, infoCol, infoW, label, Align::Right);
  s.field(1, infoCol, infoW, x1, Align::Right);
  if (bar >= 0) {
    int full = s.glyph(kFull), empty = s.glyph(kGlyphBarEmpty);
    int n = static_cast<int>(std::lround(bar * infoW / 100.0f));
    if (bar > 0 && n == 0) n = 1;
    for (int i = 0; i < infoW; ++i)
      s.putCode(2, infoCol + i, static_cast<uint8_t>(i < n ? full : (empty >= 0 ? empty : '-')));
  } else {
    s.field(2, infoCol, infoW, x2, Align::Right);
  }
  s.field(3, infoCol, infoW, unit, Align::Right);
  if (q && q->fresh == Fresh::Old) {
    int hg = s.glyph(kGlyphHourglass);
    if (hg >= 0) s.putCode(3, infoCol, static_cast<uint8_t>(hg));
  }
}

void renderTip(const UiContext& c, LcdScreen& s) {
  s.field(0, 0, 20, "Viel Sonne!", Align::Center);
  s.field(1, 0, 20, "Jetzt waschen oder", Align::Center);
  s.field(2, 0, 20, "spülen lohnt sich.", Align::Center);
  float surplus = 0;
  if (c.model.grid.shown() && c.model.grid.w < 0) surplus = -c.model.grid.w;
  else if (c.model.sun.shown() && c.model.house.shown()) surplus = c.model.sun.w - c.model.house.w;
  if (surplus > 0) {
    char v[12], line[24];
    formatPower(surplus, v, sizeof v);
    std::snprintf(line, sizeof line, "Überschuss: %s", v);
    s.field(3, 0, 20, line, Align::Center);
  }
}

void renderInfo(const UiContext& c, LcdScreen& s) {
  char b[32];
  if (c.simActive && c.simHour >= 0) {
    std::snprintf(b, sizeof b, "SIMULATION  %02d:%02d", c.simHour, c.simMinute);
  } else if (c.timeValid) {
    std::snprintf(b, sizeof b, "%02d:%02d  %02d.%02d.%04d", c.hour, c.minute, c.day, c.month, c.year);
  } else {
    std::snprintf(b, sizeof b, "Uhrzeit: --:--");
  }
  s.print(0, 0, b);
  std::snprintf(b, sizeof b, "IP %s", c.ip[0] ? c.ip : "--");
  s.print(1, 0, b);
  if (c.rssi != 0) std::snprintf(b, sizeof b, "WLAN %ddBm", c.rssi);
  else std::snprintf(b, sizeof b, "WLAN --");
  s.print(2, 0, b);
  s.field(2, 11, 9, c.version, Align::Right);
  // Fehlercodes: bis zu 4 Codes
  int n = 0;
  char codes[24] = "";
  for (int e = 1; e < E_COUNT && n < 4; ++e) {
    if (c.errorMask & (1u << e)) {
      char one[6];
      std::snprintf(one, sizeof one, "%sE%02d", n ? " " : "", e);
      std::strncat(codes, one, sizeof codes - std::strlen(codes) - 1);
      ++n;
    }
  }
  if (n == 0) s.print(3, 0, "Fehler: keine");
  else {
    std::snprintf(b, sizeof b, "Fehler: %s", codes);
    s.print(3, 0, b);
  }
}

void renderMessage(const UiContext& c, LcdScreen& s) {
  const char *l0 = "", *l1 = "", *l2 = "";
  switch (c.message) {
    case E_WIFI: l0 = "Kein WLAN"; l1 = "Bitte Router prüfen"; l2 = "Ich versuche weiter"; break;
    case E_CLOUD: l0 = "Keine Verbindung"; l1 = "zu EcoFlow."; l2 = "Ich versuche weiter"; break;
    case E_AUTH: l0 = "EcoFlow-Zugang"; l1 = "abgelehnt."; l2 = "Passwort prüfen"; break;
    case E_STREAM_OFFLINE: l0 = "Akku meldet sich"; l1 = "nicht."; l2 = "Speicher prüfen"; break;
    case E_SN: l0 = "Keine Daten vom"; l1 = "Akku. Seriennummer"; l2 = "prüfen"; break;
    case E_SLAVE: l0 = "Nebengerät gewählt:"; l1 = "Seriennummer des"; l2 = "Hauptgeräts nehmen"; break;
    case E_NOCONFIG: l0 = "Bitte einrichten:"; l1 = "Taste 5 s halten"; l2 = ""; break;
    case E_SAFE: l0 = "3 Abstürze in Folge"; l1 = "Nur Webinterface"; l2 = "läuft - dort Hilfe"; break;
    default: l0 = errorShortText(c.message); break;
  }
  s.field(0, 0, 20, l0, Align::Center);
  s.field(1, 0, 20, l1, Align::Center);
  s.field(2, 0, 20, l2, Align::Center);
  char code[12];
  std::snprintf(code, sizeof code, "E%02d", c.message);
  s.field(3, 17, 3, code, Align::Right);
}

void renderSetup(const UiContext& c, LcdScreen& s) {
  if (c.setupStaConnected) {
    s.print(0, 0, "Im WLAN verbunden.");
    s.print(1, 0, "Im Browser öffnen:");
    s.print(2, 0, "pvmonitor.local");
    s.print(3, 0, c.ip);
    return;
  }
  s.print(0, 0, "Einrichtung: WLAN");
  s.print(1, 0, c.apSsid);
  char b[32];
  std::snprintf(b, sizeof b, "Passwort: %s", c.apPass);
  s.print(2, 0, b);
  std::snprintf(b, sizeof b, "dann %s", c.apIp);
  s.print(3, 0, b);
}

void renderHold(const UiContext& c, LcdScreen& s) {
  s.print(0, 0, "Jetzt loslassen:");
  s.print(1, 0, " Einrichtung öffnen");
  s.print(2, 0, "Weiter halten:");
  char b[32];
  int left = 15 - c.holdSeconds;
  if (left < 0) left = 0;
  std::snprintf(b, sizeof b, " Werkseinst. in %2d", left);
  s.print(3, 0, b);
}

}  // namespace

void renderPage(PageId id, const UiContext& c, LcdScreen& s) {
  s.clear();
  switch (id) {
    case PageId::Main:
    case PageId::Today:
    case PageId::Big:
    case PageId::Tip:
      if (id == PageId::Main) renderMain(c, s);
      else if (id == PageId::Today) renderToday(c, s);
      else if (id == PageId::Big) renderBig(c, s);
      else renderTip(c, s);
      // Simulation: alle 10 s eine Sekunde lang deutlich sagen, dass die Werte nicht echt sind
      if (c.simBanner) {
        s.clearRow(0);
        s.field(0, 0, 20, "** SIMULATION **", Align::Center);
      }
      break;
    case PageId::Info: renderInfo(c, s); break;
    case PageId::Message: renderMessage(c, s); break;
    case PageId::Setup: renderSetup(c, s); break;
    case PageId::HoldCountdown: renderHold(c, s); break;
    case PageId::FactoryReset:
      s.field(0, 0, 20, "Werkseinstellungen", Align::Center);
      s.field(1, 0, 20, "werden geladen.", Align::Center);
      s.field(2, 0, 20, "Bitte warten ...", Align::Center);
      break;
    case PageId::Boot:
      s.field(0, 0, 20, "PV Monitor", Align::Center);
      s.field(1, 0, 20, c.version, Align::Center);
      s.field(2, 0, 20, "startet ...", Align::Center);
      break;
    case PageId::SafeMode:
      s.field(0, 0, 20, "Abgesicherter Modus", Align::Center);
      s.field(1, 0, 20, "Webseite öffnen:", Align::Center);
      s.field(2, 0, 20, c.ip[0] ? c.ip : c.apIp, Align::Center);
      s.field(3, 0, 16, "3x abgestürzt", Align::Left);
      s.field(3, 17, 3, "E10", Align::Right);
      break;
    default: break;
  }
}

// --- Seitenfolge -------------------------------------------------------------
int normalizePageOrder(uint8_t* order, int n) {
  uint8_t out[kPageSlots];
  int m = 0;
  for (int i = 0; i < n && m < kPageSlots; ++i) {
    uint8_t c = order[i];
    if (!slotValid(c)) continue;
    bool dup = false;
    for (int j = 0; j < m; ++j) dup = dup || out[j] == c;
    if (!dup) out[m++] = c;
  }
  if (m == 0) out[m++] = 0;
  if (out[0] == kSlotTip) {  // Tipp erscheint nur bei Überschuss: nie Startseite
    if (m == 1) {
      out[1] = kSlotTip;
      out[0] = 0;
      m = 2;
    } else {
      out[0] = out[1];
      out[1] = kSlotTip;
    }
  }
  for (int i = 0; i < m; ++i) order[i] = out[i];
  return m;
}

void PageRotator::configure(const uint8_t* order, int n, uint16_t rotS) {
  uint8_t tmp[kPageSlots];
  if (n > kPageSlots) n = kPageSlots;
  if (n < 0) n = 0;
  for (int i = 0; i < n; ++i) tmp[i] = order[i];
  n_ = normalizePageOrder(tmp, n);
  for (int i = 0; i < n_; ++i) order_[i] = tmp[i];
  rotS_ = rotS;
  if (!configured_ || (indexOf(cur_) < 0 && !preview_)) cur_ = order_[0];  // beim Start: Startseite
  configured_ = true;
}

int PageRotator::indexOf(uint8_t c) const {
  for (int i = 0; i < n_; ++i)
    if (order_[i] == c) return i;
  return -1;
}

bool PageRotator::usable(uint8_t c, bool tipActive) const {
  if (indexOf(c) < 0) return false;
  if (c == kSlotTip && !tipActive) return false;
  if (c != order_[0] && c < 32 && (idle_ & (1u << c))) return false;  // Startseite nie überspringen
  return true;
}

void PageRotator::go(int dir, bool tipActive, bool all) {
  // Katalog: erst die Folge, bei „all“ danach alle übrigen Seiten (Vorschau)
  uint8_t cat[kPageSlots];
  int m = 0;
  for (int i = 0; i < n_; ++i) cat[m++] = order_[i];
  if (all) {
    for (int c = 0; c < kSlotBig0 + kBigFields && m < kPageSlots; ++c)
      if (slotValid(static_cast<uint8_t>(c)) && indexOf(static_cast<uint8_t>(c)) < 0) cat[m++] = static_cast<uint8_t>(c);
  }
  int at = -1;
  for (int i = 0; i < m; ++i)
    if (cat[i] == cur_) at = i;
  if (at < 0) at = 0;
  for (int k = 1; k <= m; ++k) {
    int i = ((at + (dir < 0 ? -k : k)) % m + m) % m;
    uint8_t c = cat[i];
    bool inOrder = indexOf(c) >= 0;
    bool ok = inOrder ? usable(c, tipActive) : (c != kSlotTip || tipActive);
    if (ok) {
      preview_ = !inOrder;
      cur_ = c;
      break;
    }
  }
  t_ = 0;
  manualT_ = 0;
  manualHoldS_ = 1;
}

void PageRotator::step(int dir, bool tipActive, bool all) { go(dir, tipActive, all); }

void PageRotator::next(bool tipActive) { go(+1, tipActive, false); }

void PageRotator::resume() {
  if (!manualHoldS_) return;
  manualHoldS_ = 0;
  if (preview_ || rotS_ == 0) cur_ = order_[0];
  preview_ = false;
  t_ = 0;
}

int PageRotator::holdLeftS() const {
  if (!manualHoldS_) return -1;
  if (tm_.manualReturnS == 0) return -2;
  float left = tm_.manualReturnS - manualT_;
  return left > 0 ? static_cast<int>(left + 0.5f) : 0;
}

PageId PageRotator::tick(float dtS, bool tipActive, ErrorCode msg) {
  t_ += dtS;
  if (!usable(cur_, tipActive) && !(preview_ && manualHoldS_)) {
    cur_ = order_[0];
    preview_ = false;
  }
  if (manualHoldS_) {
    manualT_ += dtS;
    // nach dem letzten Blättern: Automatik wieder aufnehmen (0 = angehalten, bis resume())
    if (tm_.manualReturnS > 0 && manualT_ > tm_.manualReturnS) resume();
  } else if (rotS_ > 0 && t_ >= rotS_) {
    next(tipActive);
    manualHoldS_ = 0;
  } else if (rotS_ == 0 && usable(kSlotTip, tipActive) && t_ >= tm_.tipAltS) {
    // Ohne Durchblättern erscheint der Tipp trotzdem von selbst: im Wechsel mit der Startseite
    cur_ = cur_ == kSlotTip ? order_[0] : kSlotTip;
    t_ = 0;
  }
  if (msg != E_NONE) {
    msgT_ += dtS;
    float on = tm_.msgOnS ? tm_.msgOnS : 1;
    if (msgT_ >= on + tm_.msgOffS) msgT_ = 0;
    if (msgT_ < on) return PageId::Message;  // Meldung, dann Werte (msgOffS = 0: nur Meldung)
  } else {
    msgT_ = 0;
  }
  return slotPage(cur_);
}

}  // namespace pv
