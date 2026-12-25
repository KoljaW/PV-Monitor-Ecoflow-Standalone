// PV Monitor - Hauptprogramm
// Aufgaben (FreeRTOS):
//   ui      (Prio 3): Taster, Helligkeit, Berechnung, LCD  -> reagiert immer, auch wenn das Netz hängt (S3)
//   net     (Prio 2): WLAN, Hotspot, DNS, mDNS, NTP, Webinterface
//   ecoflow (Prio 1): EcoFlow-Quelle (App-MQTT / Open API / Simulation)
//   shelly  (Prio 1): Shelly lokal
#include <Arduino.h>
#include <Update.h>
#include <algorithm>
#include <Wire.h>
#include <driver/gpio.h>
#include <esp_flash_partitions.h>
#include <esp_ota_ops.h>
#include <esp_system.h>
#include <esp_task_wdt.h>
#include <esp_timer.h>

#include "app_state.h"
#include "brightness.h"
#include "config_store.h"
#include "control.h"
#include "datalog_store.h"
#include "diag.h"
#include "ecoflow_source.h"
#include "lcd_driver.h"
#include "logger.h"
#include "net.h"
#include "pages.h"
#include "pins.h"
#include "shelly_client.h"
#include "system.h"
#include "trace.h"
#include "version.h"

AppState g;

// ------------------------------------------------------------ Hilfen
uint64_t nowMs() { return static_cast<uint64_t>(esp_timer_get_time() / 1000); }

time_t wallClock() {
  time_t t = time(nullptr);
  return t > 1700000000 ? t : 0;
}

uint32_t localDate() {
  time_t t = wallClock();
  if (!t) return 0;
  struct tm tmv;
  localtime_r(&t, &tmv);
  return static_cast<uint32_t>((tmv.tm_year + 1900) * 10000 + (tmv.tm_mon + 1) * 100 + tmv.tm_mday);
}

void storeValue(pv::Field f, float v) {
  uint64_t n = nowMs();
  time_t t = wallClock();
  StateLock l;
  g.ds.set(f, v, n, t);
}

const char* srcStateText(SrcState s) {
  switch (s) {
    case SrcState::Off: return "aus";
    case SrcState::Connecting: return "verbindet";
    case SrcState::Online: return "verbunden";
    case SrcState::AuthError: return "Zugang abgelehnt";
    case SrcState::Error: return "Fehler";
    case SrcState::DeviceOffline: return "Gerät offline";
    case SrcState::NoData: return "keine Daten";
  }
  return "?";
}

constexpr int kResetPlanned = 100;  // eigener Wert: täglicher Neustart (nicht von esp_reset_reason)

const char* resetReasonText(int r) {
  if (r == kResetPlanned) return "Täglicher Neustart (geplant)";
  switch (static_cast<esp_reset_reason_t>(r)) {
    case ESP_RST_POWERON: return "Einschalten";
    case ESP_RST_SW: return "Neustart (Software)";
    case ESP_RST_PANIC: return "Absturz (Panic)";
    case ESP_RST_INT_WDT: return "Watchdog (Interrupt)";
    case ESP_RST_TASK_WDT: return "Watchdog (Aufgabe)";
    case ESP_RST_WDT: return "Watchdog";
    case ESP_RST_BROWNOUT: return "Unterspannung (Netzteil/Kabel prüfen)";
    case ESP_RST_DEEPSLEEP: return "Tiefschlaf";
    case ESP_RST_EXT: return "Reset-Taste";
    case ESP_RST_USB: return "USB";
    default: return "unbekannt";
  }
}

const char* runningPartitionLabel() {
  const esp_partition_t* p = esp_ota_get_running_partition();
  return p ? p->label : "?";
}

// ------------------------------------------------------------ Firmware-Rückfall (S10)
// Der Bootloader ist mit Rollback gebaut: eine neue Firmware startet "auf Probe".
// Erst nach 60 s stabilem Lauf wird sie als gut markiert. Stürzt sie vorher ab
// oder hängt (Watchdog), startet der Bootloader wieder die alte Version.
extern "C" bool verifyRollbackLater() { return true; }

static bool g_validated = false;
bool firmwareValidated() { return g_validated; }
// Die zuletzt eingespielte Firmware wurde vom Bootloader verworfen (Absturz oder Stecker gezogen in der Probeminute)
bool firmwareRejected() {
  static const bool rejected = [] {
    const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr);
    esp_ota_select_entry_t a, b;  // zwei Einträge, je einer am Anfang eines Sektors
    if (!p || esp_partition_read(p, 0, &a, sizeof a) != ESP_OK || esp_partition_read(p, 0x1000, &b, sizeof b) != ESP_OK) return false;
    return pv::lastUpdateRejected(a.ota_seq, a.ota_state, b.ota_seq, b.ota_state);
  }();
  return rejected;
}

static void validateFirmware() {
  const esp_partition_t* run = esp_ota_get_running_partition();
  esp_ota_img_states_t st;
  if (esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY) {
    esp_ota_mark_app_valid_cancel_rollback();
    LOGI("update", "Neue Firmware %s als gut markiert", PV_FW_VERSION);
  }
  g_validated = true;
}

// Fehlstartzähler im RTC-Speicher (übersteht Abstürze/Watchdog, nicht Stromausfall)
RTC_NOINIT_ATTR static uint32_t rtcMagic;
RTC_NOINIT_ATTR static uint32_t rtcBootFails;
RTC_NOINIT_ATTR static uint32_t rtcDark;        // kDarkMagic: Display war vor dem Neustart aus (Nacht)
constexpr uint32_t kDarkMagic = 0x4441524B;     // "DARK"
static bool g_startDark = false;
RTC_NOINIT_ATTR static uint32_t rtcPlanned;     // kPlannedMagic: der letzte Neustart war der tägliche
constexpr uint32_t kPlannedMagic = 0x504C4E44;  // "PLND"
RTC_NOINIT_ATTR static uint32_t rtcSafeRounds;  // wie oft der abgesicherte Modus schon kam (für die Wartezeit)
constexpr uint32_t kRtcMagic = 0x50564D31;  // "PVM1"

// Abgesicherter Modus (E10): Wartezeit bis zum selbsttätigen normalen Neustart.
// 1 h, dann 2, 4, 8, 16, höchstens 24 h. Kommt der Fehler wieder, folgen nur 3 kurze Abstürze.
static uint32_t safeRetryMinutes() {
  uint32_t r = rtcSafeRounds ? rtcSafeRounds - 1 : 0;
  uint32_t m = 60u << (r < 5 ? r : 5);
  return m > 24 * 60 ? 24 * 60 : m;
}
uint32_t safeModeRetryMinutes() { return safeRetryMinutes(); }

void safeModeExit() {
  rtcBootFails = 0;  // nächster Start normal
  StateLock l;
  g.reqReboot = true;
}

// ------------------------------------------------------------ Einstellungen
static void updateLogSecrets(const pv::Settings& s) {
  const char* list[] = {s.wifiPass, s.efEmail, s.efPassword, s.efAccessKey, s.efSecretKey, s.shellyPass};
  logSetSecrets(list, sizeof list / sizeof list[0]);
}

