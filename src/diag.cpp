#include "diag.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <esp_attr.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mbedtls/bignum.h>
#include <mbedtls/pk.h>
#include <mbedtls/ssl.h>
#include <mbedtls/x509.h>
#include <stdio.h>
#include <string.h>

namespace diag {
namespace {

constexpr uint32_t kMagic = 0x44494147;  // "DIAG"
constexpr size_t kWhat = 28;

struct Crumbs {
  uint32_t magic;
  char what[kSlots][kWhat];
  uint32_t since[kSlots];  // Laufzeit in s, seit wann
  uint32_t uptimeS;        // letzte Stichprobe
  uint32_t freeHeap, minFree, maxBlock, minBlock;
  uint16_t stackFree[8];  // freier Stapel je Aufgabe (Reihenfolge kTasks), 0xFFFF = unbekannt
};
RTC_NOINIT_ATTR Crumbs rtc;

const char* const kSlotName[kSlots] = {"Anzeige", "WLAN", "EcoFlow", "Shelly", "Web", "Archiv"};
char g_report[360] = "";

// TLS braucht je Verbindung zwei Puffer von je gut 16 KB (Ein- und Ausgang, CONFIG_MBEDTLS_SSL_*_CONTENT_LEN)
// und für den Handshake weitere 10–15 KB. Darunter scheitert der Aufbau sicher.
constexpr uint32_t kTlsMinBlock = 17 * 1024;
constexpr uint32_t kTlsMinFree = 40 * 1024;

struct TaskDef {
  const char* name;
  int size;
};
// Stapelgrößen wie bei xTaskCreate (main.cpp, net.cpp, ecoflow_task.cpp, shelly_client.cpp, web.cpp)
// "webjob" und "sim" gibt es nur zeitweise (Auftrag bzw. Simulation)
const TaskDef kTasks[] = {{"ui", 7168},    {"net", 8192},    {"ecoflow", 8192}, {"shelly", 7168},
                          {"httpd", 7168}, {"webjob", 6144}, {"log", 6144},    {"sim", 4096}};
constexpr int kTaskCount = sizeof kTasks / sizeof kTasks[0];

}  // namespace

void mark(Slot s, const char* what) {
  if (s >= kSlots) return;
  // Nur bis '?' (Web-Adressen ohne Abfrageteil), höchstens kWhat-1 Zeichen
  size_t i = 0;
  for (; what && what[i] && what[i] != '?' && i < kWhat - 1; ++i) rtc.what[s][i] = what[i];
  rtc.what[s][i] = 0;
  rtc.since[s] = static_cast<uint32_t>(millis() / 1000);
}

void describe(Slot s, char* out, size_t cap) {
  if (s >= kSlots || !rtc.what[s][0]) {
    snprintf(out, cap, "unbekannt");
    return;
  }
  uint32_t now = static_cast<uint32_t>(millis() / 1000);
  snprintf(out, cap, "%s (seit %lu s)", rtc.what[s], static_cast<unsigned long>(now - rtc.since[s]));
}

void sample(uint64_t uptimeMs) {
  static uint32_t n = 0;
  if ((n++ % 5) == 0) {  // Stapel alle 5 s (Durchsuchen kostet etwas Rechenzeit)
    for (int i = 0; i < kTaskCount && i < 8; ++i) {
      TaskHandle_t h = xTaskGetHandle(kTasks[i].name);
      rtc.stackFree[i] = h ? static_cast<uint16_t>(uxTaskGetStackHighWaterMark(h)) : 0xFFFF;
    }
  }
  uint32_t f = ESP.getFreeHeap(), b = ESP.getMaxAllocHeap();
  rtc.uptimeS = static_cast<uint32_t>(uptimeMs / 1000);
  rtc.freeHeap = f;
  rtc.maxBlock = b;
  if (!rtc.minFree || f < rtc.minFree) rtc.minFree = f;
  if (!rtc.minBlock || b < rtc.minBlock) rtc.minBlock = b;
}

void bootCheck(bool crashed) {
  g_report[0] = 0;
  if (crashed && rtc.magic == kMagic) {
    size_t n = snprintf(g_report, sizeof g_report, "nach %lu s Laufzeit; Speicher frei %lu KB (min %lu), Block %lu KB (min %lu)",
                        static_cast<unsigned long>(rtc.uptimeS), static_cast<unsigned long>(rtc.freeHeap / 1024),
                        static_cast<unsigned long>(rtc.minFree / 1024), static_cast<unsigned long>(rtc.maxBlock / 1024),
                        static_cast<unsigned long>(rtc.minBlock / 1024));
    // Knappe Stapel nennen (unter 1 KB frei): Hinweis auf Stapelüberlauf
    for (int i = 0; i < kTaskCount && i < 8 && n < sizeof g_report; ++i)
      if (rtc.stackFree[i] < 1024)
        n += snprintf(g_report + n, sizeof g_report - n, "; Stapel %s nur %u B frei", kTasks[i].name,
                      static_cast<unsigned>(rtc.stackFree[i]));
    for (int i = 0; i < kSlots && n < sizeof g_report; ++i) {
      rtc.what[i][kWhat - 1] = 0;  // RTC-Inhalt kann nach Spannungseinbruch Unsinn sein
      bool printable = rtc.what[i][0] != 0;
      for (const char* p = rtc.what[i]; *p && printable; ++p) printable = static_cast<uint8_t>(*p) >= 0x20;
      if (!printable) continue;
      uint32_t ago = rtc.uptimeS >= rtc.since[i] ? rtc.uptimeS - rtc.since[i] : 0;
      n += snprintf(g_report + n, sizeof g_report - n, "; %s: %s (%lu s)", kSlotName[i], rtc.what[i],
                    static_cast<unsigned long>(ago));
    }
  }
  memset(&rtc, 0, sizeof rtc);
  memset(rtc.stackFree, 0xFF, sizeof rtc.stackFree);
  rtc.magic = kMagic;
}

const char* lastCrash() { return g_report; }

int stacks(StackInfo* out, int max) {
  int n = 0;
  for (const auto& t : kTasks) {
    if (n >= max) break;
    TaskHandle_t h = xTaskGetHandle(t.name);
    // Unter ESP-IDF zählt der Stapel in Bytes
    out[n++] = {t.name, h ? static_cast<int>(uxTaskGetStackHighWaterMark(h)) : -1, t.size};
  }
  return n;
}

namespace {
void* g_reserve = nullptr;
constexpr size_t kReserve = 17 * 1024;
}  // namespace

void reserveTake() {
  if (g_reserve) return;
  // nur, wenn danach noch genug für Web und Shelly bleibt
  if (ESP.getFreeHeap() < kReserve + 30 * 1024 || ESP.getMaxAllocHeap() < kReserve) return;
  g_reserve = malloc(kReserve);
}
void reserveRelease() {
  free(g_reserve);
  g_reserve = nullptr;
}
bool reserveHeld() { return g_reserve != nullptr; }

bool tlsHeapOk(uint32_t* freeB, uint32_t* block) {
  uint32_t f = ESP.getFreeHeap(), b = ESP.getMaxAllocHeap();
  if (freeB) *freeB = f;
  if (block) *block = b;
  return f >= kTlsMinFree && b >= kTlsMinBlock;
}

void httpsFailText(int http, int tlsErr, char* out, size_t cap) {
  if (http == HTTPC_ERROR_CONNECTION_REFUSED) {
    switch (tlsErr) {
      case 0: snprintf(out, cap, "Servername nicht auflösbar (DNS)"); return;
      case -1: snprintf(out, cap, "keine Verbindung zum Server (Port 443)"); return;
      case MBEDTLS_ERR_SSL_ALLOC_FAILED:
      case MBEDTLS_ERR_MPI_ALLOC_FAILED:
      case MBEDTLS_ERR_X509_ALLOC_FAILED:
      case MBEDTLS_ERR_PK_ALLOC_FAILED: snprintf(out, cap, "zu wenig freier Speicher für TLS"); return;
      case MBEDTLS_ERR_X509_CERT_VERIFY_FAILED: snprintf(out, cap, "Server-Zertifikat nicht bestätigt"); return;
      case MBEDTLS_ERR_SSL_TIMEOUT: snprintf(out, cap, "TLS-Zeitüberschreitung"); return;
      default: snprintf(out, cap, "TLS-Fehler -0x%04X", static_cast<unsigned>(-tlsErr)); return;
    }
  }
  switch (http) {
    case HTTPC_ERROR_READ_TIMEOUT: snprintf(out, cap, "Server antwortet nicht (Zeitüberschreitung)"); return;
    case HTTPC_ERROR_CONNECTION_LOST: snprintf(out, cap, "Verbindung abgebrochen"); return;
    case HTTPC_ERROR_TOO_LESS_RAM: snprintf(out, cap, "zu wenig freier Speicher"); return;
    case HTTPC_ERROR_SEND_HEADER_FAILED:
    case HTTPC_ERROR_SEND_PAYLOAD_FAILED: snprintf(out, cap, "Senden fehlgeschlagen"); return;
    default: snprintf(out, cap, "Verbindungsfehler %d", http); return;
  }
}

}  // namespace diag
