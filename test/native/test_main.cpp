// PC-Tests der Kernlogik (lib/pvcore). Start: test/native/run_tests.sh
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <ctime>
#include <string>

#include "api_parsers.h"
#include "brightness.h"
#include "calc.h"
#include "control.h"
#include "timeutil.h"
#include "ecoflow_proto.h"
#include "datalog.h"
#include "energy.h"
#include "fixtures/stream_fixture.h"
#include "fixtures/real_bk11.h"
#include "lcd_screen.h"
#include "pages.h"
#include "pb_reader.h"
#include "send_buffer.h"
#include "hotspot.h"
#include "settings_json.h"
#include "status_led.h"
#include "simulator.h"
#include "sha256.h"
#include "tinytest.h"

using namespace pv;

static std::string row(const LcdScreen& s, int r) {
  char b[21];
  s.rowDebug(r, b);
  return b;
}

// ----------------------------------------------------------------- Protobuf
// alte Seitenwahl (Bit je Seite, feste Reihenfolge) als Seitenfolge
static void configureMask(PageRotator& r, int mask, uint16_t rotS) {
  uint8_t o[kPageSlots];
  int n = 0;
  for (int i = 0; i < 5; ++i)
    if ((mask | 1) & (1 << i)) o[n++] = static_cast<uint8_t>(i);
  r.configure(o, n, rotS);
}

TEST(pb_reader_varint_and_truncation) {
  const uint8_t ok[] = {0x08, 0x96, 0x01, 0x12, 0x02, 'h', 'i'};
  PbReader r(ok, sizeof ok);
  PbField f;
  CHECK(r.next(f));
  CHECK(f.number == 1 && f.varint == 150);
  CHECK(r.next(f));
  CHECK(f.number == 2 && f.len == 2 && f.data[0] == 'h');
  CHECK(!r.next(f));
  CHECK(r.ok());
  const uint8_t bad[] = {0x12, 0x05, 'h', 'i'};  // Länge zeigt über das Ende
  PbReader r2(bad, sizeof bad);
  CHECK(!r2.next(f));
  CHECK(!r2.ok());
}

TEST(ecoflow_display_property_with_xor) {
  EcoflowParseResult res;
  parseEcoflowPayload(kStreamDisplayXor, sizeof kStreamDisplayXor, res);
  CHECK(!res.malformed);
  CHECK(res.frames == 1 && res.knownFrames == 1);
  float v;
  CHECK(res.has(Field::EfPvSum, &v));
  CHECK_NEAR(v, 142.0, 0.01);
  CHECK(res.has(Field::EfCmsBattSoc, &v));
  CHECK_NEAR(v, 8.0, 0.01);
  CHECK(res.has(Field::EfBattPower, &v));
  CHECK_NEAR(v, 30.7246, 0.001);
  CHECK(res.has(Field::EfChgDsgState, &v));
  CHECK_NEAR(v, 2, 0);
  CHECK(res.has(Field::EfGridConn, &v));
  CHECK_NEAR(v, 108.2754, 0.001);
  CHECK(res.has(Field::EfSysLoad, &v));
  CHECK_NEAR(v, 111.2754, 0.001);
  CHECK(res.has(Field::EfPv2, &v));
  CHECK_NEAR(v, 72.065, 0.001);
  CHECK(res.has(Field::EfPv3, &v));
  CHECK(res.has(Field::EfMasterState, &v));
  CHECK_NEAR(v, 1, 0);
}

// ----------------------------------------------------------------- echte Mitschnitte (BK11)
TEST(real_bk11_all_captures_parse) {
  for (const auto& c : kBk11SlaveCaptures) {
    EcoflowParseResult res;
    parseEcoflowPayload(c.data, c.len, res);
    CHECK(!res.malformed);
    CHECK(res.frames >= 1);
    CHECK(res.knownFrames + res.unknownFrames == res.frames);  // 32/2 und 254/22 werden still verworfen
  }
}

TEST(real_bk11_values_and_slave_detection) {
  EcoflowParseResult res;
  parseEcoflowPayload(kBk11Slave_1797702168_1, sizeof kBk11Slave_1797702168_1, res);  // 32/2, 32/50, 254/22, 254/21
  CHECK(res.frames == 4);
  CHECK(res.knownFrames == 2);
  float v;
  CHECK(res.has(Field::EfBmsBattSoc, &v));
  CHECK_NEAR(v, 26, 0.01);
  CHECK(res.has(Field::EfPackSoc, &v));
  CHECK_NEAR(v, 25, 0.01);
  CHECK(res.has(Field::EfCmsBattSoc, &v));
  CHECK_NEAR(v, 0, 0.01);
  CHECK(res.has(Field::EfMasterState, &v));
  CHECK_NEAR(v, 2, 0.01);
  CHECK(res.has(Field::EfDeviceCount, &v));
  CHECK_NEAR(v, 2, 0.01);
  CHECK(res.has(Field::EfWifiRssi, &v));
  CHECK_NEAR(v, -43, 0.01);
  CHECK(res.has(Field::EfPvSum, &v));
  CHECK_NEAR(v, 0, 0.01);

  DataStore ds;
  for (int i = 0; i < res.count; ++i) ds.set(res.updates[i].field, res.updates[i].value, 1000, 1700000000);
  CalcSettings s;
  Calculator calc;
  Model m = calc.compute(ds, s, 2000, 1);
  CHECK(m.efSlave);
  CHECK_NEAR(m.soc.w, 26, 0.01);               // eigener Akku statt System-0 %
  CHECK(m.sun.fresh == Fresh::Missing);        // Systemwerte eines Nebengeräts nicht als "0 W" zeigen
  CHECK(m.house.fresh == Fresh::Missing);
  CHECK(m.battPower.fresh == Fresh::Missing);
  CHECK(primaryMessage(1u << E_SLAVE) == E_SLAVE);
}

TEST(real_bk11_main_device) {
  for (const auto& c : kBk11MainCaptures) {
    EcoflowParseResult res;
    parseEcoflowPayload(c.data, c.len, res);
    CHECK(!res.malformed);
    CHECK(res.knownFrames + res.unknownFrames == res.frames);  // auch 53/77 wird still verworfen
  }
  EcoflowParseResult res;
  parseEcoflowPayload(kBk11Main_1797704688_1, sizeof kBk11Main_1797704688_1, res);
  float v;
  CHECK(res.has(Field::EfMasterState, &v));
  CHECK_NEAR(v, 1, 0.01);  // Hauptgerät
  CHECK(res.has(Field::EfCmsBattSoc, &v));
  CHECK_NEAR(v, 26, 0.01);  // System-Akkustand beim Hauptgerät gefüllt
  CHECK(res.has(Field::EfSysGridConn, &v));
  CHECK(v == 0.0f && !std::signbit(v));  // kam als 0x80000001 (-1,4e-45) -> sauber 0

  DataStore ds;
  for (int i = 0; i < res.count; ++i) ds.set(res.updates[i].field, res.updates[i].value, 1000, 1700000000);
  CalcSettings s;
  Calculator calc;
  Model m = calc.compute(ds, s, 2000, 1);
  CHECK(!m.efSlave);
  CHECK_NEAR(m.soc.w, 26, 0.01);
  CHECK(m.sun.shown());  // Systemwerte des Hauptgeräts werden angezeigt (hier 0 W, keine PV)
  CHECK_NEAR(m.sun.w, 0, 0.01);
  CHECK(m.stream.shown());
  CHECK(!std::signbit(m.stream.w));  // nie "nimmt 0 W"
}

TEST(soc_does_not_flap_between_242_and_heartbeat) {
  DataStore ds;
  CalcSettings s;
  Calculator calc;
  for (int k = 0; k < 2; ++k) {  // beide Reihenfolgen der Rahmen
    for (const auto& c : kBk11SlaveCaptures) {
      EcoflowParseResult res;
      parseEcoflowPayload(c.data, c.len, res);
      for (int i = 0; i < res.count; ++i) ds.set(res.updates[i].field, res.updates[i].value, 1000, 1700000000);
      Model m = calc.compute(ds, s, 2000, 1);
      if (m.soc.shown()) CHECK_NEAR(m.soc.w, 26, 0.01);
    }
  }
}

TEST(ecoflow_truncated_payload_rejected_entirely) {
  for (size_t cut = 1; cut < sizeof kStreamDisplayXor; ++cut) {
    EcoflowParseResult res;
    parseEcoflowPayload(kStreamDisplayXor, cut, res);
    // Abgeschnitten: entweder als kaputt erkannt oder (falls an Feldgrenze) ohne falsche Werte
    if (!res.malformed) {
      float v;
      if (res.has(Field::EfPvSum, &v)) CHECK_NEAR(v, 142.0, 0.01);
    } else {
      CHECK(res.count == 0);
    }
  }
}

TEST(ecoflow_random_garbage_never_crashes) {
  std::srand(42);
  uint8_t buf[512];
  for (int i = 0; i < 20000; ++i) {
    size_t n = 1 + std::rand() % sizeof buf;
    for (size_t k = 0; k < n; ++k) buf[k] = static_cast<uint8_t>(std::rand());
    EcoflowParseResult res;
    parseEcoflowPayload(buf, n, res);
    for (int k = 0; k < res.count; ++k) CHECK(std::isfinite(res.updates[k].value));
  }
  // zusätzlich: Bitfehler in der echten Struktur
  uint8_t m[sizeof kStreamDisplayXor];
  for (size_t pos = 0; pos < sizeof m; ++pos) {
    std::memcpy(m, kStreamDisplayXor, sizeof m);
    m[pos] ^= 0x5A;
    EcoflowParseResult res;
    parseEcoflowPayload(m, sizeof m, res);
  }
}

TEST(latest_quotas_request_is_get_only) {
  uint8_t buf[64];
  size_t n = buildLatestQuotasRequest(buf, sizeof buf, 4242);
  CHECK(n > 0);
  PbReader r(buf, n);
  PbField f;
  CHECK(r.next(f));
  CHECK(f.number == 1 && f.type == WireType::LengthDelimited);
  PbReader h(f.data, f.len);
  PbField g;
  int src = -1, dest = -1, seq = -1;
  bool hasPdata = false, hasCmd = false;
  while (h.next(g)) {
    if (g.number == 2) src = g.asInt32();
    if (g.number == 3) dest = g.asInt32();
    if (g.number == 14) seq = g.asInt32();
    if (g.number == 1) hasPdata = true;
    if (g.number == 8 || g.number == 9) hasCmd = true;
  }
  CHECK(src == 32 && dest == 32 && seq == 4242);
  CHECK(!hasPdata);  // keine Nutzdaten -> kein Stellbefehl möglich
  CHECK(!hasCmd);
  CHECK(buildLatestQuotasRequest(buf, 4, 1) == 0);
}

// ----------------------------------------------------------------- Rechnen
static void feedFixture(DataStore& ds, uint64_t now, time_t epoch) {
  EcoflowParseResult res;
  parseEcoflowPayload(kStreamDisplayXor, sizeof kStreamDisplayXor, res);
  for (int i = 0; i < res.count; ++i) ds.set(res.updates[i].field, res.updates[i].value, now, epoch);
}

TEST(calc_signs_from_reference_data) {
  DataStore ds;
  feedFixture(ds, 1000, 1700000000);
  CalcSettings s;
  s.smoothing = 0;
  Calculator c;
  Model m = c.compute(ds, s, 2000, 1);
  CHECK(m.sun.fresh == Fresh::Ok);
  CHECK_NEAR(m.sun.w, 142, 0.5);
  CHECK(m.battDir == BattDir::Charging);
  CHECK(m.battPower.w > 0);
  CHECK_NEAR(m.soc.w, 8, 0.01);
  CHECK_NEAR(m.stream.w, 108.3, 0.1);
  // Ohne Shelly: Netz von EcoFlow, Haus von EcoFlow
  CHECK(m.grid.origin == Origin::Ecoflow);
  CHECK_NEAR(m.house.w, 111.3, 0.1);
  CHECK(!m.efSlave);
}

TEST(calc_grid_prefers_fresh_shelly_and_house_calculated) {
  DataStore ds;
  feedFixture(ds, 1000, 1700000000);
  ds.set(Field::ShellyGrid, -250, 5000, 1700000004);  // Einspeisung
  CalcSettings s;
  s.smoothing = 0;
  s.houseMode = HouseMode::Calculated;
  Calculator c;
  Model m = c.compute(ds, s, 6000, 1);
  CHECK(m.grid.origin == Origin::Shelly);
  CHECK_NEAR(m.grid.w, -250, 0.01);
  // Haus = Netz + Stream = -250 + 108 = -142 -> unplausibel -> nicht anzeigen
  CHECK(m.house.fresh == Fresh::Missing);
  ds.set(Field::ShellyGrid, 40, 7000, 1700000006);
  m = c.compute(ds, s, 7000, 1);
  CHECK_NEAR(m.house.w, 148.3, 0.1);
  CHECK(m.house.origin == Origin::Calculated);
  // Leicht negativ (Zeitversatz) -> 0
  ds.set(Field::ShellyGrid, -120, 8000, 1700000007);
  m = c.compute(ds, s, 8000, 1);
  CHECK(m.house.shown());
  CHECK_NEAR(m.house.w, 0, 0.01);
  // Shelly falsch herum eingebaut -> Umkehrung
  s.invertShelly = true;
  m = c.compute(ds, s, 8000, 1);
  CHECK_NEAR(m.grid.w, 120, 0.01);
}

