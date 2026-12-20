#include "datalog_store.h"

#include <LittleFS.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

#include "app_state.h"
#include "logger.h"

namespace dlog {

namespace {
bool g_ok = false;
char g_status[64] = "nicht gestartet";
SemaphoreHandle_t g_mtx = nullptr;
pv::WriteBudget g_budget(12);  // normal höchstens ca. 4 pro Stunde (Kurve alle 30 min, 1 Tag pro Tag)

struct Lock {
  Lock() { if (g_mtx) xSemaphoreTakeRecursive(g_mtx, portMAX_DELAY); }
  ~Lock() { if (g_mtx) xSemaphoreGiveRecursive(g_mtx); }
};

#pragma pack(push, 1)
struct FileHead {
  char magic[3];
  uint8_t version;
  uint16_t recSize;
  uint16_t reserved;
};
#pragma pack(pop)

constexpr size_t kMaxCurves = 60;      // höchstens so viele Tageskurven
constexpr float kCurveFill = 0.70f;    // ab dieser Belegung älteste Kurven löschen
constexpr size_t kMinCurves = 7;
constexpr float kYearFill = 0.85f;     // ab dieser Belegung ältestes Jahr der Tageswerte löschen (Monate bleiben)

bool writeOk() {
  if (g_budget.allow(nowMs())) return true;
  static uint32_t warned = 0;
  if (warned++ % 100 == 0) LOGW("dlog", "Schreibbremse: zu viele Schreibvorgänge, übersprungen");
  return false;
}

void dayPath(uint16_t year, char* out, size_t cap) { snprintf(out, cap, "/d/%04u.bin", year); }
void curvePath(uint32_t date, char* out, size_t cap) { snprintf(out, cap, "/c/%08lu.bin", static_cast<unsigned long>(date)); }

// Öffnet eine Datensatz-Datei zum Anhängen; legt den Kopf an, wenn neu. false bei fremdem Format.
bool openRecords(const char* path, const char* magic, uint16_t recSize, File& f) {
  bool exists = LittleFS.exists(path);
  if (exists) {
    File r = LittleFS.open(path, "r");
    FileHead h{};
    bool good = r && r.read(reinterpret_cast<uint8_t*>(&h), sizeof h) == sizeof h && memcmp(h.magic, magic, 3) == 0 &&
                h.recSize == recSize;
    if (r) r.close();
    if (!good) {
      LOGW("dlog", "%s: unbekanntes Format, wird nicht verändert", path);
      return false;
    }
  }
  f = LittleFS.open(path, "a");
  if (!f) return false;
  if (!exists) {
    FileHead h{};
    memcpy(h.magic, magic, 3);
    h.version = 1;
    h.recSize = recSize;
    if (f.write(reinterpret_cast<uint8_t*>(&h), sizeof h) != sizeof h) {
      f.close();
      return false;
    }
  }
  return true;
}

template <typename T>
void readRecords(const char* path, const char* magic, const std::function<void(const T&)>& cb) {
  File f = LittleFS.open(path, "r");
  if (!f) return;
  FileHead h{};
  if (f.read(reinterpret_cast<uint8_t*>(&h), sizeof h) != sizeof h || memcmp(h.magic, magic, 3) != 0 ||
      h.recSize != sizeof(T)) {
    f.close();
    return;
  }
  T rec;
  while (f.read(reinterpret_cast<uint8_t*>(&rec), sizeof rec) == sizeof rec) cb(rec);
  f.close();
}

bool lastRecord(const char* path, const char* magic, size_t recSize, void* out) {
  File f = LittleFS.open(path, "r");
  if (!f) return false;
  size_t n = f.size();
  bool ok = n >= sizeof(FileHead) + recSize && (n - sizeof(FileHead)) % recSize == 0 && f.seek(n - recSize) &&
            f.read(static_cast<uint8_t*>(out), recSize) == recSize;
  f.close();
  return ok;
}

void listDir(const char* dir, std::vector<uint32_t>& out) {
  File d = LittleFS.open(dir);
  if (!d || !d.isDirectory()) return;
  for (File e = d.openNextFile(); e; e = d.openNextFile()) {
    const char* nm = e.name();
    const char* base = strrchr(nm, '/');
    base = base ? base + 1 : nm;
    unsigned long v = strtoul(base, nullptr, 10);
    if (v) out.push_back(static_cast<uint32_t>(v));
    e.close();
  }
  d.close();
  std::sort(out.begin(), out.end());
}

float fill() { return LittleFS.totalBytes() ? static_cast<float>(LittleFS.usedBytes()) / LittleFS.totalBytes() : 0; }

void housekeeping() {
  std::vector<uint32_t> c;
  listDir("/c", c);
  size_t i = 0;
  while (c.size() - i > kMinCurves && (c.size() - i > kMaxCurves || fill() > kCurveFill)) {
    char p[24];
    curvePath(c[i++], p, sizeof p);
    LittleFS.remove(p);
  }
  if (fill() > kYearFill) {
    std::vector<uint32_t> y;
    listDir("/d", y);
    if (y.size() > 1) {
      char p[24];
      dayPath(static_cast<uint16_t>(y.front()), p, sizeof p);
      LittleFS.remove(p);
      LOGW("dlog", "Speicher fast voll: Tageswerte %u gelöscht (Monatssummen bleiben)", static_cast<unsigned>(y.front()));
    }
  }
}

// Monatssumme aus den Tageswerten bilden und anhängen (falls noch nicht vorhanden)
void closeMonth(uint32_t yyyymm) {
  pv::PeriodTotals last;
  if (lastRecord("/m.bin", "PVM", sizeof last, &last) && last.key >= yyyymm) return;
  pv::PeriodTotals m;
  m.key = yyyymm;
  char p[24];
  dayPath(static_cast<uint16_t>(yyyymm / 100), p, sizeof p);
  readRecords<pv::DayTotals>(p, "PVD", [&](const pv::DayTotals& d) {
    if (d.date / 100 == yyyymm) pv::addDay(m, d);
  });
  if (!m.days || !writeOk()) return;
  File f;
  if (!openRecords("/m.bin", "PVM", sizeof m, f)) return;
  f.write(reinterpret_cast<uint8_t*>(&m), sizeof m);
  f.close();
  LOGI("dlog", "Monat %lu abgeschlossen (%u Tage)", static_cast<unsigned long>(yyyymm), m.days);
}
}  // namespace

bool begin() {
  if (!g_mtx) g_mtx = xSemaphoreCreateRecursiveMutex();
  Lock l;
  // Partition "log" fehlt bei alter Partitionstabelle -> Archiv aus, Gerät läuft normal
  if (!LittleFS.begin(true, "/lfs", 4, "log")) {
    g_ok = false;
    snprintf(g_status, sizeof g_status, "aus – Datenbereich fehlt (einmal per USB flashen)");
    LOGW("dlog", "Datenarchiv nicht verfügbar (Partition 'log' fehlt?)");
    return false;
  }
  LittleFS.mkdir("/d");
  LittleFS.mkdir("/c");
  g_ok = true;
  snprintf(g_status, sizeof g_status, "bereit");
  LOGI("dlog", "Datenarchiv: %u von %u KB belegt", static_cast<unsigned>(LittleFS.usedBytes() / 1024),
       static_cast<unsigned>(LittleFS.totalBytes() / 1024));
  return true;
}

bool available() { return g_ok; }
const char* statusText() { return g_status; }

bool appendCurve(uint32_t date, const pv::CurveSample* s, int upToSlot) {
  if (!g_ok || !date || upToSlot < 0) return false;
  if (upToSlot >= pv::kCurveSlots) upToSlot = pv::kCurveSlots - 1;
  Lock l;
  char p[24];
  curvePath(date, p, sizeof p);
  size_t have = 0;
  bool isNew = !LittleFS.exists(p);
  if (!isNew) {
    File r = LittleFS.open(p, "r");
    if (r) {
      have = r.size() / sizeof(pv::CurveSample);
      r.close();
    }
  }
  if (static_cast<int>(have) > upToSlot) return true;  // schon gesichert
  if (!writeOk()) return false;
  File f = LittleFS.open(p, "a");
  if (!f) return false;
  size_t n = upToSlot + 1 - have;
  size_t w = f.write(reinterpret_cast<const uint8_t*>(s + have), n * sizeof(pv::CurveSample));
  f.close();
  if (isNew) housekeeping();
  return w == n * sizeof(pv::CurveSample);
}

int loadCurve(uint32_t date, pv::CurveSample* out) {
  if (!g_ok) return 0;
  Lock l;
  char p[24];
  curvePath(date, p, sizeof p);
  File f = LittleFS.open(p, "r");
  if (!f) return 0;
  size_t n = f.size() / sizeof(pv::CurveSample);
  if (n > static_cast<size_t>(pv::kCurveSlots)) n = pv::kCurveSlots;
  size_t got = f.read(reinterpret_cast<uint8_t*>(out), n * sizeof(pv::CurveSample)) / sizeof(pv::CurveSample);
  f.close();
  return static_cast<int>(got);
}

void listCurves(const std::function<void(uint32_t)>& cb) {
  if (!g_ok) return;
  Lock l;
  std::vector<uint32_t> c;
  listDir("/c", c);
  for (uint32_t d : c) cb(d);
}

bool appendDay(const pv::DayTotals& d) {
  if (!g_ok || d.date < 20000101) return false;
  Lock l;
  uint16_t year = static_cast<uint16_t>(d.date / 10000);
  char p[24];
  dayPath(year, p, sizeof p);
  pv::DayTotals last;
  bool hasLast = lastRecord(p, "PVD", sizeof last, &last);
  if (!hasLast) {  // Jahreswechsel: letzter Tag steht im Vorjahr
    char pp[24];
    dayPath(year - 1, pp, sizeof pp);
    hasLast = lastRecord(pp, "PVD", sizeof last, &last);
  }
  if (hasLast && last.date >= d.date) return true;  // schon gespeichert (z. B. nach Neustart)
  if (!writeOk()) return false;
  File f;
  if (!openRecords(p, "PVD", sizeof d, f)) return false;
  bool ok = f.write(reinterpret_cast<const uint8_t*>(&d), sizeof d) == sizeof d;
  f.close();
  if (ok && hasLast && last.date / 100 != d.date / 100) closeMonth(last.date / 100);
  housekeeping();
  return ok;
}

void readDays(uint16_t year, const std::function<void(const pv::DayTotals&)>& cb) {
  if (!g_ok) return;
  Lock l;
  char p[24];
  dayPath(year, p, sizeof p);
  readRecords<pv::DayTotals>(p, "PVD", cb);
}

void readMonths(const std::function<void(const pv::PeriodTotals&)>& cb) {
  if (!g_ok) return;
  Lock l;
  readRecords<pv::PeriodTotals>("/m.bin", "PVM", cb);
}

void listYears(const std::function<void(uint16_t)>& cb) {
  if (!g_ok) return;
  Lock l;
  std::vector<uint32_t> y;
  listDir("/d", y);
  for (uint32_t v : y) cb(static_cast<uint16_t>(v));
}

Info info() {
  Info i;
  i.writes = g_budget.total();
  i.writesDenied = g_budget.denied();
  if (!g_ok) return i;
  Lock l;
  i.totalBytes = LittleFS.totalBytes();
  i.usedBytes = LittleFS.usedBytes();
  std::vector<uint32_t> c, y;
  listDir("/c", c);
  listDir("/d", y);
  i.curves = static_cast<int>(c.size());
  i.years = static_cast<int>(y.size());
  readMonths([&](const pv::PeriodTotals&) { i.months++; });
  if (!y.empty()) {
    char p[24];
    dayPath(static_cast<uint16_t>(y.front()), p, sizeof p);
    bool first = true;
    readRecords<pv::DayTotals>(p, "PVD", [&](const pv::DayTotals& d) {
      if (first) i.oldestDay = d.date;
      first = false;
    });
  }
  return i;
}

}  // namespace dlog
