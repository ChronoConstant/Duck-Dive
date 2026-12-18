// Duck-Dive surf forecast display: wake, fetch (or reuse the saved forecast),
// draw a page, deep sleep.
//
// Pages: 0 = overview, 1..N = one detail page per spot.
// Buttons: left = previous page (hold 1 s = overview), middle = next page (no Wi-Fi, reuses the saved
// forecast), right (green) = refresh now, hold right 3 s = Wi-Fi setup.
// (BUTTON_REFRESH / BUTTON_NEXT in config.h follow the case labels.)
// A scheduled refresh always returns to the overview.
#include <Arduino.h>
#include <WiFi.h>
#include <time.h>
#include <esp_sleep.h>
#include "config.h"
#include "settings.h"
#include "model.h"
#include "render.h"
#include "portal.h"
#include "cloud.h"

RTC_DATA_ATTR static bool emptyScreenShown = false;
RTC_DATA_ATTR static int wifiFails = 0;
RTC_DATA_ATTR static int page = 0;
RTC_DATA_ATTR static time_t nextRefresh = 0;    // epoch of the next scheduled refresh
RTC_DATA_ATTR static char pairCodeRtc[16] = ""; // shown on the overview until paired
static Bundle bundle;  // keep off the stack

static const uint64_t BUTTON_MASK = (1ULL << BUTTON_LEFT) | (1ULL << BUTTON_MIDDLE) | (1ULL << BUTTON_RIGHT);

static float readBatteryV() {
  pinMode(BATTERY_ENABLE_PIN, OUTPUT);
  digitalWrite(BATTERY_ENABLE_PIN, HIGH);
  delay(5);
  uint32_t mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(BATTERY_ADC_PIN);
  digitalWrite(BATTERY_ENABLE_PIN, LOW);
  return (mv / 8) / 1000.0f * 2.0f;  // 1:2 divider
}

static bool connectWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(settings.ssid, settings.pass);
  uint32_t t0 = millis();
  while (WiFi.status() != WL_CONNECTED) {
    if (millis() - t0 > WIFI_TIMEOUT_MS) return false;
    delay(100);
  }
  return true;
}

static bool syncTime(struct tm& now) {
  configTzTime(TZ_INFO, "pool.ntp.org", "time.nist.gov");
  return getLocalTime(&now, 10000);
}

// Seconds until the next refresh: every REFRESH_MINUTES in the day window,
// plus one just after sunset so "today" rolls over, nothing overnight.
static uint64_t secondsUntilNext(const struct tm& now, bool ok, int sunsetMin) {
  int nowMin = now.tm_hour * 60 + now.tm_min;
  int next = nowMin + (ok ? REFRESH_MINUTES : RETRY_MINUTES);
  if (ok && nowMin < sunsetMin && next > sunsetMin + 2) next = sunsetMin + 2;
  if (nowMin < DAY_START_HOUR * 60) next = DAY_START_HOUR * 60;
  else if (next >= DAY_END_HOUR * 60) next = 24 * 60 + DAY_START_HOUR * 60;
  return (uint64_t)(next - nowMin) * 60 - now.tm_sec;
}

static void sleepFor(uint64_t seconds) {
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  displaySleep();
  if (seconds) nextRefresh = time(nullptr) + (time_t)seconds;
  Serial.printf("Sleeping %llu s\n", seconds);
  Serial.flush();
  esp_sleep_enable_ext1_wakeup(BUTTON_MASK, ESP_EXT1_WAKEUP_ANY_LOW);  // any button
  if (seconds) esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  esp_deep_sleep_start();
}

// Sleep until the refresh that was already scheduled (after a page turn).
static void sleepUntilScheduled() {
  time_t t = time(nullptr);
  sleepFor(nextRefresh > t + 30 ? (uint64_t)(nextRefresh - t) : 30);
}

static bool buttonHeld(int pin, uint32_t ms) {
  uint32_t t0 = millis();
  while (digitalRead(pin) == LOW) {
    if (millis() - t0 >= ms) return true;
    delay(20);
  }
  return false;
}

