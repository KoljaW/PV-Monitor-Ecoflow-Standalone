#include "datalog_store.h"

#include <LittleFS.h>
#include <esp_rom_crc.h>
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
pv::WriteBudget g_budget(12, 100);  // normal ca. 2 pro Stunde, ~52 pro Tag (Kurve alle 30 min, Tag, Monat)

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

// Belegungsgrenzen: Der Speicher wird nie voll. Freie Blöcke sind zugleich die Reserve für den
// Verschleißausgleich (je mehr frei, desto länger hält der Flash) – Rechnung in docs/Datenhaltung.md
constexpr size_t kMaxCurves = 60;      // höchstens so viele Tageskurven
constexpr float kCurveFill = 0.60f;    // ab dieser Belegung älteste Kurven löschen
constexpr size_t kMinCurves = 7;
constexpr float kYearFill = 0.75f;     // ab dieser Belegung ältestes Jahr der Tageswerte löschen (Monate bleiben)
constexpr size_t kReserveBytes = 24 * 1024;  // so viel bleibt immer frei; sonst wird nicht geschrieben

size_t g_traceBytes = 0;  // Größe von /trace.txt (zählt bei den Aufräumregeln nicht mit)
constexpr const char* kTracePath = "/trace.txt";

size_t freeBytes() {
  size_t t = LittleFS.totalBytes(), u = LittleFS.usedBytes();
  return t > u ? t - u : 0;
}

void housekeeping();

