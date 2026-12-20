#include "logger.h"

#include <cstdarg>
#include <cstring>

#include "app_state.h"

namespace {
constexpr int kLines = 120;
constexpr int kLineLen = 112;
constexpr int kMaxSecrets = 12;  // 8 aus der Konfiguration + 4 zur Laufzeit (rollierend)
constexpr int kCfgSecrets = 8;
char ring[kLines][kLineLen];
int head = 0;
uint32_t total = 0;
SemaphoreHandle_t logMtx = nullptr;
char secrets[kMaxSecrets][100];
int secretCount = 0;  // belegte Konfig-Plätze
int rtNext = 0;       // nächster Laufzeit-Platz

void redact(char* s) {
  for (int i = 0; i < kMaxSecrets; ++i) {
    size_t n = strnlen(secrets[i], sizeof secrets[0]);
    if (n < 4) continue;  // zu kurz: würde normale Wörter treffen
    char* p;
    while ((p = strstr(s, secrets[i])) != nullptr) {
      memset(p, '*', n);
    }
  }
}
}  // namespace

void logInit() {
  if (!logMtx) logMtx = xSemaphoreCreateMutex();
}

void logSetSecrets(const char* const* list, size_t n) {
  if (!logMtx) return;
  xSemaphoreTake(logMtx, portMAX_DELAY);
  for (int i = 0; i < kCfgSecrets; ++i) memset(secrets[i], 0, sizeof secrets[0]);
  secretCount = 0;
  for (size_t i = 0; i < n && secretCount < kCfgSecrets; ++i) {
    if (list[i] && strlen(list[i]) >= 4) {
      strncpy(secrets[secretCount], list[i], sizeof secrets[0] - 1);
      secretCount++;
    }
  }
  xSemaphoreGive(logMtx);
}

void logAddSecret(const char* s) {
  if (!logMtx || !s || strlen(s) < 4) return;
  xSemaphoreTake(logMtx, portMAX_DELAY);
  int idx = kCfgSecrets + (rtNext++ % (kMaxSecrets - kCfgSecrets));
  memset(secrets[idx], 0, sizeof secrets[0]);
  strncpy(secrets[idx], s, sizeof secrets[0] - 1);
  xSemaphoreGive(logMtx);
}

void logf(LogLevel lvl, const char* tag, const char* fmt, ...) {
  if (!logMtx) return;
  char msg[kLineLen];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(msg, sizeof msg, fmt, ap);
  va_end(ap);
  static const char kL[] = {'D', 'I', 'W', 'E'};
  char line[kLineLen];
  uint64_t up = nowMs() / 1000;
  time_t t = wallClock();
  if (t) {
    struct tm tmv;
    localtime_r(&t, &tmv);
    snprintf(line, sizeof line, "%02d.%02d. %02d:%02d:%02d %c %-6s %s", tmv.tm_mday, tmv.tm_mon + 1, tmv.tm_hour,
             tmv.tm_min, tmv.tm_sec, kL[static_cast<int>(lvl)], tag, msg);
  } else {
    snprintf(line, sizeof line, "+%llus %c %-6s %s", static_cast<unsigned long long>(up), kL[static_cast<int>(lvl)], tag,
             msg);
  }
  xSemaphoreTake(logMtx, portMAX_DELAY);
  redact(line);
  if (lvl >= LogLevel::Info) {
    memcpy(ring[head], line, kLineLen);
    head = (head + 1) % kLines;
    total++;
  }
  xSemaphoreGive(logMtx);
  Serial.println(line);
}

void logDump(void (*out)(const char*, void*), void* ctx) {
  if (!logMtx) return;
  // Zeile für Zeile unter Sperre kopieren, Ausgabe ohne Sperre (Netzwerk kann langsam sein).
  // Früher eine Kopie des ganzen Rings (13 KB fest belegt) – der Speicher fehlte dem TLS-Aufbau.
  uint32_t first, last;
  xSemaphoreTake(logMtx, portMAX_DELAY);
  last = total;
  first = total > static_cast<uint32_t>(kLines) ? total - kLines : 0;
  xSemaphoreGive(logMtx);
  char line[kLineLen];
  for (uint32_t i = first; i < last; ++i) {
    bool ok;
    xSemaphoreTake(logMtx, portMAX_DELAY);
    ok = total - i <= static_cast<uint32_t>(kLines);  // inzwischen überschrieben?
    // Zeile i liegt bei (head - (total - i)) im Ring
    if (ok) memcpy(line, ring[(head + kLines - (total - i) % kLines) % kLines], kLineLen);
    xSemaphoreGive(logMtx);
    if (ok) out(line, ctx);
  }
}

uint32_t logCount() { return total; }