// Which button woke us, or -1 for the timer / power-on.
static int wakeButton() {
  if (esp_sleep_get_wakeup_cause() != ESP_SLEEP_WAKEUP_EXT1) return -1;
  uint64_t st = esp_sleep_get_ext1_wakeup_status();
  if (st & (1ULL << BUTTON_LEFT)) return BUTTON_LEFT;
  if (st & (1ULL << BUTTON_RIGHT)) return BUTTON_RIGHT;
  if (st & (1ULL << BUTTON_MIDDLE)) return BUTTON_MIDDLE;
  return -1;
}

static void runSetup() {
  WiFi.mode(WIFI_AP_STA);  // MAC needed for the id
  String ap = String(AP_PREFIX) + deviceId().substring(2);
  renderSetup(ap);
  if (runSetupPortal(ap)) {
    wifiFails = 0;
    renderMessage("All set!", "Fetching your surf forecast...");
    ESP.restart();
  }
  renderMessage("Setup paused", "Hold the green button for 3 seconds to try again.");
  sleepFor(0);
}

static int numPages() { return 1 + max(1, bundle.numSpots); }

// Page turn: redraw from the saved forecast without touching Wi-Fi.
// step = +1 / -1 to page through, or 0 to jump to the overview.
static bool turnPage(int step, float batteryV) {
  struct tm now = {};
  if (step == 0 && page == 0) return true;  // already home: skip a 15 s redraw
  if (!getLocalTime(&now, 100) || !loadBundle(bundle)) return false;
  if (time(nullptr) - bundle.fetched > CACHE_MAX_HOURS * 3600L) return false;
  page = step == 0 ? 0 : (page + step + numPages()) % numPages();
  renderPage(bundle, page, now, batteryV, String(pairCodeRtc));
  return true;
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);  // off (inverted)
  pinMode(BUTTON_LEFT, INPUT_PULLUP);
  pinMode(BUTTON_MIDDLE, INPUT_PULLUP);
  pinMode(BUTTON_RIGHT, INPUT_PULLUP);
  setenv("TZ", TZ_INFO, 1);  // the RTC keeps time through deep sleep; this makes it local
  tzset();

  float batteryV = readBatteryV();
  Serial.printf("Battery %.2f V\n", batteryV);
  displayInit();
  loadSettings();

  if (batteryV < BATTERY_EMPTY_V) {
    if (!emptyScreenShown) {
      renderMessage("Charge me", "Battery is empty. Plug in USB-C, then press any button.");
      emptyScreenShown = true;
    }
    sleepFor(0);  // wake only on a button
  }
  emptyScreenShown = false;

  int button = wakeButton();
  if (settings.ssid[0] == 0 || (button == BUTTON_RIGHT && buttonHeld(BUTTON_RIGHT, SETUP_HOLD_MS))) runSetup();

  if (button == BUTTON_LEFT || button == BUTTON_MIDDLE) {
    int step = button == BUTTON_MIDDLE ? 1 : buttonHeld(BUTTON_LEFT, HOME_HOLD_MS) ? 0 : -1;
    if (turnPage(step, batteryV)) sleepUntilScheduled();
    // no usable saved forecast: fall through and fetch a fresh one
  }
  if (button < 0) page = 0;  // scheduled refresh or power-on: back to the overview

  struct tm now = {};
  bool online = connectWiFi();
  if (!online) {
    wifiFails++;
    if (wifiFails >= WIFI_FAILS_FOR_SETUP) {
      renderMessage("Can't reach Wi-Fi", "Hold the green button for 3 seconds to change networks.");
      wifiFails = 0;
    }
  } else {
    wifiFails = 0;
  }
  String pairCode;
  if (online && syncWithBackend(pairCode)) strlcpy(pairCodeRtc, pairCode.c_str(), sizeof(pairCodeRtc));
  bool ok = online && syncTime(now) && fetchBundle(bundle, now);
  if (ok) {
    saveBundle(bundle);
    if (page >= numPages()) page = 0;
    renderPage(bundle, page, now, batteryV, String(pairCodeRtc));
  } else if (!getLocalTime(&now, 100)) {
    sleepFor(RETRY_MINUTES * 60);  // no clock yet: just retry soon
  }
  int sunsetMin = bundle.sunsetHour * 60 + bundle.sunsetMinute;
  sleepFor(secondsUntilNext(now, ok, ok ? sunsetMin : 24 * 60));
}

void loop() {}