void commitSettings(const pv::Settings& s, bool credentialsChanged, bool wifiChanged) {
  {
    StateLock l;
    g.cfg = s;
    g.cfgGen++;
    if (credentialsChanged) g.credentialsChanged = true;
    if (wifiChanged) g.reqWifiReconnect = true;
  }
  updateLogSecrets(s);
  // Zeitzone sofort setzen: Die Uhr läuft über einen Neustart (USB, Absturz) weiter; ohne Zeitzone
  // stünden die ersten Protokollzeilen bis zum NTP-Abgleich in UTC (1 h Sprung im Protokoll)
  setenv("TZ", s.tz, 1);
  tzset();
  store::saveSettings(s);
  LOGI("cfg", "Einstellungen gespeichert%s", credentialsChanged ? " (Zugangsdaten geändert)" : "");
}

// ------------------------------------------------------------ Hardware
static LcdDriver lcd;
static constexpr uint8_t kPwmBits = 10;
static constexpr uint32_t kPwmFreq = 5000;  // über der Flimmergrenze

static void statusLedSet(uint8_t pct) {
  uint32_t maxv = (1u << kPwmBits) - 1;
  uint32_t v = static_cast<uint32_t>(pct) * pct * maxv / 10000u;
  if (pct > 0 && v == 0) v = 1;
  ledcWrite(pins::kStatusLed, v);
}

static void backlightSet(uint8_t pct) {
  // Leicht quadratische Kennlinie: wirkt fürs Auge gleichmäßiger
  uint32_t maxv = (1u << kPwmBits) - 1;
  uint32_t v = static_cast<uint32_t>(pct) * pct * maxv / 10000u;
  if (pct > 0 && v == 0) v = 1;
  ledcWrite(pins::kBacklightPwm, v);
}

static float adcAvgMv(int n) {
  uint32_t sum = 0;
  for (int i = 0; i < n; ++i) sum += analogReadMilliVolts(pins::kLdrAdc);
  return static_cast<float>(sum) / n;
}

// Lichtsensor: 16-fach gemittelt; optional zweite Messung mit internem Pull-Widerstand
// parallel zum LDR (verschiebt den Dunkelbereich unter die ADC-Sättigung, keine Hardware nötig)
static pv::LdrSample readLdr(const pv::BrightnessSettings& b) {
  pv::LdrSample x;
  x.mvPlain = adcAvgMv(16);
  if (b.ldrAssist) {
    gpio_num_t pin = static_cast<gpio_num_t>(pins::kLdrAdc);
    if (b.sensorInverted) gpio_pulldown_en(pin);  // LDR an Masse -> Pull-down liegt parallel
    else gpio_pullup_en(pin);                     // LDR an 3,3 V -> Pull-up liegt parallel
    delayMicroseconds(150);
    x.mvAssist = adcAvgMv(16);
    gpio_pulldown_dis(pin);
    gpio_pullup_dis(pin);
  }
  return x;
}

static bool buttonRaw(uint64_t now) {
  bool b = digitalRead(pins::kButton) == LOW;
  if (now > 3000) b |= digitalRead(pins::kBootButton) == LOW;  // BOOT-Taste als Ersatz
  return b;
}

// ------------------------------------------------------------ Fehlerlage
static uint32_t computeErrors(uint64_t now) {
  uint32_t m = 0;
  auto set = [&m](pv::ErrorCode e) { m |= 1u << e; };
  const pv::Settings& c = g.cfg;
  bool sim = g.sim.active;
  if (!c.wifiSsid[0]) set(pv::E_NOCONFIG);
  if (c.wifiSsid[0] && !g.staConnected && g.wifiLostSinceMs && ageMs(now, g.wifiLostSinceMs) > 30000) set(pv::E_WIFI);
  bool efOn = sim || c.efMode != pv::EcoflowMode::Off;
  if (efOn && (g.staConnected || sim)) {
    uint64_t age = g.ef.lastDataMs ? ageMs(now, g.ef.lastDataMs) : UINT64_MAX;
    bool stale = age > static_cast<uint64_t>(c.calc.efOldS) * 1000ULL;
    switch (g.ef.state) {
      case SrcState::AuthError: set(pv::E_AUTH); break;
      case SrcState::DeviceOffline: set(pv::E_STREAM_OFFLINE); break;
      case SrcState::NoData:
        if (stale) set(g.ef.lastDataMs ? pv::E_STREAM_OFFLINE : pv::E_SN);
        break;
      case SrcState::Error:
      case SrcState::Connecting:
        if (stale && now > 60000) set(pv::E_CLOUD);
        break;
      default: break;
    }
  }
  if (c.shellyEnabled || sim) {
    if (g.shelly.state == SrcState::AuthError) set(pv::E_SHELLY_AUTH);
    else if (g.shelly.state == SrcState::Error) set(pv::E_SHELLY);
  }
  if (g.staConnected && !g.timeValid && now > 120000) set(pv::E_TIME);
  if (g.ldrFault) set(pv::E_LDR);
  if (g.safeMode) set(pv::E_SAFE);
  if (g.model.efSlave) set(pv::E_SLAVE);
  if (g.ef.badMessages > 20 && g.ef.badMessages > g.ef.messages / 2) set(pv::E_BADDATA);
  if (ESP.getFreeHeap() < 20000) set(pv::E_MEMORY);
  return m;
}

// ------------------------------------------------------------ Energie sichern
static void saveEnergy() {
  pv::DayTotals t;
  {
    StateLock l;
    if (g.sim.active) return;  // g.today ist simuliert; die echten Werte wurden beim Start der Simulation gesichert
    t = g.today;
  }
  if (t.date) store::saveToday(t);
}

// Tageskurve bis zum letzten fertigen Abschnitt sichern (auch vor Neustart/Update)
static void flushCurve() {
  // Puffer nur bei Bedarf (früher 2,9 KB fest belegt; der Speicher fehlte dem TLS-Aufbau)
  pv::CurveSample* buf = new (std::nothrow) pv::CurveSample[pv::kCurveSlots];
  if (!buf) return;
  uint32_t date;
  int last;
  {
    StateLock l;
    date = g.curveSim ? 0 : g.curveDate;  // simulierte Kurve nie in den Flash
    last = g.curveLast;
    if (date && last >= 0) memcpy(buf, g.curveToday, sizeof(pv::CurveSample) * pv::kCurveSlots);
  }
  if (date && last >= 0) dlog::appendCurve(date, buf, last);
  delete[] buf;
}

// Freier Stapel je Aufgabe ins Protokoll (stündlich): zeigt rechtzeitig, wenn ein Stapel knapp wird
static void logStacks() {
  diag::StackInfo st[8];
  int n = diag::stacks(st, 8);
  // nur, wenn ein Wert seit der letzten Meldung gesunken ist (der freie Rest kann nur sinken)
  static int last[8] = {0};
  bool changed = false;
  for (int i = 0; i < n; ++i) {
    if (st[i].freeBytes >= 0 && (!last[i] || st[i].freeBytes < last[i])) {
      changed = true;
      last[i] = st[i].freeBytes;
    }
  }
  if (!changed) return;
  char line[100];
  size_t k = snprintf(line, sizeof line, "Stapel frei:");
  for (int i = 0; i < n && k < sizeof line; ++i)
    k += snprintf(line + k, sizeof line - k, " %s %d", st[i].name, st[i].freeBytes);
  LOGI("sys", "%s", line);
}

