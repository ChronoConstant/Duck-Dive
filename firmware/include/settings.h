#pragma once
#include <Arduino.h>
#include "config.h"

struct SpotSetting {
  char name[24];
  char openswellsId[64];  // OpenSwells spot id: source of the per-spot surf height
  float lat, lon;
  int facing;             // compass direction the beach faces
  char tideStation[10];   // NOAA station id
  char tideName[12];      // short label for the tide row
};

struct Settings {
  char ssid[33];
  char pass[65];
  char token[48];         // backend device token (empty until registered)
  SpotSetting spots[MAX_SPOTS];
  int numSpots;
};

extern Settings settings;

void loadSettings();          // from flash, falling back to built-in defaults
void saveSettings();
void clearWifi();
bool spotsFromJson(const char* json);   // replace spots from backend JSON; true if valid
String deviceId();            // stable short id from the MAC, e.g. "A1B2C3"
