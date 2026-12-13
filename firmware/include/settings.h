#pragma once
#include <Arduino.h>
#include "config.h"

// Per-spot surf model: turns modelled offshore wave height into a surf height range.
// First matching rule wins; otherwise the default factors apply. See docs/PLAN.md.
struct SurfRule {
  int fromDeg, toDeg;   // swell direction window (from), wraps through north if fromDeg > toDeg
  int minPeriodS;       // rule applies at or above this period
  float lo, hi;         // factors
};

static const int MAX_RULES = 4;

struct SpotSetting {
  char name[24];
  float lat, lon;
  int facing;           // compass direction the beach faces
  char tideStation[10]; // NOAA station id
  char tideName[12];    // short label for the tide row
  float defLo, defHi;
  SurfRule rules[MAX_RULES];
  int numRules;
};

struct Settings {
  char ssid[33];
  char pass[65];
  char token[48];       // backend device token (empty until paired)
  SpotSetting spots[MAX_SPOTS];
  int numSpots;
};

extern Settings settings;

void loadSettings();          // from flash, falling back to built-in defaults
void saveSettings();
void clearWifi();
bool spotsFromJson(const char* json);   // replace spots from backend JSON; true if valid
void surfRange(const SpotSetting& s, float waveFt, int periodS, int dirDeg, int& lo, int& hi);
String deviceId();            // stable short id from the MAC, e.g. "A1B2C3"