// „Letzte Störung“ mit Zeit und Version speichern: so ist erkennbar, ob ein Eintrag alt ist (z. B. von einer früheren Version)
static void saveStampedError(const char* what) {
  char e[240], ts[24] = "";
  if (g.timeValid) {
    time_t t = wallClock();
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(ts, sizeof ts, "%d.%m.%Y %H:%M, ", &tmv);
  }
  snprintf(e, sizeof e, "[%sVersion %s] %s", ts, PV_FW_VERSION, what);  // vorn, damit lange Texte ihn nicht abschneiden
  store::saveLastError(e);
}

// fault = false: gewollter Neustart (Knopf, Update) – keine „Letzte Störung“ eintragen
static void restartNow(const char* why, bool fault = true, bool byUser = false) {
  if (byUser) rtcDark = 0;  // Knopf oder Update: Da schaut jemand zu, also auch im Dunkeln Startbild zeigen
  LOGW("sys", "Neustart: %s", why);
  if (fault) saveStampedError(why);
  saveEnergy();
  flushCurve();
  delay(300);
  esp_restart();
}

// Gesundheitswächter (S22): Gerät läuft, ist aber nicht mehr erreichbar. Regeln: pv::HealthGuard (control.h)
static void healthTick() {
  static pv::HealthGuard guard;
  static uint64_t last = 0;
  uint64_t now = nowMs();
  if (ageMs(now, last) < 1000) return;
  last = now;
  pv::HealthInput in;
  in.nowMs = now;
  in.freeHeap = ESP.getFreeHeap();
  uint64_t web = readStamp(g.hbWeb);
  in.webAgeMs = web ? ageMs(now, web) : 0;
  uint32_t fails;
  uint64_t efAge;
  int rssi;
  {
    StateLock l;
    uint64_t ok = std::max({g.shelly.lastTransportOkMs, g.ef.lastDataMs, g.ef.lastTransportOkMs});
    in.netExpected = g.staConnected && !g.sim.active && !g.safeMode && g.cfg.shellyEnabled && g.cfg.shellyHost[0] &&
                     g.cfg.efMode != pv::EcoflowMode::Off;
    in.netAgeMs = ageMs(now, ok);
    // Zugang abgelehnt heißt: Netz geht, nur das Passwort stimmt nicht
    if (g.shelly.state == SrcState::AuthError || g.ef.state == SrcState::AuthError) in.netExpected = false;
    in.busy = g.setupMode;  // bewusste Einrichtung; ein wegen WLAN-Ausfall offener Hotspot zählt nicht
    fails = g.shellyFails;
    efAge = g.ef.lastDataMs ? ageMs(now, g.ef.lastDataMs) : now;
    rssi = g.rssi;
  }
  in.busy = in.busy || Update.isRunning();
  if (g.wifiResetFailed && !Update.isRunning()) restartNow("WLAN ließ sich nicht neu starten");
  pv::HealthAction a = guard.step(in);
  if (a == pv::HealthAction::None) return;
  // Ein Bericht, der die Ursache zeigt; überlebt als „Letzte Störung“ auch das Ziehen des Steckers
  const char* c = guard.cause() == pv::HealthCause::Memory ? "Arbeitsspeicher dauerhaft knapp"
                  : guard.cause() == pv::HealthCause::Web  ? "Webserver antwortet nicht"
                                                           : "WLAN verbunden, aber kein Datenverkehr";
  char where[48], why[190];
  diag::describe(diag::kWeb, where, sizeof where);
  snprintf(why, sizeof why, "%s; frei %u, Block %u; Web %lu s: %s; Shelly %u Fehler; EcoFlow %lu s; %d dBm%s", c,
           static_cast<unsigned>(in.freeHeap), static_cast<unsigned>(ESP.getMaxAllocHeap()),
           static_cast<unsigned long>(in.webAgeMs / 1000), where, static_cast<unsigned>(fails),
           static_cast<unsigned long>(efAge / 1000), rssi, g.trace.active ? "; Fernhilfe an" : "");
  if (a == pv::HealthAction::Reboot) restartNow(why);
  LOGW("sys", "%s", why);
  if (a == pv::HealthAction::Note) {
    // Einen frischen Absturzbericht nicht mit einer Netzmeldung kurz nach dem Start überschreiben
    if (!diag::lastCrash()[0] || now > 3600 * 1000ULL) saveStampedError(why);
  } else g.reqWifiReset = true;
}

// ------------------------------------------------------------ UI-Aufgabe
// ------------------------------------------------------------ Archiv-Aufgabe
// Eigene Aufgabe mit niedriger Priorität: Flash-Zugriffe dürfen Anzeige und Taster nie bremsen (S3).
static void publishCurve(const pv::CurveRecorder& r, bool sim) {
  StateLock l;
  memcpy(g.curveToday, r.samples(), sizeof g.curveToday);
  g.curveDate = r.date();
  g.curveLast = r.lastDone();
  g.curveSim = sim;
}

