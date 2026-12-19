// Alle Messgrößen, die der PV Monitor kennt. Rohwerte stehen im Vorzeichen
// der Quelle; die Umrechnung auf die internen Konventionen macht calc.cpp.
#pragma once
#include <cstdint>

namespace pv {

enum class Field : uint8_t {
  // EcoFlow Stream (Namen wie in der App-API / Open API)
  EfCmsBattSoc = 0,     // cmsBattSoc  [%]
  EfBmsBattSoc,         // bmsBattSoc (Feld 242) [%] Akkustand dieses einzelnen Geräts
  EfBattPower,          // powGetBpCms [W]  (+ = lädt, aus Referenzdaten abgeleitet)
  EfChgDsgState,        // cmsChgDsgState  0 = ruht, 1 = entlädt, 2 = lädt
  EfPvSum,              // powGetPvSum [W]
  EfPv1,                // powGetPv  [W]
  EfPv2,                // powGetPv2 [W]
  EfPv3,                // powGetPv3 [W]
  EfPv4,                // powGetPv4 [W]
  EfSysGrid,            // powGetSysGrid [W] (+ = Bezug, am Zähler/Smart Meter)
  EfSysLoad,            // powGetSysLoad [W] Hausverbrauch laut EcoFlow
  EfGridConn,           // gridConnectionPower [W] (+ = Stream liefert ins Haus)
  EfSysGridConn,        // sysGridConnectionPower [W] (Summe aller Streams)
  EfSchuko1,            // powGetSchuko1 [W] Steckdose 1 der Stream
  EfSchuko2,            // powGetSchuko2 [W] Steckdose 2 der Stream
  EfMasterState,        // distributedDeviceStatus 0 = Wahl, 1 = Haupt, 2 = Neben
  EfDeviceCount,        // gridSysDeviceCnt
  EfWifiRssi,           // moduleWifiRssi [dBm]
  EfPackSoc,            // BMS-Herzschlag 32/50 Feld 6 [%] (letzter Ersatz; weicht von 242 um ~1 % ab)
  // Shelly
  ShellyGrid,           // Summe aller Phasen [W] (+ = Bezug)
  Count
};

constexpr int kFieldCount = static_cast<int>(Field::Count);

const char* fieldName(Field f);

}  // namespace pv
