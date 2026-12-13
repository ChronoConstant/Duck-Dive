#include <Preferences.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include "settings.h"

Settings settings;

// Built-in spots used until the website sends others (the gift's preset).
static const char* DEFAULT_SPOTS = R"json([
  {"name":"Ocean Beach","lat":37.755,"lon":-122.52,"facing":270,"tide_station":"9414290","tide_name":"SF",
   "surf_model":{"default":[0.8,1.0]}},
  {"name":"Palo Marin","lat":37.93,"lon":-122.74,"facing":200,"tide_station":"9414958","tide_name":"Bolinas",
   "surf_model":{"default":[0.8,1.0]}},
  {"name":"Rodeo Beach","lat":37.83,"lon":-122.545,"facing":250,"tide_station":"9414290","tide_name":"SF",
   "surf_model":{"default":[0.8,1.0]}}
])json";

bool spotsFromJson(const char* json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) return false;
  JsonArray arr = doc.as<JsonArray>();
  if (arr.size() == 0) return false;
  int n = 0;
  for (JsonObject o : arr) {
    if (n >= MAX_SPOTS) break;
    SpotSetting& s = settings.spots[n];
    memset(&s, 0, sizeof(s));
    strlcpy(s.name, o["name"] | "Spot", sizeof(s.name));
    s.lat = o["lat"] | 0.0f;
    s.lon = o["lon"] | 0.0f;
    s.facing = o["facing"] | 270;
    strlcpy(s.tideStation, o["tide_station"] | "", sizeof(s.tideStation));
    strlcpy(s.tideName, o["tide_name"] | "", sizeof(s.tideName));
    JsonObject m = o["surf_model"];
    s.defLo = m["default"][0] | 0.8f;
    s.defHi = m["default"][1] | 1.0f;
    for (JsonObject r : m["by_direction"].as<JsonArray>()) {
      if (s.numRules >= MAX_RULES) break;
      SurfRule& sr = s.rules[s.numRules++];
      sr.fromDeg = r["from"] | 0;
      sr.toDeg = r["to"] | 360;
      sr.minPeriodS = r["min_period"] | 0;
      sr.lo = r["factor"][0] | s.defLo;
      sr.hi = r["factor"][1] | s.defHi;
    }
    if (s.lat == 0 && s.lon == 0) return false;
    n++;
  }
  settings.numSpots = n;
  return true;
}

static String spotsToJson() {
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < settings.numSpots; i++) {
    const SpotSetting& s = settings.spots[i];
    JsonObject o = arr.add<JsonObject>();
    o["name"] = s.name; o["lat"] = s.lat; o["lon"] = s.lon; o["facing"] = s.facing;
    o["tide_station"] = s.tideStation; o["tide_name"] = s.tideName;
    JsonObject m = o["surf_model"].to<JsonObject>();
    m["default"][0] = s.defLo; m["default"][1] = s.defHi;
    for (int k = 0; k < s.numRules; k++) {
      JsonObject r = m["by_direction"].add<JsonObject>();
      r["from"] = s.rules[k].fromDeg; r["to"] = s.rules[k].toDeg; r["min_period"] = s.rules[k].minPeriodS;
      r["factor"][0] = s.rules[k].lo; r["factor"][1] = s.rules[k].hi;
    }
  }
  String out;
  serializeJson(doc, out);
  return out;
}

void loadSettings() {
  memset(&settings, 0, sizeof(settings));
  Preferences p;
  p.begin("duckdive", true);
  p.getString("ssid", settings.ssid, sizeof(settings.ssid));
  p.getString("pass", settings.pass, sizeof(settings.pass));
  p.getString("token", settings.token, sizeof(settings.token));
  String spots = p.getString("spots", "");
  p.end();
  if (spots.isEmpty() || !spotsFromJson(spots.c_str())) spotsFromJson(DEFAULT_SPOTS);
}

void saveSettings() {
  Preferences p;
  p.begin("duckdive", false);
  p.putString("ssid", settings.ssid);
  p.putString("pass", settings.pass);
  p.putString("token", settings.token);
  p.putString("spots", spotsToJson());
  p.end();
}

void clearWifi() {
  settings.ssid[0] = settings.pass[0] = 0;
  saveSettings();
}

static bool inWindow(int deg, int from, int to) {
  deg = (deg % 360 + 360) % 360;
  return from <= to ? (deg >= from && deg <= to) : (deg >= from || deg <= to);
}

void surfRange(const SpotSetting& s, float waveFt, int periodS, int dirDeg, int& lo, int& hi) {
  float flo = s.defLo, fhi = s.defHi;
  for (int k = 0; k < s.numRules; k++) {
    const SurfRule& r = s.rules[k];
    if (inWindow(dirDeg, r.fromDeg, r.toDeg) && periodS >= r.minPeriodS) { flo = r.lo; fhi = r.hi; break; }
  }
  lo = max(0, (int)floorf(waveFt * flo));
  hi = max(lo + 1, (int)ceilf(waveFt * fhi));
}

String deviceId() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[8];
  snprintf(buf, sizeof(buf), "%02X%02X%02X", mac[3], mac[4], mac[5]);
  return String(buf);
}