static void logTask(void*) {
  static pv::CurveRecorder rec;
  // Simulation: eigene Kurve nur im Arbeitsspeicher, nie gesichert; nur angelegt, solange sie läuft
  pv::CurveRecorder* simRec = nullptr;
  uint64_t last = nowMs(), lastFlush = last;
  uint32_t seenDaySeq = 0;
  int flushed = -1;
  bool wasSim = false;
  for (;;) {
    diag::mark(diag::kLog, "wartet");
    vTaskDelay(pdMS_TO_TICKS(1000));
    diag::mark(diag::kLog, "Protokoll");
    try {  // Sicherheitsnetz: Speichermangel bricht nur diesen Durchlauf ab, nie das Gerät
    traceTick();  // ausführliches Protokoll (nur wenn eingeschaltet)
    diag::mark(diag::kLog, "Kurve/Archiv");
    uint64_t now = nowMs();
    float dt = (now - last) / 1000.0f;
    last = now;

    // --- Daten löschen (Webinterface): Archivdateien entfernen, laufende Kurve neu beginnen
    uint8_t del;
    uint32_t delFrom, delTo;
    {
      StateLock l;
      del = g.reqDataDelete & (kDelCurves | kDelDays | kDelRange);
      g.reqDataDelete = static_cast<uint8_t>(g.reqDataDelete & ~(kDelCurves | kDelDays | kDelRange));
      delFrom = g.delFrom;
      delTo = g.delTo;
    }
    if (del & kDelRange) {
      dlog::wipeRange(delFrom, delTo);
      if (rec.date() >= delFrom && rec.date() <= delTo && rec.date()) {  // heute: laufende Kurve neu beginnen
        rec.begin(rec.date());
        flushed = -1;
        if (!wasSim) publishCurve(rec, false);
      }
    }
    if (del & kDelCurves) {
      dlog::wipeCurves();
      if (rec.date()) {
        rec.begin(rec.date());
        flushed = -1;
        if (!wasSim) publishCurve(rec, false);
      }
    }
    if (del & kDelDays) dlog::wipeDays();

    // --- Simulation: eigene Kurve nach simulierter Uhrzeit, ohne Flash
    bool sim;
    float simMin;
    uint32_t simDate;
    pv::Model m;
    uint32_t daySeq;
    {
      StateLock l;
      sim = g.sim.active;
      simMin = g.sim.clockMin;
      simDate = g.sim.date;
      m = g.model;
      daySeq = g.pendingDaySeq;
    }
    if (sim) {
      if (!simRec) simRec = new (std::nothrow) pv::CurveRecorder();
      if (simRec && simDate && simMin >= 0) {
        if (simRec->date() != simDate || !wasSim) simRec->begin(simDate);
        int done = -1;
        // Zeitraffer: Abschnitte füllen sich schneller; dt bleibt echte Zeit (Mittelwert je Abschnitt)
        if (simRec->tick(m, static_cast<int>(simMin), dt, &done) || !wasSim) publishCurve(*simRec, true);
        wasSim = true;
      }
    } else if (wasSim) {
      wasSim = false;
      delete simRec;  // simulierte Kurve verwerfen, Speicher zurückgeben
      simRec = nullptr;
      if (rec.date()) publishCurve(rec, false);
      else {
        StateLock l;
        g.curveDate = 0;
        g.curveLast = -1;
        g.curveSim = false;
      }
    }

    // abgeschlossenen (echten) Tag ins Archiv – auch während der Simulation
    if (daySeq != seenDaySeq) {
      pv::DayTotals d;
      {
        StateLock l;
        d = g.pendingDay;
      }
      if (dlog::appendDay(d) || !dlog::available()) seenDaySeq = daySeq;
    }
    if (sim) continue;  // echte Werte werden während der Simulation nicht aufgezeichnet (Lücke)

    uint32_t date = localDate();
    if (!date) continue;  // ohne gültige Uhr nichts aufzeichnen
    time_t t = wallClock();
    struct tm tmv;
    localtime_r(&t, &tmv);
    int minute = tmv.tm_hour * 60 + tmv.tm_min;

    if (rec.date() != date) {
      if (rec.date()) {  // Tageswechsel: Rest des alten Tages sichern
        rec.finish();
        dlog::appendCurve(rec.date(), rec.samples(), pv::kCurveSlots - 1);
      }
      rec.begin(date);
      // Nach Neustart: schon gesicherte Abschnitte des Tages übernehmen
      int n = dlog::loadCurve(date, rec.samples());
      flushed = n - 1;
      lastFlush = now;
    }
    int done = -1;
    if (rec.tick(m, minute, dt, &done)) publishCurve(rec, false);
    // Tageskurve alle 30 min anhängen (Flash schonen; höchstens 30 min gehen bei Stromausfall verloren)
    if (rec.lastDone() > flushed && now - lastFlush >= 30 * 60 * 1000UL) {
      if (dlog::appendCurve(rec.date(), rec.samples(), rec.lastDone())) flushed = rec.lastDone();
      lastFlush = now;
    }
    } catch (...) {
      LOGW("dlog", "Zu wenig Speicher: Archiv-Durchlauf übersprungen (frei %u)", static_cast<unsigned>(ESP.getFreeHeap()));
    }
  }
}

// Display-Spiegel fürs Webinterface
static void mirrorLcd(const pv::LcdScreen& screen, pv::PageId page, pv::LcdRom rom) {
  StateLock l;
  for (int r = 0; r < pv::kRows; ++r)
    for (int x = 0; x < pv::kCols; ++x) g.lcdCells[r][x] = screen.code(r, x);
  g.lcdGlyphCount = static_cast<uint8_t>(screen.glyphCount());
  for (int i = 0; i < screen.glyphCount(); ++i) memcpy(g.lcdGlyphs[i], screen.glyphPattern(i), 8);
  g.lcdRom = static_cast<uint8_t>(rom);
  g.lcdPage = static_cast<uint8_t>(page);
}