// Vor jedem Schreiben: Bremse und Mindest-Freiraum (Gerät läuft auch bei vollem Archiv weiter)
bool writeOk(size_t bytes = 4096) {
  // Das Archiv hat Vorrang vor dem ausführlichen Protokoll: dieses zuerst opfern
  if (freeBytes() < kReserveBytes + bytes && g_traceBytes) {
    LittleFS.remove(kTracePath);
    g_traceBytes = 0;
    LOGW("dlog", "Ausführliches Protokoll gelöscht: Platz fürs Archiv");
  }
  if (freeBytes() < kReserveBytes + bytes) housekeeping();
  if (freeBytes() < kReserveBytes + bytes) {
    static uint32_t warnedFull = 0;
    if (warnedFull++ % 50 == 0) LOGW("dlog", "Archiv voll - Schreiben übersprungen (Gerät läuft normal weiter)");
    return false;
  }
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

// Belegung ohne das (vorübergehende) ausführliche Protokoll: es darf nie Archivdaten verdrängen
float fill() {
  size_t t = LittleFS.totalBytes(), u = LittleFS.usedBytes();
  u = u > g_traceBytes ? u - g_traceBytes : 0;
  return t ? static_cast<float>(u) / t : 0;
}

void housekeeping() {
  std::vector<uint32_t> c;
  listDir("/c", c);
  size_t i = 0;
  while (c.size() - i > kMinCurves && (c.size() - i > kMaxCurves || fill() > kCurveFill)) {
    char p[24];
    curvePath(c[i++], p, sizeof p);
    LittleFS.remove(p);
  }
  // Notfalls auch unter die Mindestzahl Kurven, bevor Tageswerte gelöscht werden
  while (c.size() - i > 1 && freeBytes() < kReserveBytes + 8192) {
    char p[24];
    curvePath(c[i++], p, sizeof p);
    LittleFS.remove(p);
  }
  for (int guard = 0; guard < 3 && (fill() > kYearFill || freeBytes() < kReserveBytes); ++guard) {
    std::vector<uint32_t> y;
    listDir("/d", y);
    if (y.size() > 1) {
      char p[24];
      dayPath(static_cast<uint16_t>(y.front()), p, sizeof p);
      LittleFS.remove(p);
      LOGW("dlog", "Speicher fast voll: Tageswerte %u gelöscht (Monatssummen bleiben)", static_cast<unsigned>(y.front()));
    } else {
      break;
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
  if (!m.days || !writeOk(sizeof m)) return;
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
  // Reste eines beim Schreiben unterbrochenen Vorgangs (Stromausfall)
  for (const char* p : {"/x.tmp", "/r.tmp"})
    if (LittleFS.exists(p)) LittleFS.remove(p);
  LittleFS.mkdir("/d");
  LittleFS.mkdir("/c");
  {
    File t = LittleFS.open(kTracePath, "r");
    g_traceBytes = t ? t.size() : 0;
  }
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
  if (!writeOk((upToSlot + 1 - have) * sizeof(pv::CurveSample))) return false;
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
  if (!writeOk(sizeof d)) return false;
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

namespace {
int wipeDir(const char* dir, void (*path)(uint32_t, char*, size_t)) {
  std::vector<uint32_t> v;
  listDir(dir, v);
  int n = 0;
  for (uint32_t x : v) {
    char p[24];
    path(x, p, sizeof p);
    if (LittleFS.remove(p)) ++n;
  }
  return n;
}
}  // namespace

namespace {
size_t g_traceDay = 0;     // heute (je 24 h Laufzeit) geschriebene Bytes
uint32_t g_traceDayWrites = 0;
uint64_t g_traceDayStart = 0;
}  // namespace

bool traceBegin(bool append) {
  if (!g_ok) return false;
  Lock l;
  if (!append && LittleFS.exists(kTracePath)) LittleFS.remove(kTracePath);
  if (!append) g_traceBytes = 0;
  return true;
}

bool traceWrite(const char* p, size_t n, const char** why) {
  *why = nullptr;
  if (!g_ok) {
    *why = "Datenbereich fehlt";
    return false;
  }
  if (!n) return true;
  uint64_t now = nowMs();
  if (now - g_traceDayStart > 24ULL * 3600 * 1000) {
    g_traceDayStart = now;
    g_traceDay = 0;
    g_traceDayWrites = 0;
  }
  Lock l;
  // Größe über eine Lese-Öffnung: size() einer im Anhängemodus geöffneten Datei lieferte am Gerät Unsinn
  // (z. B. 762471795 B, 0.9.14) und beendete die Aufzeichnung sofort mit „Dateigrenze“
  size_t have = 0;
  {
    File r = LittleFS.open(kTracePath, "r");
    if (r) {
      have = r.size();
      r.close();
    }
  }
  File f = LittleFS.open(kTracePath, "a");
  if (!f) {
    *why = "Datei nicht anlegbar";
    return false;
  }
  static char msg[72];  // nur die Aufgabe log schreibt hier
  if (have + n > kTraceMax) {
    // mit Zahlen: so ist erkennbar, ob die Datei wirklich voll war
    snprintf(msg, sizeof msg, "Dateigrenze 128 KB erreicht (Datei %u B, dazu %u B)", static_cast<unsigned>(have),
             static_cast<unsigned>(n));
    *why = msg;
  }
  else if (g_traceDay + n > kTraceDayMax || g_traceDayWrites >= kTraceDayWrites)
    *why = "Tagesgrenze erreicht (Flash schonen), morgen wieder";
  else if (freeBytes() < kReserveBytes + n + 16 * 1024) *why = "Datenbereich fast voll";
  if (*why) {
    f.close();
    return false;
  }
  size_t w = f.write(reinterpret_cast<const uint8_t*>(p), n);
  f.close();
  g_traceBytes = have + w;
  g_traceDay += w;
  g_traceDayWrites++;
  if (w != n) {
    *why = "Schreibfehler";
    return false;
  }
  return true;
}

void traceDelete() {
  if (!g_ok) return;
  Lock l;
  if (LittleFS.exists(kTracePath)) LittleFS.remove(kTracePath);
  g_traceBytes = 0;
}

// Gemerkte Größe: wird beim Start und bei jedem Schreiben gesetzt. Bis 0.9.21 wurde die Datei dafür geöffnet, während
// der Aufzeichnung jede Sekunde (unnötige Speicher- und Flash-Zugriffe).
size_t traceSize() { return g_ok ? g_traceBytes : 0; }

size_t traceReadAt(size_t off, uint8_t* buf, size_t n) {
  if (!g_ok) return 0;
  Lock l;
  File f = LittleFS.open(kTracePath, "r");
  if (!f) return 0;
  size_t got = 0;
  if (f.seek(off)) got = f.read(buf, n);
  f.close();
  return got;
}

int wipeCurves() {
  if (!g_ok) return 0;
  Lock l;
  int n = wipeDir("/c", curvePath);
  LOGI("dlog", "Daten löschen: %d Tageskurven gelöscht", n);
  return n;
}

int wipeDays() {
  if (!g_ok) return 0;
  Lock l;
  int n = wipeDir("/d", [](uint32_t y, char* o, size_t c) { dayPath(static_cast<uint16_t>(y), o, c); });
  if (LittleFS.exists("/m.bin") && LittleFS.remove("/m.bin")) ++n;
  LOGI("dlog", "Daten löschen: Tageswerte und Monatssummen gelöscht (%d Dateien)", n);
  return n;
}

namespace {
constexpr const char* kTmp = "/x.tmp";

uint32_t lastDayOf(uint32_t yyyymm) {
  uint32_t y = yyyymm / 100, m = yyyymm % 100;
  if (m == 2) return y % 4 == 0 && (y % 100 != 0 || y % 400 == 0) ? 29 : 28;
  return m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31;
}

// Neue Fassung einer Datei fertigstellen: in einem Schritt ersetzen (LittleFS benennt auch bei Stromausfall ganz oder gar
// nicht um). ok = false: alte Datei bleibt, wie sie war.
bool commitTmp(const char* path, bool ok) {
  if (ok && LittleFS.rename(kTmp, path)) return true;
  LittleFS.remove(kTmp);
  return false;
}

File openTmp(const char* magic, uint16_t recSize) {
  File f = LittleFS.open(kTmp, "w");
  FileHead h{};
  memcpy(h.magic, magic, 3);
  h.version = 1;
  h.recSize = recSize;
  if (f && f.write(reinterpret_cast<uint8_t*>(&h), sizeof h) != sizeof h) f.close();
  return f;
}

// Tage from..to aus einer Jahresdatei entfernen, Datensatz für Datensatz (ein Jahr im Arbeitsspeicher wären 16 KB und mehr)
int dropDays(const char* path, uint32_t from, uint32_t to) {
  int gone = 0, kept = 0;
  readRecords<pv::DayTotals>(path, "PVD", [&](const pv::DayTotals& d) { d.date < from || d.date > to ? ++kept : ++gone; });
  if (!gone) return 0;
  if (!kept) return LittleFS.remove(path) ? gone : 0;
  File f = openTmp("PVD", sizeof(pv::DayTotals));
  bool ok = static_cast<bool>(f);
  readRecords<pv::DayTotals>(path, "PVD", [&](const pv::DayTotals& d) {
    if (ok && (d.date < from || d.date > to)) ok = f.write(reinterpret_cast<const uint8_t*>(&d), sizeof d) == sizeof d;
  });
  if (f) f.close();
  return commitTmp(path, ok) ? gone : 0;
}
}  // namespace

int wipeRange(uint32_t from, uint32_t to) {
  if (!g_ok || !from || from > to) return 0;
  Lock l;
  int n = 0;
  std::vector<uint32_t> c, y;
  listDir("/c", c);
  for (uint32_t x : c) {
    if (x < from || x > to) continue;
    char p[24];
    curvePath(x, p, sizeof p);
    if (LittleFS.remove(p)) ++n;
  }
  listDir("/d", y);
  for (uint32_t x : y) {
    if (x < from / 10000 || x > to / 10000) continue;
    char p[24];
    dayPath(static_cast<uint16_t>(x), p, sizeof p);
    n += dropDays(p, from, to);
  }
  // Monatssummen: betroffene aus den verbliebenen Tagen neu bilden; ohne Tage entfällt der Monat. Gibt es zu dem Jahr keine
  // Tageswerte mehr (nach Jahren aufgeräumt), bleibt die Summe stehen, außer der ganze Monat wird gelöscht.
  std::vector<pv::PeriodTotals> months;
  bool changed = false;
  readRecords<pv::PeriodTotals>("/m.bin", "PVM", [&](const pv::PeriodTotals& m) { months.push_back(m); });
  for (size_t i = 0; i < months.size();) {
    uint32_t first = months[i].key * 100 + 1, last = months[i].key * 100 + lastDayOf(months[i].key);
    if (last < from || first > to) {
      ++i;
      continue;
    }
    pv::PeriodTotals m;
    m.key = months[i].key;
    char p[24];
    dayPath(static_cast<uint16_t>(m.key / 100), p, sizeof p);
    bool haveYear = std::find(y.begin(), y.end(), m.key / 100) != y.end();
    readRecords<pv::DayTotals>(p, "PVD", [&](const pv::DayTotals& d) {
      if (d.date / 100 == m.key) pv::addDay(m, d);
    });
    if (m.days) months[i++] = m;
    else if (haveYear || (from <= first && to >= last)) months.erase(months.begin() + i);
    else {
      ++i;
      continue;
    }
    changed = true;
  }
  if (changed && months.empty()) LittleFS.remove("/m.bin");
  else if (changed) {
    File f = openTmp("PVM", sizeof(pv::PeriodTotals));
    size_t len = months.size() * sizeof(pv::PeriodTotals);
    bool ok = f && f.write(reinterpret_cast<const uint8_t*>(months.data()), len) == len;
    if (f) f.close();
    commitTmp("/m.bin", ok);
  }
  LOGI("dlog", "Daten löschen: %lu bis %lu, %d Einträge", static_cast<unsigned long>(from), static_cast<unsigned long>(to), n);
  return n;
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

// ------------------------------------------------------------ Archiv sichern
namespace {
// Nur diese Pfade gehören zum Archiv (verhindert fremde Dateien und Pfadtricks)
bool validPath(const char* p, uint32_t* maxSize) {
  size_t n = strlen(p);
  auto digits = [&](size_t from, size_t cnt) {
    for (size_t k = from; k < from + cnt; ++k)
      if (p[k] < '0' || p[k] > '9') return false;
    return true;
  };
  if (strcmp(p, "/m.bin") == 0) {
    *maxSize = 64 * 1024;
    return true;
  }
  if (n == 11 && strncmp(p, "/d/", 3) == 0 && digits(3, 4) && strcmp(p + 7, ".bin") == 0) {
    *maxSize = 32 * 1024;
    return true;
  }
  if (n == 15 && strncmp(p, "/c/", 3) == 0 && digits(3, 8) && strcmp(p + 11, ".bin") == 0) {
    *maxSize = pv::kCurveSlots * sizeof(pv::CurveSample);
    return true;
  }
  return false;
}
}  // namespace

bool exportAll(const std::function<bool(const uint8_t*, size_t)>& write) {
  if (!g_ok) return false;
  Lock l;
  if (!write(reinterpret_cast<const uint8_t*>("PVA\x01"), 4)) return false;
  std::vector<std::string> paths;
  paths.push_back("/m.bin");
  for (const char* dir : {"/d", "/c"}) {
    std::vector<uint32_t> v;
    listDir(dir, v);
    for (uint32_t x : v) {
      char p[24];
      if (dir[1] == 'd') dayPath(static_cast<uint16_t>(x), p, sizeof p);
      else curvePath(x, p, sizeof p);
      paths.push_back(p);
    }
  }
  uint8_t buf[512];
  for (const auto& path : paths) {
    File f = LittleFS.open(path.c_str(), "r");
    if (!f) continue;
    uint32_t size = f.size();
    uint8_t plen = static_cast<uint8_t>(path.size());
    if (!write(&plen, 1) || !write(reinterpret_cast<const uint8_t*>(path.data()), plen) ||
        !write(reinterpret_cast<const uint8_t*>(&size), 4)) {
      f.close();
      return false;
    }
    uint32_t crc = 0, left = size;
    while (left) {
      size_t n = f.read(buf, left < sizeof buf ? left : sizeof buf);
      if (!n) break;
      crc = esp_rom_crc32_le(crc, buf, n);
      if (!write(buf, n)) {
        f.close();
        return false;
      }
      left -= n;
    }
    f.close();
    if (left) return false;
    if (!write(reinterpret_cast<const uint8_t*>(&crc), 4)) return false;
  }
  uint8_t end = 0;
  return write(&end, 1);
}

Importer::Importer() {
  if (g_mtx) xSemaphoreTakeRecursive(g_mtx, portMAX_DELAY);
}
Importer::~Importer() {
  if (file_) {
    static_cast<File*>(file_)->close();
    delete static_cast<File*>(file_);
    LittleFS.remove("/r.tmp");
  }
  if (g_mtx) xSemaphoreGiveRecursive(g_mtx);
}

bool Importer::fail(const char* e) {
  if (!err_[0]) snprintf(err_, sizeof err_, "%s", e);
  state_ = 99;
  return false;
}

bool Importer::beginFile() {
  uint32_t maxSize = 0;
  if (!validPath(path_, &maxSize)) return fail("Datei enthält unbekannte Pfade");
  if (size_ > maxSize) return fail("Datei zu groß");
  if (freeBytes() < size_ + kReserveBytes) housekeeping();
  if (freeBytes() < size_ + kReserveBytes) return fail("Nicht genug Platz im Archiv");
  File* f = new File(LittleFS.open("/r.tmp", "w"));
  if (!*f) {
    delete f;
    return fail("Schreiben nicht möglich");
  }
  file_ = f;
  got_ = 0;
  crc_ = 0;
  return true;
}

bool Importer::endFile() {
  File* f = static_cast<File*>(file_);
  f->close();
  delete f;
  file_ = nullptr;
  uint32_t want;
  memcpy(&want, hdr_, 4);
  if (want != crc_) {
    LittleFS.remove("/r.tmp");
    return fail("Prüfsumme falsch – Datei beschädigt");
  }
  // Heutige Kurve nicht überschreiben (läuft gerade im Arbeitsspeicher weiter)
  uint32_t today;
  {
    StateLock l;
    today = g.curveDate;
  }
  char tp[24];
  curvePath(today, tp, sizeof tp);
  if (today && strcmp(path_, tp) == 0) {
    LittleFS.remove("/r.tmp");
    return true;
  }
  LittleFS.remove(path_);
  if (!LittleFS.rename("/r.tmp", path_)) return fail("Umbenennen fehlgeschlagen");
  ++files_;
  return true;
}

bool Importer::feed(const uint8_t* p, size_t n) {
  if (!g_ok) return fail("Archiv nicht verfügbar");
  while (n) {
    switch (state_) {
      case 0:  // Kopf
        hdr_[hn_++] = *p++;
        --n;
        if (hn_ == 4) {
          if (memcmp(hdr_, "PVA\x01", 4) != 0) return fail("Das ist keine Archivsicherung des PV Monitors");
          state_ = 1;
          hn_ = 0;
        }
        break;
      case 1:  // Pfadlänge
        plen_ = *p++;
        --n;
        if (plen_ == 0) {
          state_ = 10;  // Ende
        } else if (plen_ >= sizeof path_) {
          return fail("Ungültiger Pfad");
        } else {
          hn_ = 0;
          state_ = 2;
        }
        break;
      case 2:  // Pfad
        path_[hn_++] = static_cast<char>(*p++);
        --n;
        if (hn_ == plen_) {
          path_[hn_] = 0;
          hn_ = 0;
          state_ = 3;
        }
        break;
      case 3:  // Größe
        hdr_[hn_++] = *p++;
        --n;
        if (hn_ == 4) {
          memcpy(&size_, hdr_, 4);
          hn_ = 0;
          if (!beginFile()) return false;
          state_ = size_ ? 4 : 5;
        }
        break;
      case 4: {  // Daten
        size_t k = size_ - got_ < n ? size_ - got_ : n;
        if (static_cast<File*>(file_)->write(p, k) != k) return fail("Schreiben fehlgeschlagen");
        crc_ = esp_rom_crc32_le(crc_, p, k);
        got_ += k;
        p += k;
        n -= k;
        if (got_ == size_) state_ = 5;
        break;
      }
      case 5:  // CRC
        hdr_[hn_++] = *p++;
        --n;
        if (hn_ == 4) {
          hn_ = 0;
          if (!endFile()) return false;
          state_ = 1;
        }
        break;
      case 10:
        return fail("Daten nach dem Ende");
      default:
        return false;
    }
  }
  return true;
}

bool Importer::finish() {
  if (state_ != 10) return fail(err_[0] ? err_ : "Datei unvollständig");
  housekeeping();
  LOGI("dlog", "Archiv wiederhergestellt: %d Dateien", files_);
  return true;
}

}  // namespace dlog