TEST(calc_staleness_levels) {
  DataStore ds;
  feedFixture(ds, 0, 1700000000);
  CalcSettings s;
  Calculator c;
  CHECK(c.compute(ds, s, 89000, 1).sun.fresh == Fresh::Ok);
  CHECK(c.compute(ds, s, 91000, 1).sun.fresh == Fresh::Old);
  Model m = c.compute(ds, s, 301000, 1);
  CHECK(m.sun.fresh == Fresh::Missing);
  CHECK(m.sun.lastEpoch == 1700000000);
  ds.set(Field::ShellyGrid, 100, 301000, 1700000300);
  s.gridSource = GridSource::ShellyOnly;
  CHECK(c.compute(ds, s, 316500, 1).grid.fresh == Fresh::Old);     // > 15 s
  CHECK(c.compute(ds, s, 362000, 1).grid.fresh == Fresh::Missing); // > 60 s
}

TEST(calc_soc_fallback_when_cms_zero) {
  DataStore ds;
  ds.set(Field::EfCmsBattSoc, 0, 0, 0);
  ds.set(Field::EfBmsBattSoc, 55, 0, 0);
  CalcSettings s;
  Calculator c;
  CHECK_NEAR(c.compute(ds, s, 1000, 1).soc.w, 55, 0.01);
}

TEST(calc_stream_uses_system_sum_on_master_of_group) {
  DataStore ds;
  CalcSettings s;
  s.smoothing = 0;
  Calculator c;
  ds.set(Field::EfGridConn, 200, 0, 0);
  ds.set(Field::EfSysGridConn, 500, 0, 0);
  CHECK_NEAR(c.compute(ds, s, 1000, 1).stream.w, 200, 0.01);  // Einzelgerät: 616
  ds.set(Field::EfDeviceCount, 2, 0, 0);
  ds.set(Field::EfMasterState, 1, 0, 0);
  CHECK_NEAR(c.compute(ds, s, 1000, 1).stream.w, 500, 0.01);  // Hauptgerät im Verbund: Summe 992
}

TEST(calc_smoothing_and_jump) {
  DataStore ds;
  CalcSettings s;
  s.smoothing = 0.5f;
  Calculator c;
  ds.set(Field::EfPvSum, 100, 0, 0);
  c.compute(ds, s, 0, 1);
  ds.set(Field::EfPvSum, 140, 1000, 0);
  CHECK_NEAR(c.compute(ds, s, 1000, 1).sun.w, 120, 0.01);
  ds.set(Field::EfPvSum, 2000, 2000, 0);  // großer Sprung -> sofort
  CHECK_NEAR(c.compute(ds, s, 2000, 1).sun.w, 2000, 0.01);
}

// ----------------------------------------------------------------- Status-LED
TEST(status_led_matrix_patterns_priority_dimming) {
  LedSettings s;
  StatusLed led;
  Model m;
  LedInput in;
  in.displayPct = 100;
  CHECK(led.update(s, m, in) == 0);  // Standard: nur Tipp (an) und Störung (Blitz)
  CHECK(!led.lit());
  in.tipActive = true;
  CHECK(led.update(s, m, in) == s.maxPct);
  CHECK(led.activeCond() == static_cast<int>(LedCond::Tip));
  in.displayPct = 50;
  CHECK(led.update(s, m, in) == s.maxPct / 2);  // dimmt mit der Beleuchtung
  in.displayOn = false;
  CHECK(led.update(s, m, in) == s.nightPct);  // Display aus (Nacht/dunkel) -> Nachtlicht
  s.nightPct = 0;
  CHECK(led.update(s, m, in) == 0);  // ohne Nachtlicht: LED aus
  s.nightPct = 3;
  in.displayOn = true;
  in.displayPct = 100;

  // Störung hat Vorrang 1: Blitz beginnt sofort, dann dunkel bis 2 s
  in.message = E_WIFI;
  in.errorMask = 1u << E_WIFI;
  in.nowMs = 10000;
  CHECK(led.update(s, m, in) == s.maxPct);
  CHECK(led.activeCond() == static_cast<int>(LedCond::Fault));
  in.nowMs = 10500;
  CHECK(led.update(s, m, in) == 0);
  in.nowMs = 12050;
  CHECK(led.update(s, m, in) == s.maxPct);
  // Vorrang umdrehen: Tipp vor Störung
  s.rules[static_cast<int>(LedCond::Tip)].prio = 0;
  in.nowMs = 12500;
  CHECK(led.update(s, m, in) == s.maxPct);
  CHECK(led.activeCond() == static_cast<int>(LedCond::Tip));
  in.message = E_NONE;
  in.errorMask = 0;
  in.tipActive = false;

  // Netzbezug mit Hysterese, Muster "langsam blinken"
  s.rules[static_cast<int>(LedCond::Import)].pattern = LedPattern::BlinkSlow;
  m.grid.fresh = Fresh::Ok;
  m.grid.w = 30;
  CHECK(led.update(s, m, in) == 0);
  m.grid.w = 60;
  in.nowMs = 20000;
  CHECK(led.update(s, m, in) == s.maxPct);  // Muster beginnt mit "an"
  in.nowMs = 21500;
  CHECK(led.update(s, m, in) == 0);  // 1 s an, 1 s aus
  m.grid.w = 30;
  in.nowMs = 22100;
  CHECK(led.update(s, m, in) > 0);  // bleibt aktiv bis unter 20 W
  m.grid.w = 10;
  CHECK(led.update(s, m, in) == 0);
  CHECK(!led.condState(LedCond::Import));
  m.grid.w = 500;
  m.grid.fresh = Fresh::Missing;
  CHECK(led.update(s, m, in) == 0);  // kein gültiger Netzwert

  // Akku fast leer mit Hysterese (Herzschlag)
  s.rules[static_cast<int>(LedCond::SocLow)].pattern = LedPattern::Heartbeat;
  m.soc = {15, Fresh::Ok, Origin::Ecoflow, 0};
  in.nowMs = 30000;
  CHECK(led.update(s, m, in) == s.maxPct);
  m.soc.w = 21;
  CHECK(led.condState(LedCond::SocLow) == true);
  led.update(s, m, in);
  CHECK(led.condState(LedCond::SocLow));  // erst ab 23 % wieder aus
  m.soc.w = 24;
  led.update(s, m, in);
  CHECK(!led.condState(LedCond::SocLow));

  // Grundzustand "immer schwach", niedrigster Vorrang
  s.rules[static_cast<int>(LedCond::Always)].pattern = LedPattern::Dim;
  CHECK(led.update(s, m, in) == static_cast<uint8_t>(std::lround(s.maxPct * s.dimPct / 100.0f)));

  // Pulsieren: weich zwischen 0 und max
  CHECK(ledPatternLevel(LedPattern::PulseSlow, 0, 25) < 0.01f);
  CHECK(ledPatternLevel(LedPattern::PulseSlow, 2000, 25) > 0.99f);
  float q = ledPatternLevel(LedPattern::PulseSlow, 1000, 25);
  CHECK(q > 0.4f && q < 0.6f);
  CHECK(ledPatternLevel(LedPattern::DoubleFlash, 350, 25) == 1.0f);
  CHECK(ledPatternLevel(LedPattern::DoubleFlash, 200, 25) == 0.0f);

  // Test im Webinterface: gewähltes Muster, unabhängig vom Display
  in.testActive = true;
  in.testPattern = LedPattern::On;
  in.displayOn = false;
  CHECK(led.update(s, m, in) == s.maxPct);
}

// ----------------------------------------------------------------- Energie
TEST(energy_integration_and_day_change) {
  EnergyCounter e;
  Model m;
  m.sun = {1000, Fresh::Ok, Origin::Ecoflow, 0};
  m.house = {500, Fresh::Ok, Origin::Ecoflow, 0};
  m.grid = {-300, Fresh::Ok, Origin::Shelly, 0};
  DayTotals fin;
  CHECK(!e.tick(m, 20261218, 1, &fin));
  for (int i = 0; i < 3599; ++i) e.tick(m, 20261218, 1, &fin);
  CHECK_NEAR(e.today().sunWh, 1000, 0.5);
  CHECK_NEAR(e.today().exportWh, 300, 0.2);
  CHECK_NEAR(e.today().importWh, 0, 0.01);
  CHECK(e.today().hasGap());  // nicht ab Mitternacht gezählt
  CHECK(e.tick(m, 20261219, 1, &fin));
  CHECK(fin.date == 20261218);
  CHECK(e.today().date == 20261219);
  CHECK(!e.today().hasGap());
  m.grid.fresh = Fresh::Missing;
  for (int i = 0; i < 400; ++i) e.tick(m, 20261219, 1, &fin);
  CHECK(e.today().gapMin >= 6);
  CHECK(e.today().hasGap());
}

TEST(energy_history_sum) {
  DayHistory h;
  for (int i = 0; i < 40; ++i) {
    DayTotals d;
    d.date = 20260101 + i;
    d.sunWh = 1000;
    h.push(d);
  }
  CHECK(h.count == DayHistory::kDays);
  CHECK(h.days[0].date == 20260140);
  CHECK_NEAR(h.sum(7).sunWh, 7000, 0.1);
}

TEST(energy_history_remove_range) {
  DayHistory h;
  for (int d = 1; d <= 10; ++d) {
    DayTotals t;
    t.date = 20261200 + d;
    t.sunWh = 1000;
    h.push(t);
  }
  CHECK(!h.removeRange(20261101, 20261130));
  CHECK(h.removeRange(20261204, 20261206));
  CHECK(h.count == 7 && h.days[0].date == 20261210 && h.days[3].date == 20261207 && h.days[4].date == 20261203);
  CHECK(h.days[7].date == 0);  // Rest geleert
  CHECK_NEAR(h.sum(30).sunWh, 7000, 0.1);
  CHECK(h.removeRange(20200101, 21001231) && h.count == 0);
}

TEST(surplus_tip) {
  SurplusTip t;
  Model m;
  m.grid = {-600, Fresh::Ok, Origin::Shelly, 0};
  for (int i = 0; i < 599; ++i) t.update(m, 400, 10, 1);
  CHECK(!t.active());
  t.update(m, 400, 10, 2);
  CHECK(t.active());
  m.grid.w = 100;
  for (int i = 0; i < 200; ++i) t.update(m, 400, 10, 1);
  CHECK(t.active());  // kurze Wolke: bleibt
  for (int i = 0; i < 200; ++i) t.update(m, 400, 10, 1);
  CHECK(!t.active());
}

// ----------------------------------------------------------------- LCD
TEST(format_power_and_energy) {
  char b[16];
  formatPower(642.4f, b, sizeof b);
  CHECK_STR(b, "642 W");
  formatPower(-999.4f, b, sizeof b);
  CHECK_STR(b, "999 W");
  formatPower(999.6f, b, sizeof b);
  CHECK_STR(b, "1,00 kW");
  formatPower(1234, b, sizeof b);
  CHECK_STR(b, "1,23 kW");
  formatPower(12345, b, sizeof b);
  CHECK_STR(b, "12,3 kW");
  formatEnergy(3249, b, sizeof b);
  CHECK_STR(b, "3,2 kWh");
  formatEnergy(0, b, sizeof b);
  CHECK_STR(b, "0,0 kWh");
}

TEST(lcd_umlauts_a00_and_a02) {
  LcdScreen s(LcdRom::A00);
  s.print(0, 0, "lädt Überschuss ß");
  CHECK(s.code(0, 1) == 0xE1);
  CHECK(s.code(0, 5) == 0);  // Ü -> eigenes Zeichen 0
  CHECK(s.glyphCount() == 1);
  CHECK(s.code(0, 16) == 0xE2);
  LcdScreen t(LcdRom::A02);
  t.print(0, 0, "Ü");
  CHECK(t.code(0, 0) == 0xDC);
  CHECK(t.glyphCount() == 0);
  // ungültiges UTF-8 darf nicht abstürzen
  t.print(1, 0, "\xC3");
  CHECK(t.code(1, 0) == '?');
}

