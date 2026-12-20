// Austauschbare EcoFlow-Datenquelle. Alle Quellen LESEN NUR.
//  - AppSource:  inoffizieller App-Zugang (E-Mail/Passwort -> MQTT/TLS, Protobuf)
//  - OpenApiSource: offizielle Entwickler-API (Access-/Secret-Key, HTTPS/JSON)
//  - SimSource: Simulation (Experte), ersetzt EcoFlow UND Shelly, nur im Arbeitsspeicher
#pragma once
#include "app_state.h"
#include "ecoflow_proto.h"

class EcoflowSource {
 public:
  virtual ~EcoflowSource() = default;
  virtual const char* name() const = 0;
  // Wird in der EcoFlow-Aufgabe ständig aufgerufen; darf blockieren (TLS),
  // aber nie länger als ein paar Sekunden am Stück.
  virtual void loop(const pv::Settings& cfg) = 0;
  virtual void stop() {}
  // "Verbindung testen" aus dem Webinterface: true, sobald echte Werte da sind
};

EcoflowSource* createAppSource();
EcoflowSource* createOpenApiSource();

// Gemeinsame Hilfen
void efApplyUpdates(const pv::EcoflowParseResult& r, bool fromSim = false);  // Werte übernehmen + Status
void efSetState(SrcState st, const char* detail, bool fromSim = false);
bool wifiUp();
// Startet die EcoFlow-Aufgabe
void startEcoflowTask();
