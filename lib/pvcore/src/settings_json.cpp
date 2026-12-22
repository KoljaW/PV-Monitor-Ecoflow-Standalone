#include "settings_json.h"

#include <cstring>

namespace pv {

bool Settings::ecoflowConfigured() const {
  if (efSn[0] == 0) return false;
  if (efMode == EcoflowMode::AppLogin) return efEmail[0] && efPassword[0];
  if (efMode == EcoflowMode::OpenApi) return efAccessKey[0] && efSecretKey[0];
  return false;
}

template <typename T>
static void clampv(T& v, T lo, T hi) {
  if (v < lo) v = lo;
  if (v > hi) v = hi;
}

void Settings::clampAll() {
  {
    const uint8_t ok[] = {0, 78, 76, 74, 68, 60, 52, 44, 34, 28, 20, 8};
    bool found = false;
    for (uint8_t v : ok) found |= v == wifiTxQdBm;
    if (!found) wifiTxQdBm = 0;
  }
  clampv<uint16_t>(openApiPollS, 5, 300);
  // EcoFlow-Server: nur ein Name unter ecoflow.com (Zugangsdaten gehen nie an fremde Server);
  // leer oder ungültig (z. B. aus einer alten Sicherung) -> Standard, sonst scheitert jede Anmeldung
  {
    static const char kDom[] = ".ecoflow.com";
    size_t n = std::strlen(efApiHost), d = sizeof kDom - 1;
    bool ok = n > d && n < sizeof efApiHost && std::strcmp(efApiHost + n - d, kDom) == 0;
    for (size_t i = 0; ok && i < n; ++i) {
      char c = efApiHost[i];
      ok = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-';
    }
    if (!ok) std::strcpy(efApiHost, "api-e.ecoflow.com");
  }
  clampv<uint16_t>(shellyPollMs, 1000, 10000);
  shellyMask &= 7;
  if (!shellyMask) shellyMask = 7;
  if (shellyKind > 2) shellyKind = 0;
  clampv<uint16_t>(calc.efOldS, 30, 600);
  clampv<uint16_t>(calc.efMissingS, 60, 3600);
  if (calc.efMissingS <= calc.efOldS) calc.efMissingS = calc.efOldS + 30;
  clampv<uint16_t>(calc.shOldS, 5, 300);
  clampv<uint16_t>(calc.shMissingS, 10, 1200);
  if (calc.shMissingS <= calc.shOldS) calc.shMissingS = calc.shOldS + 10;
  clampv<float>(calc.smoothing, 0.0f, 0.95f);
  clampv<uint16_t>(rotateS, 0, 600);
  if (rotateS > 0 && rotateS < 3) rotateS = 3;
  clampv<uint16_t>(tipThresholdW, 50, 5000);
  clampv<uint16_t>(tipMinMinutes, 1, 120);
  for (auto& r : led.rules) {
    if (static_cast<uint8_t>(r.pattern) >= kLedPatterns) r.pattern = LedPattern::Off;
    clampv<uint8_t>(r.prio, 1, 99);
  }
  clampv<uint8_t>(led.maxPct, 1, 100);
  clampv<uint8_t>(led.dimPct, 1, 100);
  clampv<uint16_t>(led.exportW, 1, 20000);
  clampv<uint16_t>(led.sunW, 1, 20000);
  clampv<uint16_t>(led.houseHighW, 1, 20000);
  clampv<uint8_t>(led.socLowPct, 1, 99);
  clampv<uint8_t>(led.socFullPct, 50, 100);
  clampv<uint16_t>(led.importOnW, 1, 5000);
  if (led.importOffW > led.importOnW) led.importOffW = led.importOnW;
  clampv<uint16_t>(pageTiming.msgOnS, 1, 120);
  clampv<uint16_t>(pageTiming.msgOffS, 0, 120);
  clampv<uint16_t>(pageTiming.tipAltS, 3, 600);
  if (pageTiming.manualReturnS) clampv<uint16_t>(pageTiming.manualReturnS, 10, 3600);  // 0 = anhalten
  clampv<uint8_t>(bright.minPct, 1, 100);
  clampv<uint8_t>(bright.maxPct, 1, 100);
  if (bright.maxPct < bright.minPct) bright.maxPct = bright.minPct;
  clampv<uint8_t>(bright.fallbackPct, 5, 100);
  clampv<float>(bright.luxLow, 0.1f, 5000.0f);
  clampv<float>(bright.luxHigh, 1.0f, 50000.0f);
  clampv<float>(bright.darkLux, 0.0f, 100.0f);
  clampv<uint16_t>(bright.darkDelayS, 5, 3600);
  clampv<float>(bright.lightLux, 0.0f, 200.0f);
  if (bright.lightLux < bright.darkLux) bright.lightLux = bright.darkLux;
  clampv<uint16_t>(bright.lightDelayS, 0, 600);
  clampv<float>(bright.filterS, 0.0f, 60.0f);
  clampv<uint8_t>(bright.rampPctS, 1, 100);
  clampv<uint8_t>(bright.stepPct, 0, 30);
  clampv<uint8_t>(bright.wakePct, 1, 100);
  clampv<uint16_t>(bright.wakeS, 5, 600);
  clampv<float>(bright.ldrR10, 1000.0f, 200000.0f);
  clampv<float>(bright.ldrGamma, 0.3f, 1.5f);
  clampv<float>(bright.fixedR, 1000.0f, 100000.0f);
  clampv<uint8_t>(bright.ldrAssist, 0, 2);
  clampv<float>(bright.pullR, 15000.0f, 150000.0f);
  if (static_cast<uint8_t>(shellyGen) > 2) shellyGen = ShellyGenPref::Auto;
  clampv<uint8_t>(led.nightPct, 0, 30);
  if (lcdAddr && !((lcdAddr >= 0x20 && lcdAddr <= 0x27) || (lcdAddr >= 0x38 && lcdAddr <= 0x3F))) lcdAddr = 0;
  if (pageCount > kPageSlots) pageCount = kPageSlots;
  pageCount = static_cast<uint8_t>(normalizePageOrder(pageOrder, pageCount));
  clampv<uint16_t>(nightStartMin, 0, 1439);
  if (restartHour < -1 || restartHour > 23) restartHour = -1;
  clampv<uint16_t>(nightEndMin, 0, 1439);
  if (static_cast<uint8_t>(efMode) > 2) efMode = EcoflowMode::Off;
  if (static_cast<uint8_t>(calc.gridSource) > 2) calc.gridSource = GridSource::Auto;
  if (static_cast<uint8_t>(calc.houseMode) > 2) calc.houseMode = HouseMode::Auto;
  if (buttonDouble > 3) buttonDouble = 1;
  if (static_cast<uint8_t>(lcdRom) > 1) lcdRom = LcdRom::A00;
  if (lcdColor > 4) lcdColor = 0;
  // Hostname: nur a-z, 0-9 und '-' (mDNS)
  for (char* p = hostname; *p; ++p) {
    if (*p >= 'A' && *p <= 'Z') *p = static_cast<char>(*p + 32);
    if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '-')) *p = '-';
  }
  if (!hostname[0]) std::strcpy(hostname, "pvmonitor");
  // Leer = Standard: ohne Zeitzone liefe die Uhr falsch, ohne Zeitserver gäbe es keine Uhrzeit (Tageswerte, Kurve)
  if (!tz[0]) std::strcpy(tz, Settings().tz);
  if (!ntpServer[0]) std::strcpy(ntpServer, Settings().ntpServer);
}

