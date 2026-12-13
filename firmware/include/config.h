#pragma once

// ---- Hardware pins (reTerminal E1001, from Seeed wiki) ----
#define EPD_SCK_PIN   7
#define EPD_MOSI_PIN  9
#define EPD_CS_PIN    10
#define EPD_DC_PIN    11
#define EPD_RES_PIN   12
#define EPD_BUSY_PIN  13
#define BUTTON_KEY0   3    // active low; wakes the device for a manual refresh
#define LED_PIN       6    // inverted logic
#define BATTERY_ADC_PIN    1
#define BATTERY_ENABLE_PIN 21

// ---- Schedule (local time) ----
#define TZ_INFO          "PST8PDT,M3.2.0,M11.1.0"
#define DAY_START_HOUR   5     // first refresh of the day
#define DAY_END_HOUR     21    // no refreshes after this until DAY_START_HOUR
#define REFRESH_MINUTES  120   // daytime refresh interval
#define RETRY_MINUTES    15    // after a failed fetch
#define WIFI_TIMEOUT_MS  15000

// ---- Battery ----
#define BATTERY_LOW_V    3.45f  // show warning icon
#define BATTERY_EMPTY_V  3.30f  // show "charge me" and stop refreshing

// ---- Spots ----
struct SpotConfig {
  const char* name;
  float lat, lon;     // offshore point for waves
  float wlat, wlon;   // beach point for wind
  int facing;         // compass direction the beach faces (offshore wind blows from facing+180)
  int tideStation;    // index into TIDE_STATIONS
};

static const SpotConfig SPOTS[] = {
  {"OCEAN BEACH", 37.755f, -122.52f,  37.755f, -122.51f, 270, 0},
  {"PALO MARIN",  37.93f,  -122.74f,  37.93f,  -122.73f, 200, 1},
  {"RODEO BEACH", 37.83f,  -122.545f, 37.83f,  -122.54f, 250, 0},
};
static const int NUM_SPOTS = sizeof(SPOTS) / sizeof(SPOTS[0]);

static const char* TIDE_STATIONS[] = {"9414290" /* San Francisco */, "9414958" /* Bolinas Lagoon */};
static const int NUM_STATIONS = 2;
static const int DISPLAY_TIDE_STATION = 0;  // station shown in the tide row