static void uiTask(void*) {
  esp_task_wdt_add(nullptr);
  pv::Button button;
  pv::BrightnessController bright;
  pv::LdrEstimator ldrEst;
  {
    pv::LdrCal c;
    if (store::loadLdrCal(c)) ldrEst.restore(c);
  }
  uint64_t nextLdrSave = nowMs() + 10 * 60 * 1000ULL;
  pv::Calculator calc;
  pv::EnergyCounter energy;
  pv::EnergyCounter simEnergy;  // Simulation: eigene Tageswerte, nur im Arbeitsspeicher
  bool wasSim = false;
  pv::SurplusTip tip;
  pv::PageRotator rotator;
  pv::ZeroFilter zeroFilter;
  pv::StatusLed statusLed;
  pv::BrightnessOut lastBo;  // für die LED, die öfter als die Helligkeit aktualisiert wird
  pv::LcdScreen screen;
  pv::DayTotals restored;
  if (store::loadToday(restored)) energy.restore(restored);
  energy.markGap();  // Neustart = mögliche Lücke

  uint64_t lastTick = nowMs(), lastBright = lastTick, lastCompute = lastTick, lastReinit = lastTick;
  uint64_t lastEnergySave = lastTick, wakeUntil = 0, setupShowUntil = 0, lastHeapLog = lastTick;
  bool factoryPending = false, holding = false;
  uint32_t seenGen = UINT32_MAX;
  static pv::Settings cfg;  // 1 KB: nicht auf dem Stapel (der ui-Stapel war in 0.9.8 bis auf 0,7 KB ausgeschöpft)
  uint8_t lastOrder[pv::kPageSlots] = {0};
  uint8_t lastCount = 0;  // 0 = noch nie eingestellt
  uint16_t lastRot = 0;
  bool displayWasOn = true;
  // Startbild: läuft neben dem normalen Start her (WLAN, EcoFlow und Shelly verbinden sich derweil)
  constexpr uint32_t kBootShowMs = 10000;
  const uint64_t bootFrom = nowMs();
  bool booting = !g_startDark && !g.safeMode;
  uint64_t lastBootDraw = 0;
  if (g_startDark) bright.startDark();
  else if (booting) wakeUntil = bootFrom + kBootShowMs;  // auch im dunklen Raum sichtbar
  bool darkAtPress = false;
  uint64_t overlayUntil = 0;  // Doppelklick: diese Seite eine Zeit lang zeigen
  pv::PageId overlay = pv::PageId::Info;
  // Einrichtungsseite: zeigt sich höchstens 5 min und lässt sich wegdrücken
  constexpr uint32_t kSetupShowMs = 5 * 60 * 1000UL;
  bool setupShown = false, setupHidden = false, setupByButton = false, lastAp = false;
  bool wasConfigured = true;
  {
    StateLock l;
    wasConfigured = g.cfg.wifiSsid[0] != 0;
  }

  for (;;) {
    esp_task_wdt_reset();
    uint64_t now = nowMs();
    g.hbUi = now;
    {
      StateLock l;
      if (g.cfgGen != seenGen) {
        seenGen = g.cfgGen;
        cfg = g.cfg;
        screen.setRom(cfg.lcdRom);
      }
    }
    if (cfg.pageCount != lastCount || cfg.rotateS != lastRot || memcmp(cfg.pageOrder, lastOrder, sizeof lastOrder) != 0) {
      rotator.configure(cfg.pageOrder, cfg.pageCount, cfg.rotateS);
      memcpy(lastOrder, cfg.pageOrder, sizeof lastOrder);
      lastCount = cfg.pageCount;
      lastRot = cfg.rotateS;
    }
    rotator.setTiming(cfg.pageTiming);  // Zeiten können sich jederzeit ändern

    // --- Taster
    auto leaveSetup = [&] {  // zurück zum Normalbetrieb; der Hotspot schließt, wenn ihn gerade niemand benutzt
      setupHidden = true;
      setupShowUntil = 0;
      g.reqCloseAp = true;
    };
    button.setDoubleMs(cfg.buttonDouble ? 350 : 0);
    pv::ButtonEvent ev = button.update(buttonRaw(now), now);
    if (button.justPressed()) {
      // Sofort hell, nicht erst nach dem Zeitfenster für den Doppelklick
      StateLock l;
      darkAtPress = !(g.displayOn && g.pwmPct > 0);
      wakeUntil = now + cfg.bright.wakeS * 1000UL;
    }
    switch (ev) {
      case pv::ButtonEvent::Short:
        // dunkel/aus: nur aufwecken; Startbild, Doppelklick- oder Einrichtungsseite: beenden; sonst nächste Seite
        if (booting) booting = false;
        else if (darkAtPress) break;
        else if (now < overlayUntil) overlayUntil = 0;
        else if (setupShown && cfg.wifiSsid[0]) leaveSetup();
        else rotator.next(g.tipActive);
        break;
      case pv::ButtonEvent::Double:
        booting = false;
        if (setupShown && cfg.wifiSsid[0]) leaveSetup();
        if (cfg.buttonDouble == 3) {
          overlayUntil = 0;
          rotator.home();
        } else {
          overlay = cfg.buttonDouble == 2 ? pv::PageId::Today : pv::PageId::Info;
          overlayUntil = now + 30000;
          if (wakeUntil < overlayUntil) wakeUntil = overlayUntil;
        }
        break;
      case pv::ButtonEvent::HoldStarted:
        holding = true;
        wakeUntil = now + cfg.bright.wakeS * 1000UL;
        break;
      case pv::ButtonEvent::SetupRelease:
        holding = false;
        netRequestAp();
        setupShowUntil = now + kSetupShowMs;
        setupHidden = false;
        setupByButton = true;
        overlayUntil = 0;
        wakeUntil = now + 60000;
        LOGI("ui", "Taster 5 s: Einrichtungs-Hotspot geöffnet");
        break;
      case pv::ButtonEvent::Factory:
        holding = false;
        factoryPending = true;
        break;
      default: break;
    }
    if (holding && !button.holding()) holding = false;
    if (holding || factoryPending) booting = false;

    // --- Startbild: 10 s, Balken alle 100 ms (nur geänderte Zeichen gehen zum LCD)
    if (booting && now - lastBootDraw >= 100) {
      lastBootDraw = now;
      float p = static_cast<float>(now - bootFrom) / (kBootShowMs - 500);  // die letzte halbe Sekunde steht er voll
      pv::renderBoot(PV_FW_VERSION, p, screen);
      if (lcd.present()) lcd.show(screen);
      mirrorLcd(screen, pv::PageId::Boot, cfg.lcdRom);
      if (now - bootFrom >= kBootShowMs) booting = false;
    }

    // --- Blättern aus dem Webinterface (Pfeile am Display-Spiegel)
    int8_t webCmd = g.webPageCmd;
    if (webCmd) {
      g.webPageCmd = 0;
      bool special = booting || now < overlayUntil || (setupShown && cfg.wifiSsid[0]);
      if (setupShown && cfg.wifiSsid[0]) leaveSetup();
      booting = false;
      overlayUntil = 0;
      if (special) {
        // Sonderseite beendet: erst einmal die normale Seite zeigen
      } else if (webCmd == 2) {
        rotator.resume();
      } else {
        rotator.step(webCmd, g.tipActive, cfg.webPageAll);
        if (cfg.webPageWake) wakeUntil = now + cfg.bright.wakeS * 1000UL;
      }
    }
    g.lcdHold = static_cast<int16_t>(rotator.holdLeftS());

    // --- Helligkeit (10 Hz)
    if (now - lastBright >= 100) {
      float dt = (now - lastBright) / 1000.0f;
      lastBright = now;
      pv::LdrSample ls;
      if (cfg.bright.sensorEnabled) ls = readLdr(cfg.bright);
      float mv = ls.mvPlain;
      float luxIn = cfg.bright.sensorEnabled ? ldrEst.update(ls, cfg.bright) : -1;
      bool night = false;
      if (cfg.nightEnabled && wallClock()) {
        time_t t = wallClock();
        struct tm tmv;
        localtime_r(&t, &tmv);
        int mins = tmv.tm_hour * 60 + tmv.tm_min;
        night = cfg.nightStartMin <= cfg.nightEndMin ? (mins >= cfg.nightStartMin && mins < cfg.nightEndMin)
                                                     : (mins >= cfg.nightStartMin || mins < cfg.nightEndMin);
      }
      bool wake = now < wakeUntil || holding || factoryPending;
      pv::BrightnessOut bo = bright.update(mv, dt, cfg.bright, wake, night, luxIn);
      backlightSet(bo.pwmPct);
      if (bo.displayOn != displayWasOn) {
        lcd.displayOn(bo.displayOn);
        displayWasOn = bo.displayOn;
        rtcDark = bo.displayOn ? 0 : kDarkMagic;
      }
      lastBo = bo;
      StateLock l;
      g.lux = bo.lux;
      g.pwmPct = bo.pwmPct;
      g.displayOn = bo.displayOn;
      g.ldrFault = bo.sensorFault;
      g.ldrMv = mv;
      g.ldrMvAssist = ls.mvAssist;
      g.ldrPullR = ldrEst.pullR();
      g.ldrAssistState = static_cast<int8_t>(ldrEst.assistState());
      g.ldrAssistUsed = ldrEst.usingAssist();
      g.ldrSaturated = ldrEst.saturated();
      l.release();
      // Eingemessenes höchstens alle 6 h sichern, nur bei echter Änderung (meist einmal, danach nie wieder)
      if (now >= nextLdrSave) {
        nextLdrSave = now + 10 * 60 * 1000ULL;
        if (ldrEst.assistState() == 1 && ldrEst.calChanged()) {
          store::saveLdrCal(ldrEst.cal());
          ldrEst.markSaved();
          nextLdrSave = now + 6 * 3600 * 1000ULL;
          LOGI("licht", "Lichtsensor eingemessen: %u / dunkel %u Ohm", static_cast<unsigned>(ldrEst.cal().rp),
               static_cast<unsigned>(ldrEst.cal().top));
        }
      }
    }

    // --- Status-LED (jeder Durchlauf, ca. 25 Hz: Pulsieren bleibt weich)
    {
      pv::LedInput li;
      li.displayPct = lastBo.pwmPct;
      li.displayOn = lastBo.displayOn;
      li.nowMs = now;
      pv::Model mdl;
      {
        StateLock l2;
        li.tipActive = g.tipActive;
        li.errorMask = g.errorMask;
        li.message = g.safeMode ? pv::E_SAFE : pv::primaryMessage(g.errorMask);
        li.apActive = g.apActive;
        li.testActive = now < g.ledTestUntil;
        li.testPattern = static_cast<pv::LedPattern>(g.ledTestPattern);
        mdl = g.model;
      }
      uint8_t ledPct = statusLed.update(cfg.led, mdl, li);
      statusLedSet(ledPct);
      StateLock l2;
      g.ledPct = ledPct;
      g.ledLit = statusLed.lit();
      g.ledCond = static_cast<int8_t>(statusLed.activeCond());
      g.ledStates = statusLed.states();
    }

    // --- Rechnen und Anzeigen (1 Hz, bei Taster sofort)
    bool fast = ev != pv::ButtonEvent::None || holding || webCmd;
    if (now - lastCompute >= 1000 || fast) {
      float dt = (now - lastCompute) / 1000.0f;
      lastCompute = now;
      pv::UiContext ctx;
      bool apActive, setupMode, safe, staConnected, sim, delRecent, delRecentRange;
      uint32_t delFrom, delTo;
      float simMin;
      bool simTimeout;
      {
        StateLock l;
        simTimeout = g.sim.active && g.sim.autoOffMin && ageMs(now, g.sim.sinceMs) >= g.sim.autoOffMin * 60000ULL;
      }
      if (simTimeout) simStop("Zeit abgelaufen");  // Simulation: Selbstabschaltung
      {
        StateLock l;
        sim = g.sim.active;
        delRecent = g.reqDataDelete & kDelRecent;
        delRecentRange = g.reqDataDelete & kDelRecentRange;
        delFrom = g.delFrom;
        delTo = g.delTo;
        g.reqDataDelete = static_cast<uint8_t>(g.reqDataDelete & ~(kDelRecent | kDelRecentRange));
      }
      // Flash-Zugriffe außerhalb der Sperre
      if (sim && !wasSim) {
        store::saveToday(energy.today());  // Start: echte Tageswerte sichern, simulierte beginnen bei 0
        simEnergy = pv::EnergyCounter();
      } else if (!sim && wasSim) {
        energy.markGap();                  // echte Werte fehlen für die Zeit der Simulation
        simEnergy = pv::EnergyCounter();  // simulierte Tageswerte verwerfen
      }
      wasSim = sim;
      if (delRecent) {  // Daten löschen: heutige Tageswerte und 31-Tage-Liste (NVS)
        energy = pv::EnergyCounter();
        store::clearEnergy();
        StateLock l;
        g.history = pv::DayHistory();
        LOGI("energy", "Daten löschen: heutige Tageswerte und 31-Tage-Liste gelöscht");
      }
      if (delRecentRange) {  // Zeitraum löschen: dieselben Tage aus der 31-Tage-Liste, ggf. auch heute
        if (energy.today().date >= delFrom && energy.today().date <= delTo) {
          energy = pv::EnergyCounter();
          energy.markGap();
          store::clearToday();
        }
        StateLock l;
        if (g.history.removeRange(delFrom, delTo)) store::saveHistory(g.history);
      }
      {
        StateLock l;
        simMin = g.sim.clockMin;
        g.model = calc.compute(g.ds, cfg.calc, now, dt);
        ctx.model = g.model;
        pv::DayTotals finished;
        if (sim) {
          // Zeitraffer: Energie nach simulierter Zeit; Tageswechsel der Simulation wird nicht gespeichert
          for (float left = dt * g.sim.speed; left > 0; left -= 10)  // Schritte bis 10 s (sonst gilt es als Lücke)
            simEnergy.tick(g.model, g.sim.date, left > 10 ? 10 : left, &finished);
          g.today = simEnergy.today();
        } else {
          if (energy.tick(g.model, localDate(), dt, &finished)) {
            g.history.push(finished);
            store::saveHistory(g.history);
            g.reqSaveEnergy = true;
            g.pendingDay = finished;  // Archiv-Aufgabe hängt ihn an /d/JJJJ.bin an
            g.pendingDaySeq = g.pendingDaySeq + 1;
            LOGI("energy", "Tageswechsel: %u gesichert", static_cast<unsigned>(finished.date));
          }
          g.today = energy.today();
        }
        tip.update(g.model, cfg.tipThresholdW, cfg.tipMinMinutes, dt);
        g.tipActive = tip.active();
        g.errorMask = computeErrors(now);
        uint32_t fh = ESP.getMinFreeHeap();  // echter Tiefstwert, auch zwischen zwei Durchläufen (ab 0.9.23)
        if (fh < g.minFreeHeap) g.minFreeHeap = fh;
        diag::sample(now);
        ctx.today = g.today;
        ctx.tipActive = g.tipActive;
        ctx.errorMask = g.errorMask;
        ctx.timeValid = g.timeValid;
        strncpy(ctx.ip, g.ip, sizeof ctx.ip - 1);
        ctx.rssi = g.rssi;
        strncpy(ctx.apSsid, g.apSsid, sizeof ctx.apSsid - 1);
        strncpy(ctx.apPass, g.apPass, sizeof ctx.apPass - 1);
        apActive = g.apActive;
        setupMode = g.setupMode;
        safe = g.safeMode;
        staConnected = g.staConnected;
      }
      strncpy(ctx.version, PV_FW_VERSION, sizeof ctx.version - 1);
      ctx.simActive = sim;
      ctx.simBanner = sim && (now / 1000) % 10 == 0;  // alle 10 s kurz „Simulation“ einblenden
      if (sim && simMin >= 0) {
        // Infoseite zeigt die simulierte Uhrzeit
        ctx.simHour = static_cast<int>(simMin) / 60;
        ctx.simMinute = static_cast<int>(simMin) % 60;
      }
      if (ctx.timeValid) {
        time_t t = wallClock();
        struct tm tmv;
        localtime_r(&t, &tmv);
        ctx.hour = tmv.tm_hour;
        ctx.minute = tmv.tm_min;
        ctx.day = tmv.tm_mday;
        ctx.month = tmv.tm_mon + 1;
        ctx.year = tmv.tm_year + 1900;
      }
      ctx.showBattPower = cfg.showBattPower;
      {
        // Werte mit 0 ausblenden (z. B. Sonne nachts), unbekannte beim Blättern überspringen
        uint32_t idle = 0, zero = zeroFilter.update(ctx, dt);
        if (!cfg.bigSkipIdle) zero = 0;
        ctx.zeroMask = zero;
        uint32_t zeroPages = zero << pv::kSlotBig0;
        if ((zero & pv::kTodayMask) == pv::kTodayMask) zeroPages |= 1u << 1;  // Seite „Heute“: alles 0
        if (cfg.bigSkipIdle)
          for (int f = 0; f < pv::kBigFields; ++f)
            if (!pv::bigFieldUseful(static_cast<pv::BigField>(f), ctx)) idle |= 1u << (pv::kSlotBig0 + f);
        rotator.setIdle(idle, zeroPages);
      }
      ctx.shellyConfigured = cfg.shellyEnabled;
      // Per Taster geöffnet, obwohl das WLAN läuft: abwechselnd die Adresse und die Hotspot-Daten zeigen
      ctx.setupStaConnected = staConnected && !(setupByButton && apActive && now / 7000 % 2);
      ctx.holdSeconds = button.heldSeconds(now);

      pv::ErrorCode msg = pv::primaryMessage(ctx.errorMask);
      ctx.message = msg;
      pv::PageId page = rotator.tick(dt, ctx.tipActive, msg);
      if (page == pv::PageId::Big && pv::slotBig(rotator.current()) >= 0)
        ctx.bigField = static_cast<pv::BigField>(pv::slotBig(rotator.current()));  // Seite mit genau einem Großwert
      bool configured = cfg.wifiSsid[0] != 0;
      if (configured && !wasConfigured) {  // gerade eingerichtet: Adresse zeigen
        setupShowUntil = now + kSetupShowMs;
        setupHidden = setupByButton = false;
      }
      wasConfigured = configured;
      if (apActive && !lastAp) setupHidden = false;
      lastAp = apActive;
      pv::PageChoice pc;
      pc.safe = safe;
      pc.overlay = now < overlayUntil;
      pc.overlayPage = overlay;
      pc.setupMode = setupMode;
      pc.apActive = apActive;
      pc.wifiConfigured = configured;
      pc.wifiUp = staConnected;
      pc.setupTimeLeft = now < setupShowUntil;
      pc.setupHidden = setupHidden;
      pc.sim = sim;
      pc.firstMinute = now < 60000;
      pc.msg = msg;
      page = pv::choosePage(page, pc);
      setupShown = page == pv::PageId::Setup;
      if (holding) page = pv::PageId::HoldCountdown;
      if (factoryPending) page = pv::PageId::FactoryReset;
      if (!booting) {
        pv::renderPage(page, ctx, screen);
        {
          StateLock l;
          g.lcdSlot = rotator.current();
          g.lcdPos = static_cast<int8_t>(rotator.position());
          g.lcdBig = static_cast<uint8_t>(ctx.bigField);
        }
        mirrorLcd(screen, page, cfg.lcdRom);
      }
      if (!lcd.present()) {
        // Kein LCD gefunden: alle 10 s erneut suchen (z. B. erst später angesteckt), selten melden
        static uint64_t lastSearch = 0, lastWarn = 0;
        if (now - lastSearch >= 10000) {
          lastSearch = now;
          if (lcd.begin(Wire, cfg.lcdAddr)) {
            LOGI("lcd", "LCD gefunden an Adresse 0x%02X", lcd.address());
          } else if (lastWarn == 0 || now - lastWarn >= 10 * 60 * 1000UL) {
            lastWarn = now;
            LOGW("lcd", "Kein LCD gefunden (SDA GPIO6 / SCL GPIO7, Pegelwandler, 5 V am LCD prüfen)");
          }
        }
      } else if (!booting && !lcd.show(screen)) {
        static uint32_t errs = 0;
        if ((errs++ % 60) == 0) LOGW("lcd", "I2C-Fehler beim Schreiben (Verkabelung/Pegelwandler prüfen)");
      }
    }

    // --- LCD regelmäßig neu initialisieren (Zeichensalat verschwindet von selbst)
    if (now - lastReinit >= 10 * 60 * 1000UL) {
      lastReinit = now;
      if (!lcd.present()) lcd.begin(Wire, cfg.lcdAddr);
      else lcd.reinit();
    }

    // --- Tageswerte alle 15 min sichern (Flash schonen, S8)
    bool saveNow;
    {
      StateLock l;
      saveNow = g.reqSaveEnergy;
      g.reqSaveEnergy = false;
    }
    if (saveNow || now - lastEnergySave >= 15 * 60 * 1000UL) {
      lastEnergySave = now;
      saveEnergy();
    }

    // --- Stabiler Lauf: Fehlstartzähler zurücksetzen, Firmware bestätigen
    if (!g_validated && now > 60000) {
      rtcBootFails = 0;
      store::saveBootCount(g.bootCount);
      validateFirmware();
    }

    // --- Überwachung der anderen Aufgaben (S3/S6)
    if (now - lastHeapLog >= 3600 * 1000ULL) {
      lastHeapLog = now;
      uint32_t minFree;
      AppState::NetStats ns;
      int rssi;
      {
        StateLock l;
        minFree = g.minFreeHeap;
        ns = g.netStats;
        g.netStats = AppState::NetStats();
        rssi = lroundf(g.rssiAvg);
      }
      LOGI("sys", "Laufzeit %llu h, freier Speicher %u (min %u, Block %u)", static_cast<unsigned long long>(now / 3600000),
           static_cast<unsigned>(ESP.getFreeHeap()), static_cast<unsigned>(minFree),
           static_cast<unsigned>(ESP.getMaxAllocHeap()));
      LOGI("netz", "%d dBm; Shelly %u ok, %u Wdh, %u aus (Router ok %u/weg %u); EF neu %u; Web verwaist %u", rssi, ns.shellyOk,
           ns.shellyRetry, ns.shellyMiss, ns.gwOk, ns.gwMiss, ns.efAsk, ns.orphans);
      logStacks();
    }
    bool reboot = false, factory = false;
    {
      StateLock l;
      reboot = g.reqReboot;
      factory = g.reqFactory;
    }
    if (factoryPending || factory) {
      pv::UiContext c2;
      pv::renderPage(pv::PageId::FactoryReset, c2, screen);
      lcd.show(screen);
      LOGW("sys", "Werkseinstellungen");
      // Auch das Archiv und die Fernhilfe-Aufzeichnung: Sie verraten den Tagesablauf des bisherigen Haushalts
      dlog::wipeCurves();
      dlog::wipeDays();
      dlog::traceDelete();
      store::factoryReset();
      delay(1500);
      esp_restart();
    }
    if (reboot) restartNow(g.rebootWhy ? g.rebootWhy : "auf Wunsch (Knopf oder Update)", g.rebootWhy != nullptr, !g.rebootWhy);
    // Abgesicherter Modus: nach der Wartezeit selbst normal neu starten (Gerät heilt sich, wenn die
    // Ursache vorbei ist, z. B. ein vorübergehender Server- oder Netzfehler)
    if (g.safeMode && now > static_cast<uint64_t>(safeRetryMinutes()) * 60000ULL) {
      rtcBootFails = 0;
      LOGW("sys", "Abgesicherter Modus: Wartezeit vorbei, Neustart im Normalbetrieb");
      saveEnergy();  // letzte Störung (Absturzbericht) bleibt stehen
      flushCurve();
      delay(300);
      esp_restart();
    }
    // Täglicher Neustart (Einstellung „System“, Standard aus): zur gewählten vollen Stunde, 30 s danach, damit der
    // 5-Minuten-Abschnitt davor fertig ist. Vorher Tageswerte und Kurve sichern, wie bei jedem gewollten Neustart.
    // Nicht als „Letzte Störung“ eintragen. Erst nach 5 min Laufzeit (kein zweiter Neustart in derselben Minute;
    // bis 0.9.18 waren es 2 h, dadurch fiel er nach einem Update/Neustart am Abend aus), nur mit gültiger Uhr,
    // nie während Update oder Simulation.
    if (cfg.restartHour >= 0) {
      static uint64_t skippedAt = 0;  // übersprungenen Neustart nur einmal protokollieren
      time_t t = wallClock();
      struct tm tmv;
      if (t && localtime_r(&t, &tmv) && tmv.tm_hour == cfg.restartHour && tmv.tm_min == 0 && tmv.tm_sec >= 30) {
        bool simOn;
        {
          StateLock l;
          simOn = g.sim.active;
        }
        const char* skip = now <= 5 * 60 * 1000ULL ? "Gerät läuft erst seit wenigen Minuten"
                           : Update.isRunning()    ? "Update läuft"
                           : simOn                 ? "Simulation läuft"
                                                   : nullptr;
        if (!skip) {
          LOGI("sys", "Täglicher Neustart (%02d:00 Uhr eingestellt)", cfg.restartHour);
          saveEnergy();
          flushCurve();
          rtcPlanned = kPlannedMagic;
          delay(300);
          esp_restart();
        } else if (g.resetReason != kResetPlanned && (!skippedAt || ageMs(now, skippedAt) > 120000)) {  // nicht direkt nach dem eigenen Neustart
          skippedAt = now;
          LOGI("sys", "Täglicher Neustart übersprungen: %s", skip);
        }
      }
    }
    if (!g.safeMode && rtcSafeRounds && now > 6 * 3600 * 1000ULL) rtcSafeRounds = 0;  // lange stabil
    healthTick();
    if (now > 3600 * 1000ULL) {  // Neustart wegen Hängern höchstens 1x pro Stunde
      // Mit Ort des Hängers (diag::mark), damit die Fernhilfe die Ursache sieht
      char where[48], why[96];
      now = nowMs();  // frisch: die Aufgaben tragen ihr Lebenszeichen auch während dieses Durchlaufs ein
      if (ageMs(now, readStamp(g.hbNet)) > 120000) {
        diag::describe(diag::kNet, where, sizeof where);
        snprintf(why, sizeof why, "Netz-Aufgabe hängt bei: %s", where);
        restartNow(why);
      }
      if (ageMs(now, readStamp(g.hbEf)) > 10 * 60 * 1000UL) {
        diag::describe(diag::kEf, where, sizeof where);
        snprintf(why, sizeof why, "EcoFlow-Aufgabe hängt bei: %s", where);
        restartNow(why);
      }
      if (ageMs(now, readStamp(g.hbShelly)) > 10 * 60 * 1000UL) {
        diag::describe(diag::kShelly, where, sizeof where);
        snprintf(why, sizeof why, "Shelly-Aufgabe hängt bei: %s", where);
        restartNow(why);
      }
    }

    vTaskDelay(pdMS_TO_TICKS(fast ? 10 : 40));
  }
}