TEST(main_page_matches_spec_layout) {
  UiContext c;
  c.model.sun = {642, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.house = {310, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.soc = {87, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.battDir = BattDir::Charging;
  c.model.battPower = {200, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.grid = {0, Fresh::Ok, Origin::Shelly, 0};
  LcdScreen s;
  renderPage(PageId::Main, c, s);
  CHECK_STR(row(s, 0).c_str(), "Sonne:         642 W");
  CHECK_STR(row(s, 1).c_str(), "Haus:          310 W");
  CHECK_STR(row(s, 2).c_str(), "Akku:   87 %    ladt");
  CHECK_STR(row(s, 3).c_str(), "Netzbezug:       0 W");
  c.model.grid.w = -1530;
  renderPage(PageId::Main, c, s);
  CHECK_STR(row(s, 3).c_str(), "Einspeisung: 1,53 kW");
  c.showBattPower = true;
  c.model.battDir = BattDir::Discharging;
  renderPage(PageId::Main, c, s);
  CHECK_STR(row(s, 2).c_str(), "Akku:   87 % liefert");  // passt nicht -> ohne Leistung
  c.model.battDir = BattDir::Charging;
  renderPage(PageId::Main, c, s);
  CHECK_STR(row(s, 2).c_str(), "Akku: 87% ladt 200W ");
}

TEST(page_rotator_resumes_after_manual_or_holds) {
  PageRotator r;
  PageTiming t;
  t.manualReturnS = 20;
  r.setTiming(t);
  configureMask(r, (1 << 0) | (1 << 1) | (1 << 4), 5);
  CHECK(r.holdLeftS() == -1);
  r.step(1, false, false);
  PageId held = r.currentPage();
  CHECK(r.holdLeftS() == 20);
  for (int i = 0; i < 15; ++i) CHECK(r.tick(1, false, E_NONE) == held);  // pausiert
  CHECK(r.holdLeftS() == 5);
  for (int i = 0; i < 30; ++i) r.tick(1, false, E_NONE);
  CHECK(r.holdLeftS() == -1);  // Automatik läuft wieder
  PageId a = r.currentPage();
  for (int i = 0; i < 6; ++i) r.tick(1, false, E_NONE);
  CHECK(r.currentPage() != a);  // blättert wieder
  t.manualReturnS = 0;  // anhalten
  r.setTiming(t);
  r.step(1, false, false);
  held = r.currentPage();
  for (int i = 0; i < 500; ++i) CHECK(r.tick(1, false, E_NONE) == held);
  CHECK(r.holdLeftS() == -2);
  r.resume();
  CHECK(r.holdLeftS() == -1);
  for (int i = 0; i < 6; ++i) r.tick(1, false, E_NONE);
  CHECK(r.currentPage() != held);
}

// „Großanzeige im Wechsel“ (bis 0.9.24) wird beim Laden zu einzelnen Großansichten, an derselben Stelle
TEST(old_cycling_big_page_becomes_single_views) {
  JsonDocument d;
  deserializeJson(d, R"({"display":{"order":[0,2,17,4],"bigMask":11}})");  // 11 = Sonne, Haus, Akkustand
  Settings s;
  settingsFromJson(d.as<JsonObjectConst>(), s, false);
  CHECK(s.pageCount == 5);
  const uint8_t want[] = {0, 16, 17, 19, 4};
  for (int i = 0; i < 5; ++i) CHECK(s.pageOrder[i] == want[i]);
}

TEST(safe_mode_lcd_explains_itself) {
  UiContext c;
  c.message = E_SAFE;
  LcdScreen s;
  renderPage(PageId::Message, c, s);
  CHECK(row(s, 0).find("in Folge") != std::string::npos);
  CHECK(row(s, 1).find("Webinterface") != std::string::npos);
  CHECK(row(s, 3).find("E10") != std::string::npos);
  std::strcpy(c.ip, "192.168.178.40");
  renderPage(PageId::SafeMode, c, s);
  CHECK(row(s, 2).find("192.168.178.40") != std::string::npos);
  CHECK(row(s, 3).find("3x") == 0);
}

TEST(main_page_old_and_missing_values) {
  UiContext c;
  c.model.sun = {642, Fresh::Old, Origin::Ecoflow, 0};
  time_t t = 1700000000;
  struct tm tmv;
  localtime_r(&t, &tmv);
  c.model.house = {0, Fresh::Missing, Origin::Ecoflow, t};
  LcdScreen s;
  renderPage(PageId::Main, c, s);
  CHECK(s.code(0, 13) < 8);  // Sanduhr vor dem alten Wert
  char exp[21];
  std::snprintf(exp, sizeof exp, "Haus:  -- seit %02d:%02d", tmv.tm_hour, tmv.tm_min);
  CHECK_STR(row(s, 1).c_str(), exp);
  CHECK_STR(row(s, 2).c_str(), "Akku:             --");
}

TEST(big_page_and_info_page) {
  UiContext c;
  c.model.sun = {1234, Fresh::Ok, Origin::Ecoflow, 0};
  LcdScreen s;
  renderPage(PageId::Big, c, s);
  CHECK(s.glyphCount() >= 2);
  CHECK(row(s, 3).find("kW") != std::string::npos);
  CHECK(row(s, 0).find("Sonne") != std::string::npos);
  c.errorMask = (1u << E_SHELLY) | (1u << E_TIME);
  std::strcpy(c.ip, "192.168.178.45");
  std::strcpy(c.version, "1.0.0");
  c.rssi = -61;
  renderPage(PageId::Info, c, s);
  CHECK_STR(row(s, 1).c_str(), "IP 192.168.178.45   ");
  CHECK_STR(row(s, 3).c_str(), "Fehler: E05 E08     ");
}

// Großansichten: genau eine Zahl, nie zwei Werte oder zwei Einheiten auf einer Seite
TEST(big_views_show_exactly_one_value) {
  UiContext c;
  c.timeValid = true;
  c.hour = 14;
  c.minute = 32;
  c.today.date = 20261220;
  c.today.sunWh = 12345;
  c.today.houseWh = 8000;
  c.today.importWh = 2000;
  c.today.exportWh = 6300;
  c.today.battInWh = 1500;
  c.today.battOutWh = 900;
  c.model.sun = {842, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.house = {9999, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.grid = {-310, Fresh::Old, Origin::Shelly, 0};
  c.model.soc = {87, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.battPower = {420, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.battDir = BattDir::Charging;
  c.model.stream = {300, Fresh::Ok, Origin::Ecoflow, 0};
  c.tipActive = true;
  for (int f = 0; f < kBigFields; ++f) {
    c.bigField = static_cast<BigField>(f);
    LcdScreen s;
    renderPage(PageId::Big, c, s);
    CHECK(s.glyphCount() <= 8);
    std::string all;
    for (int r = 0; r < 4; ++r) all += row(s, r) + "\n";
    int units = 0;
    for (const char* u : {"Watt", "kWh", "%"})
      for (size_t p = all.find(u); p != std::string::npos; p = all.find(u, p + 1)) ++units;
    if (all.find("kWh") == std::string::npos && all.find("kW") != std::string::npos) ++units;
    CHECK(units == (f == static_cast<int>(BigField::Clock) || f == static_cast<int>(BigField::BattIcon) ? 0 : 1));
    for (char ch = '0'; ch <= '9'; ++ch) CHECK(all.find(ch) == std::string::npos);  // keine zweite Zahl in kleiner Schrift
    CHECK(std::strlen(bigFieldName(c.bigField)) > 3);
  }
  LcdScreen s;
  c.bigField = BigField::Grid;
  renderPage(PageId::Big, c, s);
  CHECK(row(s, 0).find("Ein-") != std::string::npos && row(s, 1).find("speisung") != std::string::npos);
  c.model.grid.w = 310;
  renderPage(PageId::Big, c, s);
  CHECK(row(s, 0).find("Netz-") != std::string::npos && row(s, 1).find("bezug") != std::string::npos);
  c.model.grid = {0, Fresh::Missing, Origin::Shelly, 0};
  renderPage(PageId::Big, c, s);
  CHECK(row(s, 3).find("W") == std::string::npos);  // ohne Wert keine Einheit, keine Richtung
  c.bigField = BigField::ExportToday;  // breiteste Zahl "12,3": Titel muss trotzdem passen
  c.today.exportWh = 12345;
  renderPage(PageId::Big, c, s);
  CHECK(row(s, 0).find("Einge-") != std::string::npos && row(s, 1).find("speist") != std::string::npos &&
        row(s, 2).find("heute") != std::string::npos);
  // Akku als Bild: Füllung wächst mit dem Akkustand
  auto filled = [&](float soc) {
    c.bigField = BigField::BattIcon;
    c.model.soc.w = soc;
    renderPage(PageId::Big, c, s);
    CHECK(s.glyphCount() <= 8);
    uint8_t full = s.code(1, 18);
    int n = 0;
    while (n < 18 && s.code(1, n) == full) ++n;
    return n;
  };
  CHECK(filled(100) == 18 && filled(50) == 9 && filled(0) == 0);
  for (int v = 0; v <= 100; ++v) filled(static_cast<float>(v));
}

// Bis 0.9.25 blieb die Einrichtungsseite stehen, solange der Hotspot offen war: weder Taster noch Webinterface halfen
TEST(setup_page_never_gets_stuck) {
  PageChoice c;
  c.setupMode = c.apActive = c.wifiConfigured = c.wifiUp = true;
  c.setupTimeLeft = true;
  CHECK(choosePage(PageId::Main, c) == PageId::Setup);
  c.setupHidden = true;  // Taste oder Pfeil im Webinterface, Hotspot noch offen
  CHECK(choosePage(PageId::Main, c) == PageId::Main);
  c.setupHidden = false;
  c.setupTimeLeft = false;  // niemand tut etwas: endet von selbst
  CHECK(choosePage(PageId::Today, c) == PageId::Today);
  // Hotspot wegen WLAN-Ausfall: Daten im Wechsel mit der Meldung, auch das lässt sich wegdrücken
  c.setupMode = c.wifiUp = false;
  c.msg = E_WIFI;
  CHECK(choosePage(PageId::Main, c) == PageId::Setup);
  CHECK(choosePage(PageId::Message, c) == PageId::Message);
  c.setupHidden = true;
  CHECK(choosePage(PageId::Main, c) == PageId::Main);
  // Doppelklick und abgesicherter Modus gehen vor
  c.setupHidden = false;
  c.overlay = true;
  CHECK(choosePage(PageId::Main, c) == PageId::Info);
  c.safe = true;
  CHECK(choosePage(PageId::Main, c) == PageId::SafeMode);
  // Ersteinrichtung ohne WLAN: bleibt stehen, es gibt nichts anderes zu zeigen
  PageChoice f;
  f.setupMode = f.apActive = true;
  f.setupHidden = true;
  CHECK(choosePage(PageId::Main, f) == PageId::Setup);
  f.sim = true;  // Simulation ohne WLAN: nur in der ersten Minute
  CHECK(choosePage(PageId::Main, f) == PageId::Main);
  f.firstMinute = true;
  CHECK(choosePage(PageId::Main, f) == PageId::Setup);
  // Mit eingerichtetem WLAN gibt es immer einen Weg zurück zur normalen Seite
  for (int i = 0; i < 128; ++i) {
    PageChoice x;
    x.wifiConfigured = x.setupHidden = true;
    x.setupMode = i & 1;
    x.apActive = i & 2;
    x.wifiUp = i & 4;
    x.setupTimeLeft = i & 8;
    x.sim = i & 16;
    x.firstMinute = i & 32;
    x.msg = i & 64 ? E_WIFI : E_NONE;
    CHECK(choosePage(PageId::Main, x) == PageId::Main);
  }
}

// Startbild: Text stimmt, der Balken wächst, die eigenen Zeichen bleiben gleich (sonst flackert das LCD)
TEST(boot_screen_animates_without_reloading_glyphs) {
  for (LcdRom rom : {LcdRom::A00, LcdRom::A02}) {
    LcdScreen s(rom);
    renderBoot("0.9.25", 0, s);
    CHECK_STR(row(s, 0).c_str(), "     PV-Monitor     ");
    CHECK_STR(row(s, 1).c_str(), "   Version 0.9.25   ");
    CHECK_STR(row(s, 2).c_str(), " Die Sonne geht auf ");
    uint32_t id = s.glyphSetId();
    int last = -1;
    for (int i = 0; i <= 100; ++i) {
      renderBoot("0.9.25", i / 100.0f, s);
      CHECK(s.glyphSetId() == id);
      int n = 0;
      for (int x = 2; x < 18; ++x) n += s.code(3, x) != ' ';
      CHECK(n >= last);
      last = n;
    }
    CHECK(last == 16);
  }
}

TEST(message_priority_and_rotation) {
  CHECK(primaryMessage((1u << E_SHELLY)) == E_NONE);
  CHECK(primaryMessage((1u << E_SHELLY) | (1u << E_CLOUD)) == E_CLOUD);
  CHECK(primaryMessage((1u << E_CLOUD) | (1u << E_WIFI)) == E_WIFI);
  PageRotator r;
  configureMask(r, 1, 0);  // nur Standardseite
  CHECK(r.tick(1, false, E_NONE) == PageId::Main);
  r.next(false);
  CHECK(r.currentPage() == PageId::Main);
  configureMask(r, (1 << 0) | (1 << 1) | (1 << 4), 0);
  r.next(false);
  CHECK(r.currentPage() == PageId::Today);
  r.next(false);
  CHECK(r.currentPage() == PageId::Info);  // Tipp ohne Überschuss übersprungen
  for (int i = 0; i < 121; ++i) r.tick(1, false, E_NONE);
  CHECK(r.currentPage() == PageId::Main);  // nach 2 min zurück
  CHECK(r.tick(1, false, E_WIFI) == PageId::Message);
}

TEST(page_rotator_tip_shows_without_rotation) {
  PageRotator r;
  configureMask(r, (1 << 0) | (1 << 3), 0);  // Standardseite + Tipp, kein Durchblättern
  for (int i = 0; i < 30; ++i) CHECK(r.tick(1, false, E_NONE) == PageId::Main);  // kein Überschuss: nie Tipp
  bool sawTip = false, sawMain = false;
  for (int i = 0; i < 30; ++i) {
    PageId p = r.tick(1, true, E_NONE);
    sawTip |= p == PageId::Tip;
    sawMain |= p == PageId::Main;
  }
  CHECK(sawTip);
  CHECK(sawMain);  // im Wechsel, nicht dauerhaft
  r.tick(1, true, E_NONE);
  CHECK(r.tick(1, false, E_NONE) == PageId::Main);  // Überschuss vorbei: sofort Standardseite
  configureMask(r, 1, 0);  // Tipp-Seite nicht eingeschaltet
  for (int i = 0; i < 30; ++i) CHECK(r.tick(1, true, E_NONE) == PageId::Main);
}

// ----------------------------------------------------------------- Helligkeit
TEST(brightness_dark_off_with_delay_and_wake) {
  BrightnessSettings s;
  s.darkDelayS = 10;
  BrightnessController b;
  BrightnessOut o;
  // hell: ca. 1,6 V
  for (int i = 0; i < 100; ++i) o = b.update(1600, 0.1f, s, false, false);
  CHECK(o.displayOn);
  CHECK(o.pwmPct > s.minPct);
  CHECK(!o.sensorFault);
  // stockdunkel: 30 mV
  for (int i = 0; i < 50; ++i) o = b.update(30, 0.1f, s, false, false);
  CHECK(o.displayOn);  // kurzer Schatten: noch an
  for (int i = 0; i < 200; ++i) o = b.update(30, 0.1f, s, false, false);
  CHECK(o.pwmPct == 0);
  CHECK(!o.displayOn);
  o = b.update(30, 0.1f, s, true, false);  // Taster weckt
  for (int i = 0; i < 20; ++i) o = b.update(30, 0.1f, s, true, false);
  CHECK(o.displayOn && o.pwmPct > 0);
}

TEST(brightness_sensor_fault_fallback) {
  BrightnessSettings s;
  BrightnessController b;
  BrightnessOut o;
  for (int i = 0; i < 100; ++i) o = b.update(-1, 0.1f, s, false, false);
  CHECK(o.sensorFault);
  CHECK(o.pwmPct == s.fallbackPct);
  // stark verrauscht (offener Eingang)
  BrightnessController b2;
  for (int i = 0; i < 2000; ++i) o = b2.update((i % 2) ? 3000 : 200, 0.05f, s, false, false);
  CHECK(o.sensorFault);
  CHECK(o.displayOn);
}

TEST(brightness_user_thresholds_hysteresis_real_values) {
  // Echte Werte vom Aufbau (KY-018 umgekehrt): dunkel 2920 mV ~ 1 Lux, Abendlicht 2228 mV ~ 6 Lux
  BrightnessSettings s;
  s.sensorInverted = true;
  CHECK(std::fabs(ldrMillivoltsToLux(2920, s) - 1.0f) < 0.15f);
  CHECK(std::fabs(ldrMillivoltsToLux(2228, s) - 6.1f) < 0.3f);
  s.darkLux = 1.5f;
  s.lightLux = 4.0f;
  s.darkDelayS = 5;
  s.lightDelayS = 3;
  s.filterS = 0;  // ohne Glättung: Zeiten exakt prüfbar
  BrightnessController b;
  BrightnessOut o;
  for (int i = 0; i < 50; ++i) o = b.update(2228, 0.1f, s, false, false);
  CHECK(o.displayOn);
  for (int i = 0; i < 40; ++i) o = b.update(2920, 0.1f, s, false, false);
  CHECK(o.displayOn);  // 4 s dunkel: noch an
  for (int i = 0; i < 30; ++i) o = b.update(2920, 0.1f, s, false, false);
  CHECK(!o.displayOn);  // > 5 s: aus
  // ca. 2,5 Lux liegt zwischen "aus" und "wieder an": bleibt aus
  float mvMid = 2635;
  CHECK(ldrMillivoltsToLux(mvMid, s) > 1.5f && ldrMillivoltsToLux(mvMid, s) < 4.0f);
  for (int i = 0; i < 200; ++i) o = b.update(mvMid, 0.1f, s, false, false);
  CHECK(!o.displayOn);
  for (int i = 0; i < 25; ++i) o = b.update(2228, 0.1f, s, false, false);
  CHECK(!o.displayOn);  // 2,5 s hell: noch aus
  for (int i = 0; i < 20; ++i) o = b.update(2228, 0.1f, s, false, false);
  CHECK(o.displayOn);
  // geweckt im Dunkeln: wakePct
  s.wakePct = 35;
  s.rampPctS = 100;
  for (int i = 0; i < 100; ++i) o = b.update(2920, 0.1f, s, false, false);
  CHECK(!o.displayOn);
  for (int i = 0; i < 20; ++i) o = b.update(2920, 0.1f, s, true, false);
  CHECK(o.pwmPct == 35);
}

// Unsinnige Werte (z. B. aus einer bearbeiteten Sicherung) werden begrenzt; der Rundlauf aller Felder steht in
// backup_roundtrip_keeps_every_setting
TEST(settings_clamp_invalid_values) {
  Settings t;
  t.wifiTxQdBm = 33;  // keine gültige Stufe
  t.bright.darkLux = 5;
  t.bright.lightLux = 2;  // kleiner als "aus": wird angehoben
  t.bright.wakeS = 1;
  t.led.importOffW = 500;
  t.led.importOnW = 60;
  t.led.rules[0].pattern = static_cast<LedPattern>(42);
  t.led.rules[1].prio = 0;
  t.led.maxPct = 0;
  t.buttonDouble = 9;
  t.pageTiming.manualReturnS = 0;  // 0 = anhalten bleibt erhalten
  t.clampAll();
  CHECK(t.wifiTxQdBm == 0);
  CHECK(t.bright.lightLux >= t.bright.darkLux);
  CHECK(t.bright.wakeS == 5);
  CHECK(t.led.importOffW <= t.led.importOnW);
  CHECK(t.led.rules[0].pattern == LedPattern::Off);
  CHECK(t.led.rules[1].prio == 1);
  CHECK(t.led.maxPct == 1);
  CHECK(t.buttonDouble == 1);
  CHECK(t.pageTiming.manualReturnS == 0);
}

TEST(ecoflow_host_only_ecoflow_domains) {
  pv::Settings t;
  std::strcpy(t.efApiHost, "api-a.ecoflow.com");
  t.clampAll();
  CHECK(std::strcmp(t.efApiHost, "api-a.ecoflow.com") == 0);
  const char* bad[] = {"", "ecoflow.com", "evil.example.com", "api-e.ecoflow.com.evil.de", "API-E.ECOFLOW.COM",
                       "api e.ecoflow.com", "x/.ecoflow.com"};
  for (const char* b : bad) {
    std::strcpy(t.efApiHost, b);
    t.clampAll();
    CHECK(std::strcmp(t.efApiHost, "api-e.ecoflow.com") == 0);
  }
}

// ----------------------------------------------------------------- Datenarchiv
TEST(energy_counter_battery_peaks_soc) {
  EnergyCounter e;
  Model m;
  m.sun = {800, Fresh::Ok, Origin::Ecoflow, 0};
  m.house = {300, Fresh::Ok, Origin::Ecoflow, 0};
  m.grid = {-200, Fresh::Ok, Origin::Shelly, 0};
  m.battPower = {300, Fresh::Ok, Origin::Ecoflow, 0};
  m.soc = {40, Fresh::Ok, Origin::Ecoflow, 0};
  for (int i = 0; i < 3600; ++i) e.tick(m, 20261220, 1, nullptr);
  m.battPower.w = -100;
  m.soc.w = 60;
  m.house.w = 1500;
  for (int i = 0; i < 3600; ++i) e.tick(m, 20261220, 1, nullptr);
  const DayTotals& t = e.today();
  CHECK(std::fabs(t.battInWh - 300) < 1);
  CHECK(std::fabs(t.battOutWh - 100) < 1);
  CHECK(t.peakSunW == 800 && t.peakHouseW == 1500 && t.peakExportW == 200);
  CHECK(t.socMin == 40 && t.socMax == 60);
  // alte 24-Byte-Fassung: Präfix kompatibel
  CHECK(DayTotals::kV1Size == offsetof(DayTotals, battInWh));
}

TEST(curve_recorder_averages_slots_and_gaps) {
  CurveRecorder r;
  r.begin(20261220);
  Model m;
  m.sun = {1000, Fresh::Ok, Origin::Ecoflow, 0};
  m.house = {400, Fresh::Ok, Origin::Ecoflow, 0};
  m.grid = {-600, Fresh::Ok, Origin::Shelly, 0};
  m.battPower = {0, Fresh::Ok, Origin::Ecoflow, 0};
  m.soc = {50, Fresh::Ok, Origin::Ecoflow, 0};
  int done = -1;
  // 12:00 - 12:05: erst 150 s 1000 W, dann 150 s 0 W -> Mittel 500 W
  for (int s = 0; s < 300; ++s) {
    m.sun.w = s < 150 ? 1000 : 0;
    CHECK(!r.tick(m, 720 + s / 60, 1, &done));
  }
  CHECK(r.tick(m, 725, 1, &done));
  CHECK(done == 144);
  const CurveSample& c = r.samples()[144];
  CHECK(!c.missing());
  CHECK(std::abs(c.sunW - 500) <= 2);
  CHECK(c.houseW == 400 && c.gridW == -600 && c.soc == 50);
  CHECK(r.samples()[143].missing());  // vorher nichts aufgezeichnet
  // keine frischen Werte -> Abschnitt bleibt "keine Daten"
  m.sun.fresh = m.house.fresh = m.grid.fresh = Fresh::Missing;
  for (int s = 0; s < 300; ++s) r.tick(m, 725 + s / 60, 1, &done);
  r.tick(m, 730, 1, &done);
  CHECK(done == 145);  // enthält noch 1 s echte Werte vom Abschnittsanfang
  for (int s = 0; s < 300; ++s) r.tick(m, 730 + s / 60, 1, &done);
  r.tick(m, 735, 1, &done);
  CHECK(done == 146 && r.samples()[146].missing());
  r.finish();
  CHECK(r.lastDone() == 147);
  CHECK(sizeof(CurveSample) * kCurveSlots == 2880);
}

TEST(period_totals_and_autarky) {
  PeriodTotals p;
  p.key = 202612;
  DayTotals a, b;
  a.date = 20261201;
  a.sunWh = 3000;
  a.houseWh = 5000;
  a.importWh = 1000;
  a.peakSunW = 900;
  b = a;
  b.date = 20261202;
  b.flags = 1;
  b.peakSunW = 1200;
  addDay(p, a);
  addDay(p, b);
  CHECK(p.days == 2 && p.gapDays == 1);
  CHECK(std::fabs(p.sunWh - 6000) < 0.1f && p.peakSunW == 1200);
  CHECK(autarkyPct(p.houseWh, p.importWh) == 80);
  CHECK(autarkyPct(0, 0) == -1);
  PeriodTotals y;
  addPeriod(y, p);
  addPeriod(y, p);
  CHECK(y.days == 4 && std::fabs(y.houseWh - 20000) < 0.1f);
}

TEST(write_budget_limits_runaway_writes) {
  WriteBudget b(5);
  int ok = 0;
  for (int i = 0; i < 100; ++i) ok += b.allow(1000 + i);  // Fehler: Schreibschleife
  CHECK(ok == 5);
  CHECK(b.denied() == 95);
  CHECK(b.allow(1000 + 3600000ULL));  // nächste Stunde wieder frei
  CHECK(b.total() == 6);
  // Tagesgrenze: 3 pro Stunde, höchstens 10 pro Tag
  WriteBudget d(3, 10);
  int n = 0;
  for (int h = 0; h < 24; ++h)
    for (int i = 0; i < 20; ++i) n += d.allow(h * 3600000ULL + i * 1000ULL);
  CHECK(n == 10);
  CHECK(d.allow(24 * 3600000ULL + 5000));  // nächster Tag
}

TEST(day_history_v2_size) {
  // NVS-Blob des Verlaufs: 4 Byte Kopf + 31 Tage
  CHECK(sizeof(DayHistory) == 4 + DayHistory::kDays * sizeof(DayTotals));
  CHECK(DayHistory::kVersion == 2);
}

// ----------------------------------------------------------------- Taster
TEST(button_short_hold_factory) {
  Button b;
  uint64_t t = 1000;
  CHECK(b.update(true, t) == ButtonEvent::None);
  t += 100;
  b.update(true, t);
  t += 200;
  CHECK(b.update(false, t) == ButtonEvent::None);
  t += 40;
  CHECK(b.update(false, t) == ButtonEvent::Short);
  // 7 s halten -> Einrichtung
  ButtonEvent seen = ButtonEvent::None;
  bool hold = false;
  for (int i = 0; i < 700; ++i) {
    t += 10;
    ButtonEvent e = b.update(true, t);
    if (e == ButtonEvent::HoldStarted) hold = true;
  }
  CHECK(hold);
  for (int i = 0; i < 5; ++i) {
    t += 10;
    ButtonEvent e = b.update(false, t);
    if (e != ButtonEvent::None) seen = e;
  }
  CHECK(seen == ButtonEvent::SetupRelease);
  // 16 s -> Werkseinstellungen, Loslassen danach erzeugt nichts mehr
  bool factory = false;
  for (int i = 0; i < 1600; ++i) {
    t += 10;
    if (b.update(true, t) == ButtonEvent::Factory) factory = true;
  }
  CHECK(factory);
  ButtonEvent after = ButtonEvent::None;
  for (int i = 0; i < 5; ++i) {
    t += 10;
    ButtonEvent e = b.update(false, t);
    if (e != ButtonEvent::None) after = e;
  }
  CHECK(after == ButtonEvent::None);
}

TEST(button_double_click) {
  Button b;
  b.setDoubleMs(350);
  uint64_t t = 1000;
  int shorts = 0, doubles = 0, holds = 0, downs = 0;
  auto run = [&](bool down, int ms) {
    for (int i = 0; i < ms; i += 10) {
      t += 10;
      ButtonEvent e = b.update(down, t);
      shorts += e == ButtonEvent::Short;
      doubles += e == ButtonEvent::Double;
      holds += e == ButtonEvent::HoldStarted;
      downs += b.justPressed();
    }
  };
  run(true, 100);
  run(false, 200);
  CHECK(shorts == 0 && downs == 1);  // wartet noch auf den zweiten Druck, das Drücken selbst ist sofort bekannt
  run(false, 300);
  CHECK(shorts == 1 && doubles == 0);
  run(true, 100);
  run(false, 150);
  run(true, 100);
  CHECK(doubles == 1);  // schon beim zweiten Drücken
  run(false, 1000);
  CHECK(shorts == 1 && doubles == 1);  // Loslassen zählt nicht noch einmal
  for (int i = 0; i < 2; ++i) {  // zwei langsame Drücke: zweimal kurz
    run(true, 100);
    run(false, 600);
  }
  CHECK(shorts == 3 && doubles == 1);
  run(true, 6000);  // lange halten bleibt unverändert
  CHECK(holds == 1);
  run(false, 500);
  CHECK(shorts == 3);
  b.setDoubleMs(0);  // abgeschaltet: kurzer Druck wirkt sofort beim Loslassen
  run(true, 100);
  run(false, 50);
  CHECK(shorts == 4);
}

// ----------------------------------------------------------------- Überwachung
TEST(recovery_stages_s5) {
  RecoveryPolicy p;
  RecoveryInput in;
  in.wifiUp = true;
  in.connected = true;
  in.lastDataMs = 1000;
  in.lastTransportOkMs = 1000;
  in.localNetOk = true;
  in.nowMs = 1000;  // Überwachung beginnt mit der Verbindung
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs = 30000;
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs = 62000;
  CHECK(p.step(in) == RecoveryAction::RequestData);
  in.nowMs = 90000;
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs = 182000;
  CHECK(p.step(in) == RecoveryAction::ReconnectMqtt);
  in.nowMs = 245000;
  CHECK(p.step(in) == RecoveryAction::RequestData);
  in.nowMs = 602000;
  CHECK(p.step(in) == RecoveryAction::Relogin);
  // danach nur noch alle 10 min etwas
  in.nowMs = 700000;
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs = 1203000;
  CHECK(p.step(in) == RecoveryAction::RequestData);
  p.dataReceived();
  CHECK(p.stage() == 0);
}

TEST(recovery_fresh_connection_not_silent_with_old_data) {
  // Fehler bis 0.9.15: nach der Simulation (40 min ohne echte Daten) meldete die frische Verbindung sofort
  // „10 min ohne Daten: neu anmelden“, weil die alte Datenzeit zählte
  RecoveryPolicy p;
  RecoveryInput in;
  in.wifiUp = true;
  in.connected = true;
  in.localNetOk = true;
  in.lastDataMs = 1000;
  in.lastTransportOkMs = 2400000;
  in.nowMs = 2400000;
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs = 2430000;
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs = 2461000;  // 61 s nach Verbindungsbeginn ohne neue Daten
  CHECK(p.step(in) == RecoveryAction::RequestData);
}

TEST(health_memory_note_wifi_reset_reboot) {
  HealthGuard h;
  HealthInput in;
  const uint64_t t0 = 20ULL * 3600 * 1000;
  auto at = [&](uint32_t s, uint32_t heap) { in.nowMs = t0 + s * 1000ULL; in.freeHeap = heap; return h.step(in); };
  CHECK(at(0, 15000) == HealthAction::None);
  CHECK(at(50, 15000) == HealthAction::None);
  CHECK(at(55, 45000) == HealthAction::None);  // kurze Spitze: Zähler beginnt neu
  CHECK(at(56, 15000) == HealthAction::None);
  CHECK(at(115, 15000) == HealthAction::None);
  CHECK(at(117, 15000) == HealthAction::Note);
  CHECK(h.cause() == HealthCause::Memory);
  CHECK(at(118, 15000) == HealthAction::None);  // nur eine Notiz
  CHECK(at(177, 15000) == HealthAction::WifiReset);
  CHECK(at(300, 15000) == HealthAction::None);
  CHECK(at(357, 15000) == HealthAction::Reboot);
}

TEST(health_web_hang_and_first_hour) {
  HealthGuard h;
  HealthInput in;
  in.nowMs = 30 * 60000;  // in der ersten Stunde nie neu starten
  in.webAgeMs = 10 * 60000;
  CHECK(h.step(in) == HealthAction::Note);
  CHECK(h.step(in) == HealthAction::WifiReset);
  CHECK(h.step(in) == HealthAction::None);
  in.busy = true;  // Update läuft
  in.nowMs = 2 * 3600000;
  CHECK(h.step(in) == HealthAction::None);
  in.busy = false;  // direkt nach dem Update: altes Lebenszeichen zählt nicht (Antwort wird gerade gesendet)
  CHECK(h.step(in) == HealthAction::None);
  in.nowMs += 4 * 60000;
  in.webAgeMs += 4 * 60000;
  CHECK(h.step(in) == HealthAction::Reboot);
  CHECK(h.cause() == HealthCause::Web);
}

TEST(health_no_reset_right_after_router_outage) {
  HealthGuard h;
  HealthInput in;
  in.nowMs = 7200000;
  in.netAgeMs = 3600000;  // Router war 1 h aus
  in.netExpected = false;
  CHECK(h.step(in) == HealthAction::None);
  in.netExpected = true;  // WLAN gerade zurück: Shelly und EcoFlow brauchen noch ein paar Sekunden
  for (int s = 1; s <= 119; ++s) {
    in.nowMs += 1000;
    in.netAgeMs += 1000;
    CHECK(h.step(in) == HealthAction::None);
  }
  in.nowMs += 2000;  // kommt danach wirklich nichts, greift der Wächter
  in.netAgeMs += 2000;
  CHECK(h.step(in) == HealthAction::Note);
}

TEST(recovery_no_reboot_right_after_router_outage) {
  // Bis 0.9.21: nach über 60 min ohne WLAN (z. B. Nachtabschaltung) sofort Neustart beim Wiederverbinden
  RecoveryPolicy p;
  RecoveryInput in;
  in.lastTransportOkMs = 5000000;
  in.nowMs = 5000000;
  in.wifiUp = false;
  p.step(in);
  in.nowMs = 5000000 + 8 * 3600000ULL;
  p.step(in);
  in.wifiUp = true;
  in.nowMs += 1000;
  CHECK(p.step(in) == RecoveryAction::None);
  in.nowMs += 3601000;  // eine Stunde mit WLAN, aber ohne jeden Erfolg
  CHECK(p.step(in) == RecoveryAction::Reboot);
  // kurze Trennungen alle 30 min (WLAN-Neustart des Wächters) verhindern den Neustart nicht
  RecoveryPolicy k;
  RecoveryAction last = RecoveryAction::None;
  int afterMin = -1;
  for (int m = 0; m < 90 && afterMin < 0; ++m) {
    in.nowMs += 60000;
    in.wifiUp = m % 30 != 29;
    last = k.step(in);
    if (last == RecoveryAction::Reboot) afterMin = m;
  }
  CHECK(afterMin == 60);
  in.wifiUp = true;
  RecoveryPolicy q;  // falsches Passwort: nie Neustart
  in.authLocked = true;
  CHECK(q.step(in) == RecoveryAction::None);
}

TEST(health_network_dead_resets_wifi_never_reboots) {
  HealthGuard h;
  HealthInput in;
  int resets = 0, reboots = 0;
  for (uint32_t s = 0; s < 3 * 3600; ++s) {
    in.nowMs = 7200000ULL + s * 1000ULL;
    in.netExpected = true;
    in.netAgeMs = s * 1000ULL;
    HealthAction a = h.step(in);
    resets += a == HealthAction::WifiReset;
    reboots += a == HealthAction::Reboot;
  }
  CHECK(resets == 6);
  CHECK(reboots == 0);
}

TEST(time_age_never_underflows) {
  // Zeitstempel einer anderen Aufgabe kann neuer sein als das eigene „now“
  CHECK(ageMs(5000, 7000) == 0);
  CHECK(ageMs(7000, 5000) == 2000);
}

TEST(recovery_reboot_only_as_last_resort_s6) {
  RecoveryPolicy p;
  RecoveryInput in;
  in.wifiUp = true;
  in.nowMs = 2 * 3600 * 1000ULL;
  in.lastTransportOkMs = 1000;
  in.localNetOk = true;  // nur Internet weg -> kein Neustart
  CHECK(p.step(in) != RecoveryAction::Reboot);
  in.localNetOk = false;
  in.deviceReportedOffline = true;  // Akku offline -> nie Neustart
  CHECK(p.step(in) != RecoveryAction::Reboot);
  in.deviceReportedOffline = false;
  CHECK(p.step(in) != RecoveryAction::Reboot);  // Überwachung hat gerade erst begonnen
  in.nowMs += 3600 * 1000ULL;
  CHECK(p.step(in) == RecoveryAction::Reboot);
  in.nowMs = 3000 * 1000ULL;  // < 1 h Laufzeit -> nein
  in.lastTransportOkMs = 0;
  CHECK(p.step(in) != RecoveryAction::Reboot);
  in.wifiUp = false;  // ohne WLAN nie
  in.nowMs = 5 * 3600 * 1000ULL;
  CHECK(p.step(in) == RecoveryAction::None);
}

TEST(auth_guard_three_attempts_s4) {
  AuthGuard g(1000000);
  CHECK(g.mayTry(0));
  g.rejected(10);
  g.rejected(20);
  CHECK(g.mayTry(30));
  g.rejected(30);
  CHECK(!g.mayTry(40));
  CHECK(!g.mayTry(999000));
  CHECK(g.mayTry(1000031));
  g.rejected(1000040);  // nach Sperre wieder abgelehnt -> erneut gesperrt
  CHECK(!g.mayTry(1000050));
  g.credentialsChanged();
  CHECK(g.mayTry(1000060));
}

TEST(backoff_grows_and_caps) {
  Backoff b(1000, 60000);
  CHECK(b.next(0.5f) == 1000);
  CHECK(b.next(0.5f) == 2000);
  CHECK(b.next(0.5f) == 4000);
  for (int i = 0; i < 20; ++i) b.next(0.5f);
  CHECK(b.next(0.5f) == 60000);
  CHECK(b.next(0.0f) == 48000);
}

// ----------------------------------------------------------------- Krypto
TEST(sha256_and_hmac_vectors) {
  uint8_t d[32];
  char hx[65];
  sha256("abc", 3, d);
  toHex(d, 32, hx);
  CHECK_STR(hx, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  std::string a(1000, 'a');
  sha256(a.data(), a.size(), d);
  toHex(d, 32, hx);
  CHECK_STR(hx, "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3");
  openApiSign("AK_TEST", "SK_TEST_SECRET", "123456", "1700000000000", "sn=BK11ZANONYMOUS1", hx);
  CHECK_STR(hx, "46d93b2a8e3a9157326f1c953b9357d6e1944abaf161700e8941d8f8eb6873dc");
}

TEST(shelly_digest_sha256) {
  DigestChallenge ch;
  CHECK(parseDigestChallenge("Digest qop=\"auth\", realm=\"shellypro3em-a8032ab1d1c4\", nonce=\"60dc59c6\", algorithm=SHA-256", ch));
  CHECK_STR(ch.realm, "shellypro3em-a8032ab1d1c4");
  CHECK(ch.qopAuth);
  char out[512];
  CHECK(buildDigestAuthorization(ch, "admin", "geheim123", "GET", "/rpc/EM.GetStatus?id=0", "abcdef01", 1, out, sizeof out));
  CHECK(std::strstr(out, "response=\"aec322923a462d10cdf015643f1c8f1557837354a8cafba0862aa24d4aebb20b\"") != nullptr);
  CHECK(std::strstr(out, "nc=00000001") != nullptr);
  DigestChallenge md5;
  parseDigestChallenge("Digest realm=\"x\", nonce=\"y\", algorithm=MD5", md5);
  CHECK(!buildDigestAuthorization(md5, "a", "b", "GET", "/", "c", 1, out, sizeof out));
}

// ----------------------------------------------------------------- JSON
TEST(shelly_parsers) {
  ShellyInfo i;
  const char* g1 = R"({"type":"SHEM-3","mac":"A4CF12345678","auth":true,"fw":"20230913"})";
  CHECK(parseShellyInfo(g1, std::strlen(g1), i));
  CHECK(i.gen == 1 && i.authEnabled);
  const char* g2 = R"({"name":null,"id":"shellypro3em-a8032ab1d1c4","model":"SPEM-003CEBEU","gen":2,"auth_en":false})";
  CHECK(parseShellyInfo(g2, std::strlen(g2), i));
  CHECK(i.gen == 2 && !i.authEnabled);
  CHECK_STR(i.model, "SPEM-003CEBEU");
  float w = 0;
  const char* s1 = R"({"emeters":[{"power":10},{"power":20},{"power":-5}],"total_power":25.0,"uptime":5})";
  CHECK(parseShellyGen1Status(s1, std::strlen(s1), w));
  CHECK_NEAR(w, 25, 0.001);
  const char* s2 = R"({"id":0,"a_act_power":-300.1,"b_act_power":50,"c_act_power":10,"total_act_power":-240.123})";
  CHECK(parseShellyEmStatus(s2, std::strlen(s2), w));
  CHECK_NEAR(w, -240.123, 0.001);
  CHECK(!parseShellyEmStatus("{\"id\":0}", 8, w));
  CHECK(!parseShellyEmStatus("<html>", 6, w));
}

TEST(ecoflow_app_login_and_cert) {
  AppLoginResult r;
  const char* ok = R"({"code":"0","message":"Success","data":{"token":"tok123","user":{"userId":"1234567890","name":"X"}}})";
  parseAppLogin(ok, std::strlen(ok), r);
  CHECK(r.status == ApiStatus::Ok);
  CHECK_STR(r.userId, "1234567890");
  const char* num = R"({"code":0,"message":"Success","data":{"token":"t","user":{"userId":987654321012}}})";
  parseAppLogin(num, std::strlen(num), r);
  CHECK(r.status == ApiStatus::Ok);
  CHECK_STR(r.userId, "987654321012");
  const char* bad = R"({"code":"2026","message":"Wrong password","data":null})";
  parseAppLogin(bad, std::strlen(bad), r);
  CHECK(r.status == ApiStatus::AuthRejected);
  const char* transient = R"({"code":"8521","message":"signature is wrong","data":null})";
  parseAppLogin(transient, std::strlen(transient), r);
  CHECK(r.status == ApiStatus::Error);  // vorübergehend, keine Ablehnung
  parseAppLogin("<html>502", 9, r);
  CHECK(r.status == ApiStatus::BadResponse);
  MqttCredentials m;
  const char* cert = R"({"code":"0","message":"Success","data":{"url":"mqtt-e.ecoflow.com","port":"8883","protocol":"mqtts","certificateAccount":"app-abc","certificatePassword":"pw"}})";
  CHECK(parseMqttCertification(cert, std::strlen(cert), m) == ApiStatus::Ok);
  CHECK(m.port == 8883);
  CHECK_STR(m.host, "mqtt-e.ecoflow.com");
}

TEST(ecoflow_open_api_parsers) {
  EcoflowParseResult r;
  const char* q = R"({"code":"0","message":"Success","data":{"powGetPvSum":512.5,"cmsBattSoc":66,"powGetBpCms":-120.5,
    "cmsChgDsgState":1,"gridConnectionPower":300,"powGetSysGrid":12,"powGetSysLoad":312,"distributedDeviceStatus":"MASTER","other":1}})";
  CHECK(parseOpenApiQuota(q, std::strlen(q), r) == ApiStatus::Ok);
  float v;
  CHECK(r.has(Field::EfPvSum, &v));
  CHECK_NEAR(v, 512.5, 0.01);
  CHECK(r.has(Field::EfMasterState, &v));
  CHECK_NEAR(v, 1, 0);
  const char* auth = R"({"code":"8513","message":"accessKey is invalid"})";
  CHECK(parseOpenApiQuota(auth, std::strlen(auth), r) == ApiStatus::AuthRejected);
  int online;
  const char* list = R"({"code":"0","message":"Success","data":[{"sn":"BK11ZA","online":0},{"sn":"BK11ZB","online":1}]})";
  CHECK(parseOpenApiDeviceList(list, std::strlen(list), "BK11ZB", online) == ApiStatus::Ok);
  CHECK(online == 1);
  parseOpenApiDeviceList(list, std::strlen(list), "XX", online);
  CHECK(online == -1);
}

TEST(settings_json_never_exports_secrets) {
  Settings s;
  std::strcpy(s.wifiSsid, "Heimnetz");
  std::strcpy(s.wifiPass, "WLAN-GEHEIM");
  std::strcpy(s.efEmail, "oma@example.org");
  std::strcpy(s.efPassword, "EF-GEHEIM");
  std::strcpy(s.efSecretKey, "SK-GEHEIM");
  std::strcpy(s.shellyPass, "SH-GEHEIM");
  std::strcpy(s.webPassHash, "abcdef");
  JsonDocument doc;
  settingsToJson(s, doc.to<JsonObject>());
  std::string out;
  serializeJson(doc, out);
  CHECK(out.find("GEHEIM") == std::string::npos);
  CHECK(out.find("oma@") == std::string::npos);
  CHECK(out.find("abcdef") == std::string::npos);
  CHECK(out.find("\"passwordSet\":true") != std::string::npos);
  // Wiederherstellen ohne Geheimnisse lässt vorhandene stehen
  Settings t;
  std::strcpy(t.efPassword, "BLEIBT");
  JsonDocument in;
  deserializeJson(in, out);
  in["ecoflow"]["password"] = "NEU";
  settingsFromJson(in.as<JsonObjectConst>(), t, false);
  CHECK_STR(t.efPassword, "BLEIBT");
  CHECK_STR(t.wifiSsid, "Heimnetz");
  // Formular: Geheimnis setzen, leer = unverändert
  JsonDocument f;
  f["ecoflow"]["password"] = "NEU";
  f["ecoflow"]["email"] = "";
  f["ecoflow"]["sn"] = "bk11zabc";
  bool changed = settingsFromJson(f.as<JsonObjectConst>(), t, true);
  CHECK(changed);
  CHECK_STR(t.efPassword, "NEU");
  CHECK_STR(t.efSn, "BK11ZABC");
  // Bereichsgrenzen
  JsonDocument g;
  g["bright"]["minPct"] = 0;
  g["display"]["rotateS"] = 1;
  g["system"]["hostname"] = "PV Monitor!";
  settingsFromJson(g.as<JsonObjectConst>(), t, true);
  CHECK(t.bright.minPct == 1);
  CHECK(t.rotateS == 3);
  CHECK_STR(t.hostname, "pv-monitor-");
}

// ---------------------------------------------------------------- 0.9.5
// Teiler mit LDR unten (umgekehrt angeschlossen), ADC sättigt wie beim ESP32-C3 bei ca. 2920 mV
static float divMv(float rLdr, float rp, float fixedR = 10000) {
  float bottom = rp > 0 ? 1.0f / (1.0f / rLdr + 1.0f / rp) : rLdr;
  float mv = 3300.0f * bottom / (bottom + fixedR);
  return mv > 2920 ? 2920 : mv;
}
static float rAtLux(float lux, const BrightnessSettings& s) { return s.ldrR10 * std::pow(lux / 10.0f, -s.ldrGamma); }

TEST(ldr_assist_extends_dark_range_and_calibrates_pull) {
  BrightnessSettings s;
  s.sensorInverted = true;
  s.ldrAssist = 1;
  s.pullR = 30000;  // Startwert falsch, echter Wert 45 kOhm
  const float realRp = 45000;
  LdrEstimator e;
  // Abends ~8 Lux: beide Messungen im genauen Bereich -> Wirkung erkannt, Widerstand nachgemessen
  for (int i = 0; i < 400; ++i) {
    float r = rAtLux(8, s);
    e.update({divMv(r, 0), divMv(r, realRp)}, s);
  }
  CHECK(e.assistState() == 1);
  CHECK(std::fabs(e.pullR() - realRp) < 3000);
  // Ohne Hilfe sind 1 Lux und 0,2 Lux beide am ADC-Anschlag (nicht unterscheidbar)
  CHECK(divMv(rAtLux(1, s), 0) > 2900 && divMv(rAtLux(0.2f, s), 0) > 2900);
  // Mit Hilfe: deutlich verschieden und nahe am echten Wert
  float l1 = e.update({divMv(rAtLux(1, s), 0), divMv(rAtLux(1, s), realRp)}, s);
  CHECK(e.usingAssist() && e.saturated());
  float l02 = e.update({divMv(rAtLux(0.2f, s), 0), divMv(rAtLux(0.2f, s), realRp)}, s);
  CHECK(l1 > 0.7f && l1 < 1.4f);
  CHECK(l02 > 0.1f && l02 < 0.35f);
  // Hell: ohne Hilfswiderstand gerechnet
  float l300 = e.update({divMv(rAtLux(300, s), 0), divMv(rAtLux(300, s), realRp)}, s);
  CHECK(!e.usingAssist() && l300 > 250 && l300 < 360);
  // Pull-Widerstand wirkt nicht (z. B. Pin-Eigenschaft): erkannt, keine Verfälschung
  LdrEstimator n;
  for (int i = 0; i < 300; ++i) {
    float r = rAtLux(8, s);
    n.update({divMv(r, 0), divMv(r, 0)}, s);
  }
  CHECK(n.assistState() == 2);
  float lx = n.update({divMv(rAtLux(8, s), 0), divMv(rAtLux(8, s), 0)}, s);
  CHECK(lx > 6 && lx < 10);
  // Aus: nur die einfache Messung zählt
  s.ldrAssist = 0;
  LdrEstimator o;
  float lo = o.update({divMv(rAtLux(1, s), 0), divMv(rAtLux(1, s), realRp)}, s);
  CHECK(!o.usingAssist() && lo > 0.5f && lo < 1.5f);
}

// Interner Widerstand des Chips steigt mit der Spannung: bei Dämmerlicht 31 kOhm gemessen, im Dunkeln höher. Bis 1.0.0
// wurde daraus im Dunkelbereich glatt 0 Lux, und nach jedem Neustart galt eine andere Skala.
static float assistMvReal(float rLdr) {
  float mv = 1800;
  for (int i = 0; i < 60; ++i) {  // Widerstand hängt von der Spannung ab: einpendeln
    float rp = 31000 + (mv > 1800 ? (mv - 1800) * 5.5f : 0);
    mv = 0.5f * mv + 0.5f * divMv(rLdr, rp);
  }
  return mv;
}
TEST(ldr_dark_range_never_flat_zero) {
  BrightnessSettings s;
  s.sensorInverted = true;
  auto feed = [&](LdrEstimator& e, float lux, int n) {
    float r = lux > 0 ? rAtLux(lux, s) : 1e9f, v = 0;
    for (int i = 0; i < n; ++i) v = e.update({divMv(r, 0), assistMvReal(r)}, s);
    return v;
  };
  LdrEstimator e;
  feed(e, 6.3f, 600);   // Abendlicht, wie am 20.12. gemessen (2228 mV)
  CHECK(std::fabs(e.pullR() - 31000) < 1500);
  feed(e, 0, 6000);     // eine Nacht im Dunkeln
  // Ab hier muss jede dunklere Stufe kleiner sein, nie 0, und „schummrig“ klar von „dunkel“ unterscheidbar
  float dark = feed(e, 0, 50), dim = feed(e, 0.7f, 50), dusk = feed(e, 3, 50);
  CHECK(dark > 0.02f && dark < 0.3f);
  CHECK(dim > 2 * dark);
  CHECK(dusk > 2 * dim);
  // Stufenlos: heller werdend steigt der Wert immer, auch beim Übergang zwischen beiden Messungen
  float last = 0;
  bool rising = true;
  for (float lux = 0.05f; lux < 60; lux *= 1.05f) {
    float v = feed(e, lux, 1);
    if (v < last) rising = false;
    last = v;
  }
  CHECK(rising);
  // Neustart: mit den gespeicherten Werten dieselbe Skala, die Schwellen passen weiter
  LdrEstimator n;
  n.restore(e.cal());
  float dim2 = feed(n, 0.7f, 50);
  CHECK(std::fabs(dim2 - dim) < 0.1f * dim);
  CHECK(!n.calChanged());  // nichts Neues gelernt: kein Schreibvorgang
  // Tageslicht: Der gemessene Widerstand wandert (am Gerät 21 bis 40 kOhm), die Skala im Dunkeln und der Speicher nicht
  for (int i = 0; i < 2000; ++i) n.update({divMv(rAtLux(25, s), 0), divMv(rAtLux(25, s), 21000)}, s);
  CHECK(n.pullR() < 25000 && !n.calChanged());
  CHECK(std::fabs(feed(n, 0.7f, 5) - dim2) < 0.03f * dim2);
  // Schwellen wie über „Jetzt-Wert übernehmen“: im Dunkeln aus, bei schummrigem Licht wieder an
  s.darkLux = dark * 1.3f;
  s.lightLux = dim * 0.75f;
  CHECK(s.lightLux > s.darkLux);
  BrightnessController c;
  BrightnessOut o;
  for (int i = 0; i < 2000; ++i) o = c.update(2920, 0.1f, s, false, false, feed(e, 0, 1));
  CHECK(!o.displayOn);
  for (int i = 0; i < 200; ++i) o = c.update(2920, 0.1f, s, false, false, feed(e, 0.7f, 1));
  CHECK(o.displayOn && o.pwmPct >= s.minPct);
  // Ein einzelner Ausreißer verstellt nichts
  LdrCal before = e.cal();
  e.update({2920, 3280}, s);
  CHECK(std::fabs(e.cal().top - before.top) < 0.002f * before.top);
  // Startwert in den Einstellungen geändert: neu lernen
  s.pullR = 50000;
  feed(e, 0.7f, 1);
  CHECK(e.cal().base == 50000 && e.cal().top <= 50000);
}

TEST(update_rejected_only_when_last_one_failed) {
  constexpr uint32_t E = 0xFFFFFFFFu;
  CHECK(!lastUpdateRejected(E, E, E, E));
  CHECK(!lastUpdateRejected(1, E, E, E));        // nur per USB bespielt
  CHECK(!lastUpdateRejected(5, 2, 4, 2));
  CHECK(lastUpdateRejected(5, 2, 6, 4));         // jüngstes abgebrochen: die alte Version läuft wieder
  CHECK(lastUpdateRejected(6, 3, 5, 2));
  CHECK(!lastUpdateRejected(7, 2, 6, 4));        // zweites Update gleich hinterher: das ältere zählt nicht
  CHECK(!lastUpdateRejected(7, 1, 6, 4));
}

TEST(zero_values_hide_without_flicker) {
  UiContext c;
  c.timeValid = true;
  c.today.date = 20261225;
  c.today.houseWh = 900;
  c.model.sun = {642, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.house = {310, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.soc = {0, Fresh::Ok, Origin::Ecoflow, 0};
  c.model.grid = {-300, Fresh::Ok, Origin::Shelly, 0};
  ZeroFilter z;
  const uint32_t sun = 1u << static_cast<int>(BigField::Sun);
  auto run = [&](float w, float s) {
    c.model.sun.w = w;
    for (float t = 0; t < s; t += 0.5f) c.zeroMask = z.update(c, 0.5f);
    return (c.zeroMask & sun) != 0;
  };
  LcdScreen s;
  CHECK(!run(642, 5));
  CHECK(!run(0, 55));  // kurze Null: noch da
  CHECK(!run(30, 2) && !run(0, 55));
  CHECK(run(0, 10));
  renderPage(PageId::Main, c, s);
  CHECK_STR(row(s, 0).c_str(), "Haus:          310 W");
  CHECK_STR(row(s, 1).substr(0, 12).c_str(), "Akku:    0 %");  // 0 % Akku bleibt
  CHECK_STR(row(s, 2).c_str(), "Einspeisung:   300 W");
  CHECK_STR(row(s, 3).c_str(), "                    ");
  // Dämmerung: Rauschen um die Grenze schaltet nichts um
  int changes = 0;
  bool last = true;
  for (int i = 0; i < 2000; ++i) {
    bool h = run(i % 2 ? 24.0f : 3.0f, 2);
    changes += h != last;
    last = h;
  }
  CHECK(changes == 0);
  CHECK(run(15, 600));   // zwischen 10 und 20 W: bleibt, wie es ist
  CHECK(!run(25, 6));
  CHECK(!run(15, 600));
  for (int i = 0; i < 2000; ++i) CHECK(!run(i % 2 ? 24.0f : 3.0f, 2));
  // Fehlender Wert ist nie 0
  run(0, 70);
  c.model.sun.fresh = Fresh::Missing;
  CHECK(!run(0, 100));
  renderPage(PageId::Main, c, s);
  CHECK(row(s, 0).substr(0, 6) == "Sonne:");
  // Seite „Heute“: nur Verbrauch ist über 0
  renderPage(PageId::Today, c, s);
  CHECK(row(s, 0).substr(0, 10) == "Verbrauch:");
  CHECK_STR(row(s, 1).c_str(), "                    ");
  c.zeroMask = kTodayMask;  // alles 0: Nullen statt leerem Bild
  renderPage(PageId::Today, c, s);
  CHECK(row(s, 3).substr(0, 12) == "Einspeisung:");
}

TEST(zero_start_page_hands_over_and_returns) {
  const uint8_t sunBig = kSlotBig0, houseBig = kSlotBig0 + 1;
  const uint8_t order[] = {sunBig, houseBig};
  for (int rot : {0, 5}) {
    PageRotator p;
    p.configure(order, 2, rot);
    p.setIdle(0, 0);
    p.tick(0.5f, false, E_NONE);
    CHECK(p.current() == sunBig);
    p.setIdle(0, 1u << sunBig);  // Sonne 0: Haus übernimmt, auch beim Durchblättern
    for (int i = 0; i < 100; ++i) {
      p.tick(0.5f, false, E_NONE);
      CHECK(p.current() == houseBig);
    }
    p.next(false);
    CHECK(p.current() == houseBig);
    p.resume();
    p.setIdle(0, 0);  // Sonne wieder da
    bool back = false;
    for (int i = 0; i < 20; ++i) {
      p.tick(0.5f, false, E_NONE);
      back = back || p.current() == sunBig;
    }
    CHECK(back);
    p.setIdle(0, (1u << sunBig) | (1u << houseBig));  // alles 0: zeigt die Startseite statt nichts
    p.tick(0.5f, false, E_NONE);
    CHECK(p.current() == sunBig);
    p.setIdle(1u << sunBig, 0);  // Wert fehlt: Startseite bleibt und zeigt „--“
    p.home();
    p.tick(0.5f, false, E_NONE);
    CHECK(p.current() == sunBig);
  }
}

TEST(page_rotator_web_step_and_preview) {
  PageRotator p;
  configureMask(p, (1 << 0) | (1 << 1) | (1 << 4), 0);  // Standard, Heute, Info
  p.step(+1, false, false);
  CHECK(p.currentPage() == PageId::Today);
  p.step(-1, false, false);
  CHECK(p.currentPage() == PageId::Main);
  p.step(-1, false, false);
  CHECK(p.currentPage() == PageId::Info);
  // Vorschau ausgeschalteter Seiten: nach der Folge kommen alle übrigen (Großanzeige, einzelne Großwerte …)
  p.step(+1, false, true);  // Info (letzte der Folge) -> erste Großansicht (Tipp ohne Überschuss übersprungen)
  CHECK(p.currentPage() == PageId::Big && p.current() == kSlotBig0 + 0 && p.position() == -1);
  p.tick(1, false, E_NONE);
  CHECK(p.current() == kSlotBig0 + 0);  // Vorschau bleibt stehen
  p.step(+1, false, true);
  CHECK(p.current() == kSlotBig0 + 1 && p.currentPage() == PageId::Big);
  p.step(-1, false, true);
  p.step(-1, false, true);
  CHECK(p.currentPage() == PageId::Info);
  // nach der Rückkehrzeit wieder Startseite
  p.step(+1, false, true);
  for (int i = 0; i < 130; ++i) p.tick(1, false, E_NONE);
  CHECK(p.currentPage() == PageId::Main);
}

TEST(page_order_free_with_single_big_values) {
  // Startseite frei wählbar, einzelne Großwerte als eigene Seiten, Reihenfolge wie gewählt
  uint8_t o[] = {static_cast<uint8_t>(kSlotBig0 + 3), 1, static_cast<uint8_t>(kSlotBig0 + 0), 0};  // Akku groß, Heute, Sonne groß, Hauptwerte
  PageRotator r;
  r.configure(o, 4, 10);
  r.tick(0.1f, false, E_NONE);
  CHECK(r.current() == kSlotBig0 + 3 && r.position() == 0);
  for (int i = 0; i < 10; ++i) r.tick(1, false, E_NONE);
  CHECK(r.current() == 1);
  // Sonne groß ohne Aussage (nachts) wird übersprungen
  r.setIdle(1u << (kSlotBig0 + 0));
  for (int i = 0; i < 10; ++i) r.tick(1, false, E_NONE);
  CHECK(r.current() == 0 && r.position() == 3);
  // Startseite wird nie übersprungen, auch wenn sie „ohne Aussage“ ist
  r.setIdle(1u << (kSlotBig0 + 3));
  for (int i = 0; i < 10; ++i) r.tick(1, false, E_NONE);
  CHECK(r.current() == kSlotBig0 + 3);
  // ohne Durchblättern: immer die Startseite, nach Blättern von Hand dorthin zurück
  r.configure(o, 4, 0);
  r.setIdle(0);
  r.next(false);
  CHECK(r.current() == 1);
  r.resume();
  CHECK(r.current() == kSlotBig0 + 3);
  r.next(false);
  r.home();  // Doppelklick „zur Startseite“
  CHECK(r.current() == kSlotBig0 + 3 && r.holdLeftS() == -1);
  // Bereinigen: doppelte/ungültige raus, Tipp nie Startseite, nie leer
  uint8_t bad[] = {3, 3, 99, 1, 2, 17, 17};  // 2 = „im Wechsel“, gibt es nicht mehr
  int n = normalizePageOrder(bad, 7);
  CHECK(n == 3 && bad[0] == 1 && bad[1] == 3 && bad[2] == 17);
  uint8_t onlyTip[kPageSlots] = {3};
  CHECK(normalizePageOrder(onlyTip, 1) == 2 && onlyTip[0] == 0 && onlyTip[1] == 3);
  CHECK(normalizePageOrder(onlyTip, 0) == 1 && onlyTip[0] == 0);
}

TEST(backup_roundtrip_keeps_every_setting) {
  Settings a;
  std::strcpy(a.wifiSsid, "Netz");
  a.wifiTxQdBm = 34;
  a.efMode = EcoflowMode::OpenApi;
  std::strcpy(a.efSn, "BK11ZTEST");
  std::strcpy(a.efApiHost, "api-a.ecoflow.com");
  a.openApiPollS = 30;
  a.consentGiven = true;
  a.shellyEnabled = true;
  std::strcpy(a.shellyHost, "192.168.1.50");
  std::strcpy(a.shellyUser, "ich");
  a.shellyPollMs = 2500;
  a.shellyGen = ShellyGenPref::Gen2Plus;
  a.shellyMask = 5;
  a.shellyKind = 2;
  a.calc.gridSource = GridSource::ShellyOnly;
  a.calc.houseMode = HouseMode::Calculated;
  a.calc.invertShelly = a.calc.invertBattery = a.calc.invertStream = a.calc.invertEfGrid = true;
  a.calc.efOldS = 90;
  a.calc.efMissingS = 400;
  a.calc.shOldS = 20;
  a.calc.shMissingS = 70;
  a.calc.smoothing = 0.5f;
  a.calc.schukoInHouse = true;
  a.lcdRom = LcdRom::A02;
  a.lcdAddr = 0x3F;
  a.pageCount = 4;
  a.pageOrder[0] = 16 + 3;  // Akku groß als Startseite
  a.pageOrder[1] = 0;
  a.pageOrder[2] = 3;
  a.pageOrder[3] = 4;
  a.rotateS = 20;
  a.showBattPower = true;
  a.buttonDouble = 3;
  a.bigSkipIdle = false;
  a.tipThresholdW = 700;
  a.tipMinMinutes = 25;
  a.pageTiming.msgOnS = 7;
  a.pageTiming.msgOffS = 9;
  a.pageTiming.tipAltS = 15;
  a.pageTiming.manualReturnS = 200;
  a.webPageNav = false;
  a.webPageWake = true;
  a.webPageAll = true;
  a.lcdColor = 3;
  for (int i = 0; i < kLedConds; ++i) {
    a.led.rules[i].pattern = static_cast<LedPattern>(i % kLedPatterns);
    a.led.rules[i].prio = static_cast<uint8_t>(40 + i);
  }
  a.led.maxPct = 70;
  a.led.dimPct = 20;
  a.led.exportW = 123;
  a.led.sunW = 77;
  a.led.houseHighW = 2500;
  a.led.socLowPct = 15;
  a.led.socFullPct = 95;
  a.led.followDisplay = false;
  a.led.nightPct = 7;
  a.led.nightPattern = true;
  a.led.importOnW = 150;
  a.led.importOffW = 60;
  BrightnessSettings& b = a.bright;
  b.minPct = 5;
  b.maxPct = 90;
  b.luxLow = 3;
  b.luxHigh = 500;
  b.darkLux = 0.4f;
  b.darkDelayS = 60;
  b.lightLux = 1.5f;
  b.lightDelayS = 4;
  b.filterS = 3;
  b.rampPctS = 20;
  b.stepPct = 6;
  b.wakePct = 30;
  b.wakeS = 45;
  b.fallbackPct = 60;
  b.sensorInverted = true;
  b.sensorEnabled = false;
  b.ldrR10 = 20000;
  b.ldrGamma = 0.8f;
  b.fixedR = 4700;
  b.ldrAssist = 2;
  b.pullR = 50000;
  a.nightEnabled = true;
  a.nightStartMin = 22 * 60;
  a.nightEndMin = 7 * 60;
  std::strcpy(a.tz, "GMT0BST,M3.5.0/1,M10.5.0");
  std::strcpy(a.ntpServer, "fritz.box");
  std::strcpy(a.hostname, "pv-oma");
  a.restartHour = 3;
  a.clampAll();
  JsonDocument d1;
  settingsToJson(a, d1.to<JsonObject>());
  std::string j1;
  serializeJson(d1, j1);
  // Gerät mit Werkseinstellungen: Sicherung einspielen (ohne Geheimnisse, wie /api/restore)
  JsonDocument in;
  CHECK(!deserializeJson(in, j1));
  Settings b2;
  settingsFromJson(in.as<JsonObjectConst>(), b2, false);
  JsonDocument d2;
  settingsToJson(b2, d2.to<JsonObject>());
  std::string j2;
  serializeJson(d2, j2);
  CHECK(j1 == j2);
  if (j1 != j2) std::printf("  vorher:  %s\n  nachher: %s\n", j1.c_str(), j2.c_str());
  // Kaputte Werte aus einer manipulierten Datei werden begrenzt
  JsonDocument bad;
  bad["shelly"]["gen"] = 9;
  bad["display"]["addr"] = 0x50;
  bad["led"]["nightPct"] = 99;
  bad["shelly"]["mask"] = 8;
  bad["shelly"]["kind"] = 9;
  bad["bright"]["ldrAssist"] = 7;
  bad["system"]["restartHour"] = 256;  // als int8_t wäre das 0 = Mitternacht
  bad["system"]["tz"] = "";
  bad["system"]["ntp"] = "";
  settingsFromJson(bad.as<JsonObjectConst>(), b2, false);
  CHECK(b2.shellyGen == ShellyGenPref::Auto && b2.lcdAddr == 0 && b2.led.nightPct == 30 && b2.shellyMask == 7 && b2.shellyKind == 0 && b2.bright.ldrAssist == 2);
  CHECK(b2.restartHour == -1);
  CHECK(!std::strcmp(b2.tz, Settings().tz) && !std::strcmp(b2.ntpServer, "pool.ntp.org"));
}

TEST(led_night_light_glows_when_display_off) {
  LedSettings s;
  StatusLed led;
  Model m;
  LedInput in;
  in.displayOn = false;
  in.displayPct = 0;
  in.nowMs = 1000;
  s.nightPct = 4;
  CHECK(led.update(s, m, in) == 4);  // ruhiges Glimmen
  s.nightPct = 0;
  CHECK(led.update(s, m, in) == 0);  // wie früher: aus
  // Mit Muster: Störung blitzt nachts nur schwach (zwischen 35 und 100 % des Nachtlichts)
  s.nightPct = 10;
  s.nightPattern = true;
  in.message = E_WIFI;
  in.errorMask = 1u << E_WIFI;
  int lo = 100, hi = 0;
  for (uint64_t t = 0; t < 4000; t += 50) {
    in.nowMs = 1000 + t;
    int v = led.update(s, m, in);
    lo = v < lo ? v : lo;
    hi = v > hi ? v : hi;
  }
  CHECK(hi <= 10 && lo >= 3);
  // Display an: normale Helligkeit, Nachtlicht spielt keine Rolle
  in.displayOn = true;
  in.displayPct = 100;
  s.nightPattern = false;
  in.message = E_NONE;
  in.errorMask = 0;
  s.rules[static_cast<int>(LedCond::Always)].pattern = LedPattern::On;
  CHECK(led.update(s, m, in) == s.maxPct);
}

TEST(simulator_energy_balance_and_limits) {
  for (int sc = 0; sc < kSimScenarios; ++sc) {
    Simulator sim;
    sim.begin(static_cast<uint8_t>(sc), 0, 172, 1234 + sc);
    float socMin = 100, socMax = 0, maxStream = 0, exportMin = 0, nightPv = 0, pvWh = 0;
    for (int i = 0; i < 24 * 60; ++i) {  // ein Tag in Minutenschritten
      sim.step(60);
      const SimOutput& o = sim.out();
      float sum = o.pv[0] + o.pv[1] + o.pv[2] + o.pv[3];
      CHECK(std::fabs(sum - o.pvSum) < 1);
      CHECK(std::fabs(o.pvSum - o.stream - o.batt - o.schuko1 - o.schuko2) < 2);  // Leistung geht nicht verloren
      CHECK(std::fabs(o.grid - (o.house - o.stream)) < 10);
      CHECK(std::fabs(o.phaseW[0] + o.phaseW[1] + o.phaseW[2] - o.grid) < 1);  // Phasen ergeben die Summe
      CHECK(o.phaseV[0] > 215 && o.phaseV[0] < 245);
      for (float p : o.pv) CHECK(p >= 0 && p <= 500);
      CHECK(o.stream >= 0 && o.stream <= 800.5f);
      CHECK(o.batt <= 1200.5f);
      CHECK(o.house >= 100 && o.house < 12000);
      CHECK(o.rssi < -40 && o.rssi > -80);
      float mod = sim.minuteOfDay();
      if (mod < 180 || mod > 1380) nightPv += o.pvSum;
      socMin = o.soc < socMin ? o.soc : socMin;
      socMax = o.soc > socMax ? o.soc : socMax;
      maxStream = o.stream > maxStream ? o.stream : maxStream;
      exportMin = o.grid < exportMin ? o.grid : exportMin;
      pvWh += o.pvSum / 60;
    }
    CHECK(sim.dayIndex() == 1);
    CHECK(nightPv == 0);
    CHECK(socMin >= 9 && socMax <= 100);
    CHECK(pvWh > 300);  // auch ein trüber Sommertag liefert etwas
    if (sc == static_cast<int>(SimScenario::BattFull)) CHECK(exportMin < -100);  // voller Akku: Einspeisung
  }
}

TEST(lcd_shows_simulation_clearly) {
  UiContext c;
  c.model.sun.fresh = Fresh::Ok;
  c.model.sun.w = 500;
  LcdScreen s;
  renderPage(PageId::Main, c, s);
  CHECK(row(s, 0).find("Sonne") != std::string::npos);
  c.simActive = true;
  c.simBanner = true;
  renderPage(PageId::Main, c, s);
  CHECK(row(s, 0).find("SIMULATION") != std::string::npos);
  CHECK(row(s, 1).find("Haus") != std::string::npos);  // übrige Zeilen bleiben
  c.simHour = 14;
  c.simMinute = 5;
  renderPage(PageId::Info, c, s);
  CHECK(row(s, 0).find("SIMULATION  14:05") != std::string::npos);
}

TEST(shelly_full_readings_all_generations) {
  ShellyReading r;
  // Gen1 3EM: emeters wie /status (Feldnamen wie die MQTT-Themen emeter/N/power, total, total_returned …)
  const char* g1 = R"({"emeters":[{"power":100.5,"pf":0.9,"current":0.5,"voltage":230.1,"is_valid":true,"total":1000.5,"total_returned":200},
    {"power":-50,"pf":0.8,"current":0.3,"voltage":231,"is_valid":true,"total":500,"total_returned":100},
    {"power":10,"pf":1,"current":0.1,"voltage":229,"is_valid":true,"total":10,"total_returned":0}],"total_power":60.5})";
  CHECK(parseShellyGen1Full(g1, std::strlen(g1), 7, r));
  CHECK(r.n == 3 && r.ok[0] && r.ok[2] && !r.meterFailure);
  CHECK_NEAR(r.totalW, 60.5, 0.01);
  CHECK_NEAR(r.v[1], 231, 0.01);
  CHECK(r.hasEnergy);
  CHECK_NEAR(r.importWh, 1510.5, 0.01);
  CHECK_NEAR(r.exportWh, 300, 0.01);
  CHECK(parseShellyGen1Full(g1, std::strlen(g1), 1 | 4, r));  // nur L1 und L3
  CHECK_NEAR(r.totalW, 110.5, 0.01);
  CHECK_NEAR(r.importWh, 1010.5, 0.01);
  // Gen1 Shelly EM (2 Kanäle, ohne total_power): Summe selbst bilden; is_valid=false -> Messfehler
  const char* em1 = R"({"emeters":[{"power":200,"voltage":230,"is_valid":true},{"power":30,"voltage":230,"is_valid":false}]})";
  CHECK(parseShellyGen1Full(em1, std::strlen(em1), 7, r));
  CHECK(r.n == 2 && r.meterFailure && !r.hasEnergy);
  CHECK_NEAR(r.totalW, 230, 0.01);
  CHECK(parseShellyGen1Full(em1, std::strlen(em1), 1, r) && !r.meterFailure);  // nur Kanal 1 zählt
  CHECK(!parseShellyGen1Full("{\"uptime\":5}", 12, 7, r));
  // Gen2 EM.GetStatus: Beispiel aus der offiziellen Doku (dort steht für Phase C "c_active_power")
  const char* em = R"({"id":0,"a_current":4.029,"a_voltage":236.1,"a_act_power":951.2,"a_aprt_power":951.9,"a_pf":1,"a_freq":50,
    "b_current":4.027,"b_voltage":236.201,"b_act_power":-951.1,"b_aprt_power":951.8,"b_pf":1,"b_freq":50,
    "c_current":3.03,"c_voltage":236.402,"c_active_power":715.4,"c_aprt_power":716.2,"c_pf":1,"c_freq":50,
    "n_current":11.029,"total_current":11.083,"total_act_power":2484.782,"total_aprt_power":2486.7,"user_calibrated_phase":[],"errors":["phase_sequence"]})";
  CHECK(parseShellyEmFull(em, std::strlen(em), 7, r));
  CHECK_NEAR(r.totalW, 2484.782, 0.001);  // alle Phasen: Summe des Shelly
  CHECK(r.ok[0] && r.ok[1] && !r.ok[2]);
  CHECK_NEAR(r.freq, 50, 0.01);
  CHECK(!r.meterFailure);
  CHECK_STR(r.note, "phase_sequence");
  CHECK(parseShellyEmFull(em, std::strlen(em), 3, r));
  CHECK_NEAR(r.totalW, 0.1, 0.001);
  const char* bad = R"({"id":0,"a_act_power":0,"total_act_power":0,"errors":["power_meter_failure"]})";
  CHECK(parseShellyEmFull(bad, std::strlen(bad), 7, r) && r.meterFailure);
  const char* ed = R"({"id":0,"a_total_act_energy":1,"total_act":12345.6,"total_act_ret":789.1})";
  CHECK(parseShellyEmData(ed, std::strlen(ed), r) && r.hasEnergy);
  CHECK_NEAR(r.importWh, 12345.6, 0.01);
  // Gen2 EM1-Kanäle in Shelly.GetStatus (Pro EM, EM Gen3, Pro 3EM einphasig)
  const char* st = R"({"sys":{"uptime":5},"em1:0":{"id":0,"current":2.1,"voltage":230,"act_power":-480,"pf":0.99,"freq":50},
    "em1:1":{"id":1,"current":0.4,"voltage":230,"act_power":90,"errors":["out_of_range:current"]},
    "em1data:0":{"id":0,"total_act_energy":5000,"total_act_ret_energy":7000},"em1data:1":{"id":1,"total_act_energy":10,"total_act_ret_energy":0}})";
  CHECK(parseShellyEm1Full(st, std::strlen(st), 7, r));
  CHECK(r.n == 2 && r.ok[0] && !r.ok[1] && r.hasEnergy);
  CHECK_NEAR(r.totalW, -390, 0.01);
  CHECK_NEAR(r.exportWh, 7000, 0.01);
  CHECK(parseShellyEm1Full(st, std::strlen(st), 1, r));
  CHECK_NEAR(r.totalW, -480, 0.01);
  CHECK(!parseShellyEm1Full(R"({"sys":{}})", 10, 7, r));
}

TEST(send_buffer_packs_small_writes) {
  struct Sink {
    std::string all;
    std::vector<size_t> sizes;
    int failAt = -1;
  } k;
  auto fn = [](void* c, const char* p, size_t n) {
    auto* s = static_cast<Sink*>(c);
    if (s->failAt == static_cast<int>(s->sizes.size())) return false;
    s->all.append(p, n);
    s->sizes.push_back(n);
    return true;
  };
  SendBuffer<16> b;
  b.begin(fn, &k);
  std::string want;
  for (const char* p : {"HTTP/1.1 200\r\n", "ETag", ": ", "x", "\r\n", "\r\n"}) {
    CHECK(b.write(p, std::strlen(p)));
    want += p;
  }
  CHECK(k.sizes.size() == 1 && k.sizes[0] == 16);  // erst ein volles Paket ist draußen
  std::string big(50, 'q');
  want += big;
  CHECK(b.write(big.data(), big.size()));
  CHECK(b.flush());
  CHECK(k.all == want);  // Reihenfolge und Inhalt unverändert
  for (size_t i = 0; i + 1 < k.sizes.size(); ++i) CHECK(k.sizes[i] == 16);
  // Fehler bleibt bestehen, bis eine neue Antwort beginnt
  Sink f;
  f.failAt = 1;
  b.begin(fn, &f);
  CHECK(!b.write(big.data(), big.size()));
  CHECK(!b.write("a", 1));
  CHECK(!b.flush());
  CHECK(f.all.size() == 16);
  b.begin(fn, &k);
  b.write("rest", 4);
  b.discard();
  CHECK(b.flush() && b.ok());
  CHECK(k.all == want);
}

// Der Hotspot per Taste schloss erst sofort (bis 0.9.22), dann nie (0.9.23 bis 0.9.29)
TEST(hotspot_closes_by_itself) {
  constexpr uint64_t kMin = 60000;
  // Durchläufe alle 0,5 s wie auf dem Gerät; liefert die Minute, in der er schließt (-1 = gar nicht)
  auto run = [](HotspotTimer& h, uint64_t from, int minutes, bool byUser, bool wlan, int stations) {
    for (uint64_t t = from; t < from + minutes * kMin; t += 500)
      if (h.tick(t, byUser, wlan, stations)) return static_cast<int>((t - from + kMin / 2) / kMin);  // gerundet
    return -1;
  };
  uint64_t t0 = 1000 * kMin;
  HotspotTimer a;
  a.request(t0);
  CHECK(!a.tick(t0, true, true, 0));  // nicht sofort
  CHECK(run(a, t0, 60, true, true, 0) == 5);
  HotspotTimer b;  // Handy bleibt verbunden: spätestens nach 20 min
  b.request(t0);
  CHECK(run(b, t0, 60, true, true, 1) == 20);
  HotspotTimer c;  // Taste kurz, während noch ein Handy verbunden ist: sobald es weg ist
  c.request(t0);
  c.done();
  CHECK(run(c, t0, 3, true, true, 1) == -1);
  CHECK(c.tick(t0 + 3 * kMin, true, true, 0));
  c.request(t0 + 4 * kMin);  // erneut 5 s gedrückt: wieder volle Frist
  CHECK(run(c, t0 + 4 * kMin, 60, true, true, 0) == 5);
  HotspotTimer d;  // Ersteinrichtung: ohne WLAN immer offen, die Frist zählt ab der Verbindung
  CHECK(run(d, t0, 120, true, false, 0) == -1);
  CHECK(run(d, t0 + 120 * kMin, 60, true, true, 1) == 20);
  HotspotTimer e;  // wegen Ausfall geöffnet: zu, sobald das WLAN zurück ist
  CHECK(run(e, t0, 30, false, false, 1) == -1);
  CHECK(e.tick(t0 + 30 * kMin, false, true, 1));
}

TEST(memory_gate_waits_only_when_useful) {
  MemoryGate g;
  auto answer = [&](size_t freeBytes) {
    g.begin();
    for (int packet = 0; packet < 4; ++packet)
      while (g.wait(freeBytes, 25)) {}
    return g.waitedMs();
  };
  CHECK(answer(45000) == 0u);
  CHECK(answer(15000) == 2500u);  // zuerst abwarten: vielleicht nur ein TLS-Aufbau
  uint32_t sum = 0;
  for (int i = 0; i < 4; ++i) sum += answer(15000);  // Seite, Sitzung, Einstellungen, Status
  CHECK(sum == 400u);                               // bis 0.9.29: 10 s
  CHECK(answer(30000) == 0u);
  CHECK(answer(15000) == 2500u);  // erholt: wieder normal
}

int main() { return tt::runAll(); }
