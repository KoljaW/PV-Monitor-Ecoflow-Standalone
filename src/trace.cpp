#include "trace.h"

#include <Arduino.h>
#include <esp_attr.h>

#include "app_state.h"
#include "datalog_store.h"
#include "diag.h"
#include "logger.h"
#include "tcp_care.h"
#include "version.h"

namespace {

constexpr uint32_t kMagic = 0x54524331;  // "TRC1"
RTC_NOINIT_ATTR uint32_t rtcMagic;
RTC_NOINIT_ATTR uint32_t rtcLeftS;  // Restzeit, übersteht einen Absturz (nicht den Stromausfall)

constexpr size_t kBuf = 2048;             // je Puffer (zwei im Wechsel), nur solange das Protokoll läuft
constexpr size_t kFlushAt = 1536;         // ab so viel gesammelten Bytes schreiben ...
constexpr uint32_t kFlushMs = 30000;      // ... spätestens nach 30 s (jedes Anhängen = 1 Block-Löschung)
constexpr uint32_t kSnapshotMs = 20000;   // Zustandsaufnahme (6 Zeilen); 30 min passen so in 128 KB

bool g_on = false;
uint32_t g_resumeS = 0;
uint64_t g_until = 0, g_lastFlush = 0, g_lastSnap = 0;

const char* fmtQ(const pv::Quantity& q, char* b, size_t n) {
  if (q.fresh == pv::Fresh::Missing) snprintf(b, n, "--");
  else snprintf(b, n, "%.0f%s", q.w, q.fresh == pv::Fresh::Old ? "(alt)" : "");
  return b;
}

void snapshot() {
  uint32_t f = ESP.getFreeHeap(), b = ESP.getMaxAllocHeap(), mf;
  {
    StateLock l;
    mf = g.minFreeHeap;
  }
  LOGD("zust", "Speicher frei %u (min %u), Block %u, TLS-Reserve %s, TLS-Aufbau %s", static_cast<unsigned>(f),
       static_cast<unsigned>(mf), static_cast<unsigned>(b), diag::reserveHeld() ? "gehalten" : "frei",
       g.efTlsBusy ? "läuft" : "nein");
  TcpInfo ti = tcpInfo();
  LOGD("zust", "TCP: Web %u, verwaist %u, sonst %u, auslaufend %u, unterwegs %u B", ti.web, ti.orphans, ti.other, ti.timeWait,
       static_cast<unsigned>(ti.unacked));
  diag::StackInfo st[8];
  int n = diag::stacks(st, 8);
  char line[150];
  size_t k = snprintf(line, sizeof line, "Stapel frei:");
  for (int i = 0; i < n && k < sizeof line; ++i) {
    if (st[i].freeBytes < 0) k += snprintf(line + k, sizeof line - k, " %s -", st[i].name);
    else k += snprintf(line + k, sizeof line - k, " %s %d", st[i].name, st[i].freeBytes);
  }
  LOGD("zust", "%s", line);
  uint64_t now = nowMs();
  // Werte unter Sperre kopieren, ausgeben ohne Sperre (die serielle Ausgabe kann warten)
  SourceStatus e, s;
  char shMode[sizeof g.shellyMode], shIp[sizeof g.shellyIp];
  uint32_t maxMsg, rtt, fails, retries;
  bool sta, sim;
  int rssi;
  float rssiAvg;
  pv::Model m;
  {
    StateLock l;
    e = g.ef;
    s = g.shelly;
    memcpy(shMode, g.shellyMode, sizeof shMode);
    memcpy(shIp, g.shellyIp, sizeof shIp);
    maxMsg = g.efMaxMsg;
    rtt = g.shellyRttMs;
    fails = g.shellyFails;
    retries = g.shellyRetries;
    sta = g.staConnected;
    sim = g.sim.active;
    rssi = g.rssi;
    rssiAvg = g.rssiAvg;
    m = g.model;
  }
  LOGD("zust", "EcoFlow %s '%s', Nachr %u (verworfen %u), Verb %u, Logins %u, HTTP %d, Daten vor %ld s, größte %u B",
       srcStateText(e.state), e.detail, static_cast<unsigned>(e.messages), static_cast<unsigned>(e.badMessages),
       static_cast<unsigned>(e.reconnects), static_cast<unsigned>(e.logins), e.lastHttp,
       e.lastDataMs ? static_cast<long>(ageMs(now, e.lastDataMs) / 1000) : -1L, static_cast<unsigned>(maxMsg));
  LOGD("zust", "Shelly %s '%s', %s %s, Antwort %u ms, Fehlschläge %u, Wdh %u, HTTP %d, Daten vor %ld s",
       srcStateText(s.state), s.detail, shMode, shIp, static_cast<unsigned>(rtt), static_cast<unsigned>(fails),
       static_cast<unsigned>(retries), s.lastHttp, s.lastDataMs ? static_cast<long>(ageMs(now, s.lastDataMs) / 1000) : -1L);
  char a[16], b2[16], c[16], d[16], e2[16];
  LOGD("zust", "WLAN %s %d dBm (Mittel %.0f), Sim %s | Sonne %s Haus %s Netz %s Akku %s SoC %s",
       sta ? "verbunden" : "getrennt", rssi, rssiAvg, sim ? "an" : "aus", fmtQ(m.sun, a, sizeof a),
       fmtQ(m.house, b2, sizeof b2), fmtQ(m.grid, c, sizeof c), fmtQ(m.battPower, d, sizeof d), fmtQ(m.soc, e2, sizeof e2));
}

void flush() {
  const char* p;
  size_t n = logTraceSwap(&p);
  const char* why = nullptr;
  if (n && !dlog::traceWrite(p, n, &why)) {
    char e[56];
    snprintf(e, sizeof e, "beendet: %s", why ? why : "Fehler");
    StateLock l;
    strncpy(g.trace.end, e, sizeof g.trace.end - 1);
    g.trace.reqMin = 0;
  }
  g_lastFlush = nowMs();
}

// Kopf mit Einstellungen, die bei der Fehlersuche helfen (keine Geheimnisse, keine E-Mail, keine Seriennummer)
void header(bool resumed) {
  pv::Settings c;
  bool safe;
  {
    StateLock l;
    c = g.cfg;
    safe = g.safeMode;
  }
  LOGI("trace", "Ausführliches Protokoll %s (Version %s)", resumed ? "läuft nach Neustart weiter" : "gestartet",
       PV_FW_VERSION);
  LOGD("trace", "Einstellungen: EcoFlow-Weg %d, Server %s, Shelly %s (Gen-Wahl %d, Art %d, Phasen %d, Takt %u ms), "
                "Sendeleistung %d, abgesichert %s",
       static_cast<int>(c.efMode), c.efApiHost, c.shellyEnabled ? "an" : "aus", static_cast<int>(c.shellyGen),
       c.shellyKind, c.shellyMask, static_cast<unsigned>(c.shellyPollMs), c.wifiTxQdBm, safe ? "ja" : "nein");
  if (diag::lastCrash()[0]) LOGD("trace", "Letzter Absturz %s", diag::lastCrash());
}

void start(uint32_t seconds, bool resume) {
  if (!dlog::available()) {
    StateLock l;
    strcpy(g.trace.end, "nicht möglich: Datenbereich fehlt");
    return;
  }
  // Nicht anfangen, wenn der Speicher schon knapp ist (Grenze etwas über E14)
  if (ESP.getFreeHeap() < 26000 || !logTraceOn(kBuf)) {
    StateLock l;
    strcpy(g.trace.end, "nicht möglich: zu wenig Arbeitsspeicher");
    return;
  }
  dlog::traceBegin(resume);
  g_on = true;
  uint64_t now = nowMs();
  g_until = now + seconds * 1000ULL;
  g_lastFlush = now;
  g_lastSnap = 0;  // gleich eine Zustandsaufnahme
  rtcMagic = kMagic;
  rtcLeftS = seconds;
  {
    StateLock l;
    g.trace.active = true;
    g.trace.end[0] = 0;
    g.trace.leftS = seconds;
  }
  header(resume);
}

void stop(const char* why) {
  if (!g_on) return;
  LOGI("trace", "Ausführliches Protokoll beendet (%s), %u Zeilen übersprungen", why,
       static_cast<unsigned>(logTraceDropped()));
  flush();
  logTraceOff();
  g_on = false;
  rtcLeftS = 0;
  uint32_t size = dlog::traceSize();
  StateLock l;
  g.trace.active = false;
  g.trace.leftS = 0;
  g.trace.bytes = size;
  if (!g.trace.end[0]) snprintf(g.trace.end, sizeof g.trace.end, "beendet: %s", why);
}

}  // namespace

