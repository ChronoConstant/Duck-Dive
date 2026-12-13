#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "cloud.h"
#include "settings.h"

static int request(const char* method, const String& path, const String& body, String& out) {
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setTimeout(10000);
  if (!http.begin(client, String(API_BASE) + path)) return -1;
  http.addHeader("Content-Type", "application/json");
  if (settings.token[0]) http.addHeader("Authorization", String("Bearer ") + settings.token);
  int code = strcmp(method, "POST") == 0 ? http.POST(body) : http.GET();
  if (code > 0) out = http.getString();
  http.end();
  return code;
}

static bool registerDevice() {
  String out;
  settings.token[0] = 0;
  int code = request("POST", "/api/device/register", "{\"device_id\":\"" + deviceId() + "\"}", out);
  if (code != 200) return false;
  JsonDocument doc;
  if (deserializeJson(doc, out)) return false;
  strlcpy(settings.token, doc["token"] | "", sizeof(settings.token));
  saveSettings();
  return settings.token[0] != 0;
}

bool syncWithBackend(String& pairCode) {
  pairCode = "";
  if (strlen(API_BASE) == 0 || strstr(API_BASE, "REPLACE")) return false;
  if (!settings.token[0] && !registerDevice()) return false;

  String out;
  int code = request("GET", "/api/device/config", "", out);
  if (code == 401 && registerDevice()) code = request("GET", "/api/device/config", "", out);
  if (code != 200) return false;

  JsonDocument doc;
  if (deserializeJson(doc, out)) return false;
  if (!(doc["paired"] | false)) pairCode = doc["pair_code"] | "";
  JsonArray spots = doc["spots"];
  if (!spots.isNull() && spots.size() > 0) {
    String json;
    serializeJson(spots, json);
    if (spotsFromJson(json.c_str())) saveSettings();
  }
  return true;
}