// ------------------------------------------------------------ setup / loop
void setup() {
  Serial.begin(115200);
  g.mtx = xSemaphoreCreateRecursiveMutex();
  logInit();

  // Fehlstarts zählen (S10): 3 Abstürze in Folge vor 60 s Laufzeit -> abgesicherter Modus
  esp_reset_reason_t rr = esp_reset_reason();
  if (rtcMagic != kRtcMagic || rr == ESP_RST_POWERON || rr == ESP_RST_BROWNOUT) {
    rtcMagic = kRtcMagic;
    rtcBootFails = 0;
    rtcSafeRounds = 0;
    rtcDark = 0;
  }
  // Neustart im Dunkeln (z. B. der tägliche um 3 Uhr): Display bleibt aus und leuchtet nicht minutenlang ins Zimmer
  g_startDark = rtcDark == kDarkMagic;
  bool crashed = rr == ESP_RST_PANIC || rr == ESP_RST_TASK_WDT || rr == ESP_RST_INT_WDT || rr == ESP_RST_WDT;
  if (crashed) rtcBootFails++;
  diag::bootCheck(crashed);  // Absturzbericht aus den Spuren der Aufgaben
  traceBoot(crashed);        // lief das ausführliche Protokoll, geht es nach dem Absturz weiter
  g.safeMode = rtcBootFails >= 3;
  if (g.safeMode && rtcBootFails == 3) rtcSafeRounds++;
  g.resetReason = static_cast<int>(rr);
  if (rr == ESP_RST_SW && rtcPlanned == kPlannedMagic) g.resetReason = kResetPlanned;
  rtcPlanned = 0;

  // Hardware zuerst, damit sofort etwas zu sehen ist
  pinMode(pins::kButton, INPUT_PULLUP);
  pinMode(pins::kBootButton, INPUT_PULLUP);
  ledcAttach(pins::kBacklightPwm, kPwmFreq, kPwmBits);
  backlightSet(g_startDark ? 0 : 40);
  ledcAttach(pins::kStatusLed, kPwmFreq, kPwmBits);
  statusLedSet(g_startDark ? 0 : 30);  // Lebenszeichen beim Start; die Anzeige-Aufgabe übernimmt nach ca. 1 s
  analogSetPinAttenuation(pins::kLdrAdc, ADC_11db);
  Wire.begin(pins::kI2cSda, pins::kI2cScl, 100000);
  Wire.setTimeOut(50);

  store::begin();
  g.bootCount = store::nextBootCount();
  pv::Settings s;
  bool had = store::loadSettings(s);
  g.cfg = s;
  // Zeitzone sofort beim Start: Die Uhr läuft über einen Software-Neustart weiter; ohne Zeitzone liefen Protokoll
  // und Tageskurve bis zum NTP-Abgleich eine Stunde falsch (bis 0.9.15 nur beim Speichern gesetzt)
  setenv("TZ", s.tz, 1);
  tzset();
  updateLogSecrets(s);
  store::loadHistory(g.history);
  if (!s.wifiSsid[0]) g.setupMode = true;

  lcd.begin(Wire, s.lcdAddr);
  {
    pv::LcdScreen sc(s.lcdRom);
    pv::renderBoot(PV_FW_VERSION, 0, sc);
    lcd.show(sc);
  }

  LOGI("sys", "PV Monitor %s, Start #%u, Grund: %s, Partition %s%s", PV_FW_VERSION, static_cast<unsigned>(g.bootCount),
       resetReasonText(g.resetReason), runningPartitionLabel(), g.safeMode ? " - ABGESICHERTER MODUS" : "");
  if (firmwareRejected())
    LOGW("update", "Letztes Update verworfen (kein sauberer Start oder in der ersten Minute ausgesteckt), es läuft wieder %s",
         PV_FW_VERSION);
  if (!had) LOGI("cfg", "Keine Einstellungen gefunden - Einrichtung nötig");
  if (!lcd.present()) LOGW("lcd", "Kein LCD am I2C-Bus gefunden");
  else LOGI("lcd", "LCD an Adresse 0x%02X", lcd.address());
  if (crashed && diag::lastCrash()[0]) {
    // Bericht stückweise (Protokollzeilen sind kurz)
    const char* p = diag::lastCrash();
    LOGW("sys", "Absturz (%s), Bericht:", resetReasonText(g.resetReason));
    for (size_t len = strlen(p); len;) {
      size_t k = len > 80 ? 80 : len;
      LOGW("sys", "  %.*s", static_cast<int>(k), p);
      p += k;
      len -= k;
    }
  }
  if (g.safeMode)
    LOGW("sys", "Abgesicherter Modus (E10): %u Abstürze in Folge; normaler Neustart in %u min", 
         static_cast<unsigned>(rtcBootFails), static_cast<unsigned>(safeRetryMinutes()));
  if (crashed || rr == ESP_RST_BROWNOUT) {
    char e[240];
    if (crashed && diag::lastCrash()[0])
      snprintf(e, sizeof e, "%s %s", resetReasonText(g.resetReason), diag::lastCrash());
    else snprintf(e, sizeof e, "Letzter Neustart: %s", resetReasonText(g.resetReason));
    saveStampedError(e);
  }

  // Watchdog: 30 s (TLS-Aufbau darf die UI-Aufgabe nie betreffen)
  esp_task_wdt_config_t wdt = {.timeout_ms = 30000, .idle_core_mask = 0, .trigger_panic = true};
  esp_task_wdt_reconfigure(&wdt);

  dlog::begin();
  xTaskCreate(uiTask, "ui", 7168, nullptr, 3, nullptr);
  xTaskCreate(logTask, "log", 6144, nullptr, 1, nullptr);
  startNetTask();
  startEcoflowTask();
  startShellyTask();
}

// Die Arduino-Aufgabe "loopTask" (8 KB Stapel) wird nach setup() nicht mehr gebraucht: beenden gibt 8 KB frei
void loop() { vTaskDelete(nullptr); }
