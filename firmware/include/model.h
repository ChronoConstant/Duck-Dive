#pragma once
#include <Arduino.h>
#include "config.h"
#include "settings.h"

static const int MAX_DAYS = 7;
static const int WIND_HOURS[3] = {7, 12, 16};
static const int MAX_TIDES = 40;

struct DayForecast {
  char date[11];        // YYYY-MM-DD
  float waveMaxFt;      // Open-Meteo offshore model (used when OpenSwells is unavailable)
  bool hasSurf;          // OpenSwells per-spot surf height for this day
  int surfLo, surfHi;    // e.g. 3 and 5 for "3-5ft"; 0 and 1 for "<1ft"
  float surfHiFt;
  int periodS;
  float swellMaxFt;
  int swellPeriodS;
  int swellDirDeg;
  // Wind strip: morning, midday, afternoon (hours in WIND_HOURS)
  bool hasWind[3];
  int windMph[3], windDir[3];
  // OpenSwells' rating for the day ("epic", "good", "fair", "poor", "flat"; empty if unknown)
  char condition[8];
  int score;            // 0-100, -1 if unknown
  int weatherCode;      // WMO code from Open-Meteo, -1 if unknown
};

static const int MAX_HOURS = MAX_DAYS * 24;

struct SpotForecast {
  DayForecast days[MAX_DAYS];
  int numDays;
  float hourlyWaveFt[MAX_HOURS];  // from local midnight today; NAN when missing
  int numHours;
  int waterTempF;                  // -99 when unknown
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
  SpotForecast spots[MAX_SPOTS];
  TideTable tides[MAX_SPOTS];   // one per spot (spots sharing a station share the fetch)
  int numSpots;
  int waterTempF;               // first spot, for the overview header
  int sunsetHour, sunsetMinute; // on the day it was fetched, local
  time_t fetched;               // when this forecast was downloaded
  bool ok;
};

bool fetchBundle(Bundle& b, const struct tm& now);

// The last good forecast is kept in flash so the buttons can flip pages
// without waking Wi-Fi.
void saveBundle(const Bundle& b);
bool loadBundle(Bundle& b);
