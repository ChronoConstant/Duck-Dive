// Duck-Dive surf forecast display: wake, fetch, draw, deep sleep.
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
static Bundle bundle;  // keep off the stack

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
// plus one just after sunset so "Today" rolls over, nothing overnight.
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
  Serial.printf("Sleeping %llu s\n", seconds);
  Serial.flush();
  esp_sleep_enable_ext0_wakeup((gpio_num_t)BUTTON_KEY0, 0);  // KEY0 = refresh now / hold for setup
  if (seconds) esp_sleep_enable_timer_wakeup(seconds * 1000000ULL);
  esp_deep_sleep_start();
}

static bool buttonHeld(uint32_t ms) {
  uint32_t t0 = millis();
  while (digitalRead(BUTTON_KEY0) == LOW) {
    if (millis() - t0 >= ms) return true;
    delay(20);
  }
  return false;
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
  renderMessage("Setup paused", "Hold the left button for 3 seconds to try again.");
  sleepFor(0);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, HIGH);  // off (inverted)
  pinMode(BUTTON_KEY0, INPUT_PULLUP);

  float batteryV = readBatteryV();
  Serial.printf("Battery %.2f V\n", batteryV);
  displayInit();
  loadSettings();

  if (batteryV < BATTERY_EMPTY_V) {
    if (!emptyScreenShown) {
      renderMessage("Charge me", "Battery is empty. Plug in USB-C, then press the left button.");
      emptyScreenShown = true;
    }
    sleepFor(0);  // wake only on button
  }
  emptyScreenShown = false;

  bool woke = esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
  if (settings.ssid[0] == 0 || (woke && buttonHeld(SETUP_HOLD_MS))) runSetup();

  struct tm now = {};
  bool online = connectWiFi();
  if (!online) {
    wifiFails++;
    if (wifiFails >= WIFI_FAILS_FOR_SETUP) {
      renderMessage("Can't reach Wi-Fi", "Hold the left button for 3 seconds to change networks.");
      wifiFails = 0;
    }
  } else {
    wifiFails = 0;
  }
  String pairCode;
  if (online) syncWithBackend(pairCode);  // best effort: saved settings still work offline
  bool ok = online && syncTime(now) && fetchBundle(bundle, now);
  if (ok) {
    renderForecast(bundle, now, batteryV, pairCode);
  } else if (!getLocalTime(&now, 100)) {
    sleepFor(RETRY_MINUTES * 60);  // no clock yet: just retry soon
  }
  int sunsetMin = bundle.sunsetHour * 60 + bundle.sunsetMinute;
  sleepFor(secondsUntilNext(now, ok, ok ? sunsetMin : 24 * 60));
}

void loop() {}
