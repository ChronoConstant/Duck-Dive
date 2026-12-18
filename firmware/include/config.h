#pragma once

// ---- Hardware pins (reTerminal E1001/E1002 share these, from Seeed wiki) ----
#define EPD_SCK_PIN   7
#define EPD_MOSI_PIN  9
#define EPD_CS_PIN    10
#define EPD_DC_PIN    11
#define EPD_RES_PIN   12
#define EPD_BUSY_PIN  13
// Buttons on top of the case, all active low with hardware pull-ups.
#define BUTTON_RIGHT  3    // KEY0 (green, labeled refresh): refresh now; hold for Wi-Fi setup
#define BUTTON_MIDDLE 4    // KEY1: next page
#define BUTTON_LEFT   5    // KEY2: previous page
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
#define CACHE_MAX_HOURS  12    // page turns reuse the saved forecast up to this age

// ---- Battery ----
#define BATTERY_LOW_V    3.45f  // show warning icon
#define BATTERY_EMPTY_V  3.30f  // show "charge me" and stop refreshing

// ---- Setup hotspot ----
#define AP_PREFIX          "Duck-Dive-"   // + last 4 hex digits of the MAC
#define PORTAL_TIMEOUT_MS  (10UL * 60 * 1000)  // give up and sleep after 10 minutes
#define HOME_HOLD_MS       1000           // hold left this long to jump to the overview
#define SETUP_HOLD_MS      3000           // hold the green (right) button this long to re-run setup
#define WIFI_FAILS_FOR_SETUP 3            // consecutive failed connects before showing setup

// ---- Companion website / backend ----
// Leave API_BASE empty to run standalone with the built-in spots.
#define API_BASE   "https://duckdive.andromedaarchive.net"
#define SITE_URL   "duckdive.andromedaarchive.net"   // shown next to the pairing code

// ---- Spots ----
#define MAX_SPOTS 3

// Set by tools/build_web_firmware.sh; shown small next to the data credits.
#ifndef FW_VERSION
#define FW_VERSION "dev"
#endif
