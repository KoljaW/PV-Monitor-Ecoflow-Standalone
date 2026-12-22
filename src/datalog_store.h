// Datenarchiv im eigenen Flash-Bereich (Partition "log", LittleFS).
// Fehlt die Partition (alte Partitionstabelle, noch nicht per USB neu geflasht),
// läuft das Gerät normal weiter; nur das Archiv ist dann aus.
// Dateien:
//   /d/JJJJ.bin      Tageswerte eines Jahres (Kopf + DayTotals)
//   /m.bin           Monatssummen (Kopf + PeriodTotals), dauerhaft
//   /c/JJJJMMTT.bin  Tageskurve, 288 x CurveSample (Index = 5-Minuten-Abschnitt)
// Lebensdauer-Rechnung und Regeln: docs/Datenhaltung.md
#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

#include "datalog.h"
#include "energy.h"

namespace dlog {

bool begin();                // Partition einbinden (formatiert sie beim allerersten Mal)
bool available();
const char* statusText();    // für die Diagnose

// Tageskurve: hängt die Abschnitte bis einschließlich upToSlot an (fehlende werden als "keine Daten" aufgefüllt)
bool appendCurve(uint32_t date, const pv::CurveSample* s, int upToSlot);
int loadCurve(uint32_t date, pv::CurveSample* out);  // Anzahl gelesener Abschnitte (0 = keine Datei)
void listCurves(const std::function<void(uint32_t)>& cb);  // aufsteigend

// Tageswerte (einmal pro Tag) – schließt beim Monatswechsel den Vormonat in /m.bin ab
bool appendDay(const pv::DayTotals& d);
void readDays(uint16_t year, const std::function<void(const pv::DayTotals&)>& cb);
void readMonths(const std::function<void(const pv::PeriodTotals&)>& cb);
void listYears(const std::function<void(uint16_t)>& cb);  // aufsteigend

// Archiv sichern/wiederherstellen (Datei "pv-monitor-archiv.bin").
// Format: "PVA\x01", dann je Datei: Länge Pfad (1 Byte), Pfad, Größe (4 Byte), Daten, CRC32 (4 Byte); Ende: 0.
// Beim Einspielen werden nur gültige Archivpfade angenommen, jede Datei erst nach CRC-Prüfung ersetzt.
bool exportAll(const std::function<bool(const uint8_t*, size_t)>& write);
class Importer {
 public:
  Importer();
  ~Importer();
  bool feed(const uint8_t* p, size_t n);  // false = Fehler (error())
  bool finish();                          // true = vollständig und gültig
  const char* error() const { return err_; }
  int files() const { return files_; }

 private:
  bool fail(const char* e);
  bool beginFile();
  bool endFile();
  int state_ = 0;
  uint8_t hdr_[8];
  size_t hn_ = 0;
  char path_[32] = "";
  uint8_t plen_ = 0;
  uint32_t size_ = 0, got_ = 0, crc_ = 0;
  void* file_ = nullptr;
  int files_ = 0;
  char err_[64] = "";
};

// Aufgezeichnete Daten löschen (Webinterface „Daten löschen“). Löschen braucht keine Schreibbremse:
// LittleFS gibt nur Blöcke frei. Liefert die Zahl gelöschter Dateien.
int wipeCurves();  // alle Tageskurven /c/*
// Zeitraum löschen (JJJJMMTT, einschließlich): Kurven, Tageswerte; Monatssummen werden aus dem Rest neu gebildet
int wipeRange(uint32_t from, uint32_t to);
int wipeDays();    // Tageswerte /d/* und Monatssummen /m.bin

// Ausführliches Protokoll (Fernhilfe): Datei /trace.txt, nur auf Knopfdruck und zeitlich begrenzt.
// Eigene Grenzen statt der Schreibbremse des Archivs: höchstens kTraceMax Bytes je Datei, höchstens
// kTraceDayMax Bytes je Betriebstag, und nie in die Reserve des Archivs. Löscht nie Archivdaten, um Platz
// zu schaffen. Rechnung in docs/Datenhaltung.md.
constexpr size_t kTraceMax = 128 * 1024;
constexpr size_t kTraceDayMax = 128 * 1024;
constexpr uint32_t kTraceDayWrites = 80;  // jedes Anhängen kopiert bei LittleFS den letzten Block (1 Löschung)
bool traceBegin(bool append);                  // neu (alte Datei weg) oder anhängen (nach Absturz)
// Hängt an; false = Grenze erreicht (why sagt welche)
bool traceWrite(const char* p, size_t n, const char** why);
size_t traceSize();
void traceDelete();  // Datei löschen (Knopf im Webinterface), gibt den Platz sofort frei
size_t traceReadAt(size_t off, uint8_t* buf, size_t n);  // für den Download, stückweise unter Sperre

struct Info {
  size_t totalBytes = 0, usedBytes = 0;
  int curves = 0, years = 0, months = 0;
  uint32_t oldestDay = 0;
  uint32_t writes = 0, writesDenied = 0;
};
Info info();

}  // namespace dlog