void settingsToJson(const Settings& s, JsonObject o) {
  o["version"] = s.version;
  JsonObject w = o["wifi"].to<JsonObject>();
  w["ssid"] = s.wifiSsid;
  w["txQdBm"] = s.wifiTxQdBm;
  w["passwordSet"] = s.wifiPass[0] != 0;

  o["webPasswordSet"] = s.hasWebPassword();

  JsonObject e = o["ecoflow"].to<JsonObject>();
  e["mode"] = static_cast<int>(s.efMode);
  e["sn"] = s.efSn;
  e["host"] = s.efApiHost;
  e["pollS"] = s.openApiPollS;
  e["consent"] = s.consentGiven;
  e["emailSet"] = s.efEmail[0] != 0;
  e["passwordSet"] = s.efPassword[0] != 0;
  e["accessKeySet"] = s.efAccessKey[0] != 0;
  e["secretKeySet"] = s.efSecretKey[0] != 0;

  JsonObject sh = o["shelly"].to<JsonObject>();
  sh["enabled"] = s.shellyEnabled;
  sh["host"] = s.shellyHost;
  sh["user"] = s.shellyUser;
  sh["passwordSet"] = s.shellyPass[0] != 0;
  sh["pollMs"] = s.shellyPollMs;
  sh["gen"] = static_cast<int>(s.shellyGen);
  sh["mask"] = s.shellyMask;
  sh["kind"] = s.shellyKind;

  JsonObject c = o["calc"].to<JsonObject>();
  c["gridSource"] = static_cast<int>(s.calc.gridSource);
  c["houseMode"] = static_cast<int>(s.calc.houseMode);
  c["invertShelly"] = s.calc.invertShelly;
  c["invertBattery"] = s.calc.invertBattery;
  c["invertStream"] = s.calc.invertStream;
  c["invertEfGrid"] = s.calc.invertEfGrid;
  c["efOldS"] = s.calc.efOldS;
  c["efMissingS"] = s.calc.efMissingS;
  c["shOldS"] = s.calc.shOldS;
  c["shMissingS"] = s.calc.shMissingS;
  c["smoothing"] = s.calc.smoothing;
  c["schukoInHouse"] = s.calc.schukoInHouse;

  JsonObject d = o["display"].to<JsonObject>();
  d["rom"] = static_cast<int>(s.lcdRom);
  d["addr"] = s.lcdAddr;
  JsonArray po = d["order"].to<JsonArray>();
  for (int i = 0; i < s.pageCount && i < kPageSlots; ++i) po.add(s.pageOrder[i]);
  d["rotateS"] = s.rotateS;
  d["showBattPower"] = s.showBattPower;
  d["bigSkipIdle"] = s.bigSkipIdle;
  d["buttonDouble"] = s.buttonDouble;
  d["tipThresholdW"] = s.tipThresholdW;
  d["tipMinMinutes"] = s.tipMinMinutes;
  d["msgOnS"] = s.pageTiming.msgOnS;
  d["msgOffS"] = s.pageTiming.msgOffS;
  d["tipAltS"] = s.pageTiming.tipAltS;
  d["manualReturnS"] = s.pageTiming.manualReturnS;
  d["webPageNav"] = s.webPageNav;
  d["webPageWake"] = s.webPageWake;
  d["webPageAll"] = s.webPageAll;
  d["lcdColor"] = s.lcdColor;

  JsonObject l = o["led"].to<JsonObject>();
  JsonArray lr = l["rules"].to<JsonArray>();
  for (const auto& r : s.led.rules) {
    JsonArray e = lr.add<JsonArray>();
    e.add(static_cast<int>(r.pattern));
    e.add(r.prio);
  }
  l["maxPct"] = s.led.maxPct;
  l["dimPct"] = s.led.dimPct;
  l["exportW"] = s.led.exportW;
  l["sunW"] = s.led.sunW;
  l["houseHighW"] = s.led.houseHighW;
  l["socLowPct"] = s.led.socLowPct;
  l["socFullPct"] = s.led.socFullPct;
  l["followDisplay"] = s.led.followDisplay;
  l["nightPct"] = s.led.nightPct;
  l["nightPattern"] = s.led.nightPattern;
  l["importOnW"] = s.led.importOnW;
  l["importOffW"] = s.led.importOffW;

  JsonObject b = o["bright"].to<JsonObject>();
  b["minPct"] = s.bright.minPct;
  b["maxPct"] = s.bright.maxPct;
  b["luxLow"] = s.bright.luxLow;
  b["luxHigh"] = s.bright.luxHigh;
  b["darkLux"] = s.bright.darkLux;
  b["darkDelayS"] = s.bright.darkDelayS;
  b["fallbackPct"] = s.bright.fallbackPct;
  b["sensorInverted"] = s.bright.sensorInverted;
  b["sensorEnabled"] = s.bright.sensorEnabled;
  b["lightLux"] = s.bright.lightLux;
  b["lightDelayS"] = s.bright.lightDelayS;
  b["filterS"] = s.bright.filterS;
  b["rampPctS"] = s.bright.rampPctS;
  b["stepPct"] = s.bright.stepPct;
  b["wakePct"] = s.bright.wakePct;
  b["wakeS"] = s.bright.wakeS;
  b["ldrR10"] = s.bright.ldrR10;
  b["ldrGamma"] = s.bright.ldrGamma;
  b["fixedR"] = s.bright.fixedR;
  b["ldrAssist"] = s.bright.ldrAssist;
  b["pullR"] = s.bright.pullR;
  b["nightEnabled"] = s.nightEnabled;
  b["nightStartMin"] = s.nightStartMin;
  b["nightEndMin"] = s.nightEndMin;

  JsonObject y = o["system"].to<JsonObject>();
  y["tz"] = s.tz;
  y["ntp"] = s.ntpServer;
  y["restartHour"] = s.restartHour;
  y["hostname"] = s.hostname;
}

