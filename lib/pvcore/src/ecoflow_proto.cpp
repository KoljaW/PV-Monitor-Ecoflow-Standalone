#include "ecoflow_proto.h"

#include <cmath>
#include <cstring>

#include "pb_reader.h"

namespace pv {

const char* fieldName(Field f) {
  switch (f) {
    case Field::EfCmsBattSoc: return "cmsBattSoc";
    case Field::EfBmsBattSoc: return "bmsBattSoc";
    case Field::EfPackSoc: return "bmsHeartbeatSoc";
    case Field::EfBattPower: return "powGetBpCms";
    case Field::EfChgDsgState: return "cmsChgDsgState";
    case Field::EfPvSum: return "powGetPvSum";
    case Field::EfPv1: return "powGetPv";
    case Field::EfPv2: return "powGetPv2";
    case Field::EfPv3: return "powGetPv3";
    case Field::EfPv4: return "powGetPv4";
    case Field::EfSysGrid: return "powGetSysGrid";
    case Field::EfSysLoad: return "powGetSysLoad";
    case Field::EfGridConn: return "gridConnectionPower";
    case Field::EfSysGridConn: return "sysGridConnectionPower";
    case Field::EfSchuko1: return "powGetSchuko1";
    case Field::EfSchuko2: return "powGetSchuko2";
    case Field::EfMasterState: return "distributedDeviceStatus";
    case Field::EfDeviceCount: return "gridSysDeviceCnt";
    case Field::EfWifiRssi: return "moduleWifiRssi";
    case Field::ShellyGrid: return "shellyTotalPower";
    default: return "?";
  }
}

void EcoflowParseResult::add(Field f, float v) {
  if (!std::isfinite(v)) return;  // NaN/Inf nie übernehmen
  for (int i = 0; i < count; ++i) {
    if (updates[i].field == f) {  // späterer Rahmen gewinnt
      updates[i].value = v;
      return;
    }
  }
  if (count < kMaxUpdates) updates[count++] = {f, v};
}

bool EcoflowParseResult::has(Field f, float* out) const {
  for (int i = 0; i < count; ++i) {
    if (updates[i].field == f) {
      if (out) *out = updates[i].value;
      return true;
    }
  }
  return false;
}

namespace {

// cmd_func 254 / cmd_id 21: DisplayPropertyUpload
struct FieldMap {
  uint32_t number;
  Field field;
  bool isFloat;  // sonst Varint
};

constexpr FieldMap kDisplayFields[] = {
    {242, Field::EfBmsBattSoc, true},   {262, Field::EfCmsBattSoc, true},
    {282, Field::EfChgDsgState, false}, {361, Field::EfPv1, true},
    {70, Field::EfPv2, true},           {996, Field::EfPv3, true},
    {997, Field::EfPv4, true},          {515, Field::EfSysGrid, true},
    {516, Field::EfSysLoad, true},      {517, Field::EfPvSum, true},
    {518, Field::EfBattPower, true},    {602, Field::EfWifiRssi, true},
    {616, Field::EfGridConn, true},     {758, Field::EfDeviceCount, false},
    {990, Field::EfMasterState, false}, {992, Field::EfSysGridConn, true},
    {1210, Field::EfSchuko1, true},     {1211, Field::EfSchuko2, true},
};

bool decodeDisplayProperty(const uint8_t* d, size_t l, EcoflowParseResult& tmp) {
  PbReader r(d, l);
  PbField f;
  while (r.next(f)) {
    for (const auto& m : kDisplayFields) {
      if (m.number != f.number) continue;
      if (m.isFloat && f.type == WireType::Fixed32) {
        float v = f.asFloat();
        // Echter Mitschnitt (Hauptgerät): 992/1003 kommen als 0x80000001 (= -1,4e-45) -> sonst "-0 W"/"nimmt 0 W"
        if (std::fabs(v) < 0.01f) v = 0.0f;
        tmp.add(m.field, v);
      }
      else if (!m.isFloat && f.type == WireType::Varint) tmp.add(m.field, static_cast<float>(f.asUint32()));
      // falscher Wire-Typ: Feld ignorieren (Protokolländerung?)
      break;
    }
  }
  return r.ok();
}

// cmd_func 32 / cmd_id 50: BMSHeartBeatReport, nur soc (Feld 6, uint32)
bool decodeBmsHeartbeat(const uint8_t* d, size_t l, EcoflowParseResult& tmp) {
  PbReader r(d, l);
  PbField f;
  while (r.next(f)) {
    if (f.number == 6 && f.type == WireType::Varint) {
      uint32_t soc = f.asUint32();
      // Eigenes Feld: echter Mitschnitt (BK11) zeigt 25 hier vs. 26,0 in Feld 242 -> sonst springt die Anzeige
      if (soc <= 100) tmp.add(Field::EfPackSoc, static_cast<float>(soc));
    }
  }
  return r.ok();
}

bool skipOnly(const uint8_t* d, size_t l) {  // nur Struktur prüfen
  PbReader r(d, l);
  PbField f;
  while (r.next(f)) {
  }
  return r.ok();
}

constexpr size_t kScratch = 4096;  // passt zum MQTT-Puffer (4 KB): größere Nutzdaten kommen gar nicht an
uint8_t g_scratch[kScratch];  // nicht reentrant: nur aus der EcoFlow-Aufgabe nutzen

}  // namespace

void parseEcoflowPayload(const uint8_t* payload, size_t len, EcoflowParseResult& out) {
  out = EcoflowParseResult();
  if (!payload || len == 0) {
    out.malformed = true;
    return;
  }
  EcoflowParseResult tmp;
  PbReader top(payload, len);
  PbField hf;
  while (top.next(hf)) {
    if (hf.number != 1 || hf.type != WireType::LengthDelimited) continue;
    tmp.frames++;
    // Header lesen
    const uint8_t* pdata = nullptr;
    size_t plen = 0;
    int64_t src = -1, encType = 0, cmdFunc = -1, cmdId = -1, seq = 0;
    bool codeMinus2 = false;
    PbReader hr(hf.data, hf.len);
    PbField f;
    while (hr.next(f)) {
      switch (f.number) {
        case 1: if (f.type == WireType::LengthDelimited) { pdata = f.data; plen = f.len; } break;
        case 2: if (f.type == WireType::Varint) src = f.asInt32(); break;
        case 6: if (f.type == WireType::Varint) encType = f.asInt32(); break;
        case 8: if (f.type == WireType::Varint) cmdFunc = f.asInt32(); break;
        case 9: if (f.type == WireType::Varint) cmdId = f.asInt32(); break;
        case 14: if (f.type == WireType::Varint) seq = f.asInt32(); break;
        case 22:
          if (f.type == WireType::LengthDelimited && f.len == 2 && f.data[0] == '-' && f.data[1] == '2') codeMinus2 = true;
          break;
        default: break;
      }
    }
    if (!hr.ok()) {
      out.malformed = true;
      return;
    }
    if (codeMinus2) tmp.offlineHint = true;
    tmp.lastCmdFunc = static_cast<int>(cmdFunc);
    tmp.lastCmdId = static_cast<int>(cmdId);
    if (!pdata || plen == 0) continue;
    if (plen > kScratch) {  // unerwartet groß: verwerfen
      tmp.unknownFrames++;
      continue;
    }
    std::memcpy(g_scratch, pdata, plen);
    if (encType == 1 && src != 32) {
      uint8_t k = static_cast<uint8_t>(seq & 0xFF);
      for (size_t i = 0; i < plen; ++i) g_scratch[i] ^= k;
    }
    bool ok;
    if (cmdFunc == 254 && cmdId == 21) {
      ok = decodeDisplayProperty(g_scratch, plen, tmp);
      tmp.knownFrames++;
    } else if (cmdFunc == 32 && cmdId == 50) {
      ok = decodeBmsHeartbeat(g_scratch, plen, tmp);
      tmp.knownFrames++;
    } else {
      ok = skipOnly(g_scratch, plen);
      tmp.unknownFrames++;
    }
    if (!ok) {
      out.malformed = true;
      return;
    }
  }
  if (!top.ok() || tmp.frames == 0) {
    out.malformed = true;
    return;
  }
  out = tmp;
}

size_t buildLatestQuotasRequest(uint8_t* buf, size_t cap, uint32_t seq) {
  uint8_t hdr[48];
  PbWriter h(hdr, sizeof hdr);
  h.varintField(2, 32);   // src
  h.varintField(3, 32);   // dest
  h.varintField(14, seq); // seq
  h.stringField(23, "ios");  // from
  if (!h.ok()) return 0;
  PbWriter w(buf, cap);
  w.bytesField(1, hdr, h.size());
  return w.ok() ? w.size() : 0;
}

}  // namespace pv