void traceBoot(bool crashed) {
  if (rtcMagic != kMagic || !crashed) rtcLeftS = 0;
  g_resumeS = rtcLeftS > 30 * 60 ? 0 : rtcLeftS;  // Unsinn aus dem RTC-Speicher verwerfen
}

void traceTick() {
  int16_t req;
  {
    StateLock l;
    req = g.trace.reqMin;
    g.trace.reqMin = -1;
  }
  if (g_resumeS) {
    uint32_t s = g_resumeS;
    g_resumeS = 0;
    start(s, true);
  }
  if (req > 0) {
    if (g_on) stop("neu gestartet");
    {
      StateLock l;
      g.trace.end[0] = 0;
    }
    start(static_cast<uint32_t>(req) * 60, false);
  } else if (req == 0) {
    stop("auf Wunsch");
  } else if (req == -2) {  // löschen: Platz im Datenbereich sofort frei
    if (g_on) stop("gelöscht");
    dlog::traceDelete();
    LOGI("trace", "Ausführliches Protokoll gelöscht");
    StateLock l;
    strcpy(g.trace.end, "gelöscht");
    g.trace.bytes = 0;
  }
  if (!g_on) return;
  uint64_t now = nowMs();
  if (now >= g_until) return stop("Zeit abgelaufen");
  rtcLeftS = static_cast<uint32_t>((g_until - now) / 1000);
  if (!g_lastSnap || now - g_lastSnap >= kSnapshotMs) {
    g_lastSnap = now;
    snapshot();
  }
  if (now - g_lastFlush >= kFlushMs || logTracePending() >= kFlushAt) flush();
  uint32_t size = dlog::traceSize();  // nicht unter der Zustandssperre (Reihenfolge der Sperren)
  StateLock l;
  g.trace.leftS = rtcLeftS;
  g.trace.bytes = size;
  g.trace.dropped = logTraceDropped();
}