namespace {
void setStr(JsonVariantConst v, char* dst, size_t cap) {
  if (!v.is<const char*>()) return;
  const char* src = v.as<const char*>();
  std::strncpy(dst, src, cap - 1);
  dst[cap - 1] = 0;
}
// Geheimnis: nur nicht-leere Werte übernehmen; "\x01clear" löscht
bool setSecret(JsonVariantConst v, char* dst, size_t cap) {
  if (!v.is<const char*>()) return false;
  const char* src = v.as<const char*>();
  if (!src[0]) return false;
  if (std::strcmp(src, "\x01clear") == 0) {
    bool ch = dst[0] != 0;
    std::memset(dst, 0, cap);
    return ch;
  }
  if (std::strlen(src) >= cap) return false;  // zu lang: ablehnen statt abschneiden
  bool changed = std::strcmp(dst, src) != 0;
  std::memset(dst, 0, cap);
  std::strncpy(dst, src, cap - 1);
  return changed;
}
template <typename T>
void setNum(JsonVariantConst v, T& dst) {
  if (v.is<float>() || v.is<long>()) dst = v.as<T>();
}
void setBool(JsonVariantConst v, bool& dst) {
  if (v.is<bool>()) dst = v.as<bool>();
}
template <typename E>
void setEnum(JsonVariantConst v, E& dst) {
  if (v.is<int>()) dst = static_cast<E>(v.as<int>());
}
}  // namespace

