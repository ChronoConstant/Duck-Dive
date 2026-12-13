// Fetches forecast data: Open-Meteo Marine + Forecast (wind, sunset) and NOAA tides.
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "model.h"

static String coordList(bool latitude) {
  String s;
  for (int i = 0; i < settings.numSpots; i++) {
    if (i) s += ",";
    const SpotSetting& c = settings.spots[i];
    s += String(latitude ? c.lat : c.lon, 3);
  }
  return s;
}

// GET url and parse JSON with a filter. Returns true on success.
static bool getJson(const String& url, JsonDocument& doc, JsonDocument& filter) {
  WiFiClientSecure client;
  client.setInsecure();  // public read-only data; skip CA bundle to save flash and time
  HTTPClient http;
  http.setTimeout(15000);
  http.useHTTP10(true);  // no chunked encoding, so we can stream-parse
  if (!http.begin(client, url)) return false;
  int code = http.GET();
  if (code != 200) {
    Serial.printf("HTTP %d for %s\n", code, url.c_str());
    http.end();
    return false;
  }
  DeserializationError err = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
  if (err) {
    Serial.printf("JSON error %s for %s\n", err.c_str(), url.c_str());
    return false;
  }
  return true;
}

static bool fetchMarine(Bundle& b) {
  String url = "https://marine-api.open-meteo.com/v1/marine?latitude=" + coordList(true) +
               "&longitude=" + coordList(false) +
               "&current=sea_surface_temperature"
               "&daily=wave_height_max,wave_period_max,swell_wave_height_max,"
               "swell_wave_period_max,swell_wave_direction_dominant"
               "&hourly=wave_height"
               "&forecast_days=7&length_unit=imperial&timezone=America%2FLos_Angeles";
  JsonDocument filter;
  filter[0]["current"]["sea_surface_temperature"] = true;
  filter[0]["daily"] = true;
  filter[0]["hourly"]["wave_height"] = true;
  JsonDocument doc;
  if (!getJson(url, doc, filter)) return false;
  JsonArray arr = doc.as<JsonArray>();
  if ((int)arr.size() != settings.numSpots) return false;
  for (int s = 0; s < settings.numSpots; s++) {
    JsonArray hw = arr[s]["hourly"]["wave_height"];
    b.spots[s].numHours = min((int)hw.size(), MAX_HOURS);
    for (int k = 0; k < b.spots[s].numHours; k++) {
      b.spots[s].hourlyWaveFt[k] = hw[k].isNull() ? NAN : hw[k].as<float>();
    }
    JsonObject d = arr[s]["daily"];
    JsonArray t = d["time"];
    SpotForecast& sf = b.spots[s];
    sf.numDays = min((int)t.size(), MAX_DAYS);
    for (int i = 0; i < sf.numDays; i++) {
      DayForecast& day = sf.days[i];
      strlcpy(day.date, t[i] | "", sizeof(day.date));
      day.waveMaxFt = d["wave_height_max"][i] | 0.0f;
      day.periodS = lroundf(d["wave_period_max"][i] | 0.0f);
      day.swellMaxFt = d["swell_wave_height_max"][i] | 0.0f;
      day.swellPeriodS = lroundf(d["swell_wave_period_max"][i] | 0.0f);
      day.swellDirDeg = d["swell_wave_direction_dominant"][i] | 0;
      day.hasWindAm = false;
    }
  }
  float sstC = arr[0]["current"]["sea_surface_temperature"] | NAN;
  b.waterTempF = isnan(sstC) ? -99 : lroundf(sstC * 9.0f / 5.0f + 32.0f);
  return true;
}

static bool fetchWind(Bundle& b) {
  String url = "https://api.open-meteo.com/v1/forecast?latitude=" + coordList(true) +
               "&longitude=" + coordList(false) +
               "&hourly=wind_speed_10m,wind_direction_10m,wind_gusts_10m"
               "&daily=sunset&forecast_days=7&wind_speed_unit=mph&timezone=America%2FLos_Angeles";
  JsonDocument filter;
  filter[0]["hourly"]["wind_speed_10m"] = true;
  filter[0]["hourly"]["wind_direction_10m"] = true;
  filter[0]["hourly"]["wind_gusts_10m"] = true;
  filter[0]["daily"]["sunset"] = true;
  JsonDocument doc;
  if (!getJson(url, doc, filter)) return false;
  JsonArray arr = doc.as<JsonArray>();
  if ((int)arr.size() != settings.numSpots) return false;
  for (int s = 0; s < settings.numSpots; s++) {
    JsonObject h = arr[s]["hourly"];
    SpotForecast& sf = b.spots[s];
    for (int i = 0; i < sf.numDays; i++) {
      int idx = i * 24 + 7;  // hourly arrays start at local midnight today
      if (idx >= (int)h["wind_speed_10m"].size()) break;
      DayForecast& day = sf.days[i];
      day.windAmMph = lroundf(h["wind_speed_10m"][idx] | 0.0f);
      day.windAmGust = lroundf(h["wind_gusts_10m"][idx] | 0.0f);
      day.windAmDir = h["wind_direction_10m"][idx] | 0;
      day.hasWindAm = true;
    }
  }
  const char* sunset = arr[0]["daily"]["sunset"][0] | "2000-01-01T17:00";  // "YYYY-MM-DDTHH:MM"
  b.sunsetHour = atoi(sunset + 11);
  b.sunsetMinute = atoi(sunset + 14);
  return true;
}

static bool fetchTides(TideTable& tt, const char* station, const struct tm& now) {
  char begin[9];
  strftime(begin, sizeof(begin), "%Y%m%d", &now);
  String url = String("https://api.tidesandcurrents.noaa.gov/api/prod/datagetter?product=predictions"
                      "&application=surf_eink_display&datum=MLLW&time_zone=lst_ldt&units=english"
                      "&interval=hilo&format=json&range=168&begin_date=") + begin + "&station=" + station;
  JsonDocument filter;
  filter["predictions"] = true;
  JsonDocument doc;
  if (!getJson(url, doc, filter)) return false;
  tt.count = 0;
  for (JsonObject p : doc["predictions"].as<JsonArray>()) {
    if (tt.count >= MAX_TIDES) break;
    const char* t = p["t"] | "";   // "YYYY-MM-DD HH:MM"
    if (strlen(t) < 16) continue;
    TideEvent& e = tt.events[tt.count++];
    strlcpy(e.date, t, sizeof(e.date));
    e.hour = atoi(t + 11);
    e.minute = atoi(t + 14);
    e.ft = atof(p["v"] | "0");
    e.type = (p["type"] | "H")[0];
  }
  return tt.count > 0;
}

bool fetchBundle(Bundle& b, const struct tm& now) {
  b.ok = fetchMarine(b) && fetchWind(b);
  for (int i = 0; b.ok && i < settings.numSpots; i++) {
    int same = -1;
    for (int j = 0; j < i; j++)
      if (strcmp(settings.spots[j].tideStation, settings.spots[i].tideStation) == 0) same = j;
    if (same >= 0) b.tides[i] = b.tides[same];
    else if (settings.spots[i].tideStation[0]) b.ok = fetchTides(b.tides[i], settings.spots[i].tideStation, now);
    else b.tides[i].count = 0;
  }
  return b.ok;
}
