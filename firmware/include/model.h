#pragma once
#include <Arduino.h>
#include "config.h"

static const int MAX_DAYS = 7;
static const int MAX_TIDES = 40;

struct DayForecast {
  char date[11];        // YYYY-MM-DD
  float waveMaxFt;
  int periodS;
  float swellMaxFt;
  int swellPeriodS;
  int swellDirDeg;
  bool hasWindAm;
  int windAmMph, windAmGust, windAmDir;   // 7am local
};

static const int MAX_HOURS = MAX_DAYS * 24;

struct SpotForecast {
  DayForecast days[MAX_DAYS];
  int numDays;
  float hourlyWaveFt[MAX_HOURS];  // from local midnight today; NAN when missing
  int numHours;
};

struct TideEvent {
  char date[11];        // YYYY-MM-DD
  int hour, minute;
  float ft;
  char type;            // 'H' or 'L'
};

struct TideTable {
  TideEvent events[MAX_TIDES];
  int count;
};

struct Bundle {
  SpotForecast spots[NUM_SPOTS];
  TideTable tides[NUM_STATIONS];
  int waterTempF;
  int sunsetHour, sunsetMinute;   // today, local
  bool ok;
};

bool fetchBundle(Bundle& b, const struct tm& now);