// Bis 0.9.24 gab es „Großanzeige im Wechsel“ (Platz 2) mit einer Auswahl von Werten. An ihre Stelle treten die einzelnen
// Großansichten, damit jede Seite genau einen Wert zeigt.
static void expandOldBigPage(Settings& s, int mask) {
  uint8_t out[kPageSlots];
  int n = 0;
  auto add = [&](uint8_t c) {
    for (int i = 0; i < n; ++i)
      if (out[i] == c) return;
    if (n < kPageSlots) out[n++] = c;
  };
  for (int i = 0; i < s.pageCount && i < kPageSlots; ++i) {
    if (s.pageOrder[i] != kSlotBigCycleOld) add(s.pageOrder[i]);
    else
      for (int f = 0; f < 13; ++f)
        if (mask & (1 << f)) add(static_cast<uint8_t>(kSlotBig0 + f));
  }
  std::memcpy(s.pageOrder, out, sizeof out);
  s.pageCount = static_cast<uint8_t>(n);
}

bool settingsFromJson(JsonObjectConst o, Settings& s, bool allowSecrets) {
  bool credChanged = false;
  JsonObjectConst w = o["wifi"];
  if (!w.isNull()) {
    setStr(w["ssid"], s.wifiSsid, sizeof s.wifiSsid);
    setNum(w["txQdBm"], s.wifiTxQdBm);
    if (allowSecrets) setSecret(w["password"], s.wifiPass, sizeof s.wifiPass);
  }
  JsonObjectConst e = o["ecoflow"];
  if (!e.isNull()) {
    EcoflowMode before = s.efMode;
    char snBefore[sizeof s.efSn];
    std::memcpy(snBefore, s.efSn, sizeof snBefore);
    setEnum(e["mode"], s.efMode);
    setStr(e["sn"], s.efSn, sizeof s.efSn);
    for (char* p = s.efSn; *p; ++p)  // Seriennummer: Großbuchstaben, ohne Leerzeichen
      if (*p >= 'a' && *p <= 'z') *p = static_cast<char>(*p - 32);
    setStr(e["host"], s.efApiHost, sizeof s.efApiHost);
    setNum(e["pollS"], s.openApiPollS);
    setBool(e["consent"], s.consentGiven);
    if (allowSecrets) {
      credChanged |= setSecret(e["email"], s.efEmail, sizeof s.efEmail);
      credChanged |= setSecret(e["password"], s.efPassword, sizeof s.efPassword);
      credChanged |= setSecret(e["accessKey"], s.efAccessKey, sizeof s.efAccessKey);
      credChanged |= setSecret(e["secretKey"], s.efSecretKey, sizeof s.efSecretKey);
    }
    if (before != s.efMode || std::strcmp(snBefore, s.efSn) != 0) credChanged = true;
  }
  JsonObjectConst sh = o["shelly"];
  if (!sh.isNull()) {
    setBool(sh["enabled"], s.shellyEnabled);
    setStr(sh["host"], s.shellyHost, sizeof s.shellyHost);
    setStr(sh["user"], s.shellyUser, sizeof s.shellyUser);
    if (allowSecrets) setSecret(sh["password"], s.shellyPass, sizeof s.shellyPass);
    setNum(sh["pollMs"], s.shellyPollMs);
    setEnum(sh["gen"], s.shellyGen);
    setNum(sh["mask"], s.shellyMask);
    setNum(sh["kind"], s.shellyKind);
  }
  JsonObjectConst c = o["calc"];
  if (!c.isNull()) {
    setEnum(c["gridSource"], s.calc.gridSource);
    setEnum(c["houseMode"], s.calc.houseMode);
    setBool(c["invertShelly"], s.calc.invertShelly);
    setBool(c["invertBattery"], s.calc.invertBattery);
    setBool(c["invertStream"], s.calc.invertStream);
    setBool(c["invertEfGrid"], s.calc.invertEfGrid);
    setNum(c["efOldS"], s.calc.efOldS);
    setNum(c["efMissingS"], s.calc.efMissingS);
    setNum(c["shOldS"], s.calc.shOldS);
    setNum(c["shMissingS"], s.calc.shMissingS);
    setNum(c["smoothing"], s.calc.smoothing);
    setBool(c["schukoInHouse"], s.calc.schukoInHouse);
  }
  JsonObjectConst d = o["display"];
  if (!d.isNull()) {
    setEnum(d["rom"], s.lcdRom);
    setNum(d["addr"], s.lcdAddr);
    if (d["order"].is<JsonArrayConst>()) {
      int n = 0;
      for (JsonVariantConst v : d["order"].as<JsonArrayConst>()) {
        if (n >= kPageSlots) break;
        if (v.is<int>()) {
          int c = v.as<int>();
          if (c >= 0 && c < 256) s.pageOrder[n++] = static_cast<uint8_t>(c);
        }
      }
      s.pageCount = static_cast<uint8_t>(n);
    } else if (d["pagesMask"].is<int>()) {  // alte Einstellung (bis 0.9.12): Bit je Seite, Reihenfolge fest
      int m = d["pagesMask"].as<int>() | 1, n = 0;
      for (int i = 0; i < 5; ++i)
        if (m & (1 << i)) s.pageOrder[n++] = static_cast<uint8_t>(i);
      s.pageCount = static_cast<uint8_t>(n);
    }
    setNum(d["rotateS"], s.rotateS);
    setBool(d["showBattPower"], s.showBattPower);
    if (d["bigMask"].is<int>()) expandOldBigPage(s, d["bigMask"].as<int>());
    setBool(d["bigSkipIdle"], s.bigSkipIdle);
    setNum(d["buttonDouble"], s.buttonDouble);
    setNum(d["tipThresholdW"], s.tipThresholdW);
    setNum(d["tipMinMinutes"], s.tipMinMinutes);
    setNum(d["msgOnS"], s.pageTiming.msgOnS);
    setNum(d["msgOffS"], s.pageTiming.msgOffS);
    setNum(d["tipAltS"], s.pageTiming.tipAltS);
    setNum(d["manualReturnS"], s.pageTiming.manualReturnS);
    setBool(d["webPageNav"], s.webPageNav);
    setBool(d["webPageWake"], s.webPageWake);
    setBool(d["webPageAll"], s.webPageAll);
    setNum(d["lcdColor"], s.lcdColor);
  }
  JsonObjectConst l = o["led"];
  if (!l.isNull()) {
    JsonArrayConst lr = l["rules"];
    if (!lr.isNull()) {
      int i = 0;
      for (JsonVariantConst e : lr) {
        if (i >= kLedConds) break;
        setEnum(e[0], s.led.rules[i].pattern);
        setNum(e[1], s.led.rules[i].prio);
        ++i;
      }
    } else if (l["mode"].is<int>()) {
      // Einstellungen aus 0.9.0/0.9.1 (eine Bedeutung + Störungsblitz) übernehmen
      for (auto& r : s.led.rules) r.pattern = LedPattern::Off;
      int mode = l["mode"].as<int>();
      bool faultBlink = l["faultBlink"].is<bool>() ? l["faultBlink"].as<bool>() : true;
      LedCond c = LedCond::Count;
      if (mode == 1) c = LedCond::Tip;
      else if (mode == 2) c = LedCond::Import;
      else if (mode == 3) c = LedCond::Charging;
      if (c != LedCond::Count) s.led.rules[static_cast<int>(c)].pattern = LedPattern::On;
      if (faultBlink || mode == 4) s.led.rules[static_cast<int>(LedCond::Fault)].pattern = LedPattern::Flash;
    }
    setNum(l["maxPct"], s.led.maxPct);
    setNum(l["dimPct"], s.led.dimPct);
    setNum(l["exportW"], s.led.exportW);
    setNum(l["sunW"], s.led.sunW);
    setNum(l["houseHighW"], s.led.houseHighW);
    setNum(l["socLowPct"], s.led.socLowPct);
    setNum(l["socFullPct"], s.led.socFullPct);
    setBool(l["followDisplay"], s.led.followDisplay);
    setNum(l["nightPct"], s.led.nightPct);
    setBool(l["nightPattern"], s.led.nightPattern);
    setNum(l["importOnW"], s.led.importOnW);
    setNum(l["importOffW"], s.led.importOffW);
  }
  JsonObjectConst b = o["bright"];
  if (!b.isNull()) {
    setNum(b["minPct"], s.bright.minPct);
    setNum(b["maxPct"], s.bright.maxPct);
    setNum(b["luxLow"], s.bright.luxLow);
    setNum(b["luxHigh"], s.bright.luxHigh);
    setNum(b["darkLux"], s.bright.darkLux);
    setNum(b["darkDelayS"], s.bright.darkDelayS);
    setNum(b["fallbackPct"], s.bright.fallbackPct);
    setBool(b["sensorInverted"], s.bright.sensorInverted);
    setBool(b["sensorEnabled"], s.bright.sensorEnabled);
    setNum(b["lightLux"], s.bright.lightLux);
    setNum(b["lightDelayS"], s.bright.lightDelayS);
    setNum(b["filterS"], s.bright.filterS);
    setNum(b["rampPctS"], s.bright.rampPctS);
    setNum(b["stepPct"], s.bright.stepPct);
    setNum(b["wakePct"], s.bright.wakePct);
    setNum(b["wakeS"], s.bright.wakeS);
    setNum(b["ldrR10"], s.bright.ldrR10);
    setNum(b["ldrGamma"], s.bright.ldrGamma);
    setNum(b["fixedR"], s.bright.fixedR);
    setNum(b["ldrAssist"], s.bright.ldrAssist);
    setNum(b["pullR"], s.bright.pullR);
    setBool(b["nightEnabled"], s.nightEnabled);
    setNum(b["nightStartMin"], s.nightStartMin);
    setNum(b["nightEndMin"], s.nightEndMin);
  }
  JsonObjectConst y = o["system"];
  if (!y.isNull()) {
    setStr(y["tz"], s.tz, sizeof s.tz);
    setStr(y["ntp"], s.ntpServer, sizeof s.ntpServer);
    if (y["restartHour"].is<long>()) {  // erst als int lesen: int8_t würde große Werte zu 0 (= Mitternacht) machen
      long h = y["restartHour"].as<long>();
      s.restartHour = static_cast<int8_t>(h >= -1 && h <= 23 ? h : -1);
    }
    setStr(y["hostname"], s.hostname, sizeof s.hostname);
  }
  s.clampAll();
  return credChanged;
}

}  // namespace pv
