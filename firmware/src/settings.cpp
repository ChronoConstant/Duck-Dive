#include <Preferences.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include "settings.h"

Settings settings;

// Built-in spots used until the website sends others (the gift's preset).
// Palo Marin has no OpenSwells entry; RCA (Bolinas side) stands in for it.
static const char* DEFAULT_SPOTS = R"json([
  {"name":"Ocean Beach","openswells_id":"ocean-beach-usa-california-sf-marin","lat":37.7535,"lon":-122.5119,
   "facing":263,"tide_station":"9414290","tide_name":"SF"},
  {"name":"Palo Marin","openswells_id":"rca","lat":37.8954,"lon":-122.7005,
   "facing":200,"tide_station":"9414958","tide_name":"Bolinas"},
  {"name":"Rodeo Beach","openswells_id":"fort-cronkite-rodeo-beach","lat":37.8309,"lon":-122.5397,
   "facing":219,"tide_station":"9414290","tide_name":"SF"}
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
    strlcpy(s.openswellsId, o["openswells_id"] | "", sizeof(s.openswellsId));
    s.lat = o["lat"] | 0.0f;
    s.lon = o["lon"] | 0.0f;
    s.facing = o["facing"] | 270;
    strlcpy(s.tideStation, o["tide_station"] | "", sizeof(s.tideStation));
    strlcpy(s.tideName, o["tide_name"] | "", sizeof(s.tideName));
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
    o["name"] = s.name; o["openswells_id"] = s.openswellsId;
    o["lat"] = s.lat; o["lon"] = s.lon; o["facing"] = s.facing;
    o["tide_station"] = s.tideStation; o["tide_name"] = s.tideName;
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

String deviceId() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[8];
  snprintf(buf, sizeof(buf), "%02X%02X%02X", mac[3], mac[4], mac[5]);
  return String(buf);
}
