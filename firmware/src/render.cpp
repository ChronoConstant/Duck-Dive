// Draws the 5-day per-spot forecast grid (800x480, black/white).
// Layout mirrors tools/render_forecast.py.
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include "render.h"

static SPIClass hspi(HSPI);
static GxEPD2_BW<GxEPD2_750_GDEY075T7, GxEPD2_750_GDEY075T7::HEIGHT> display(
    GxEPD2_750_GDEY075T7(EPD_CS_PIN, EPD_DC_PIN, EPD_RES_PIN, EPD_BUSY_PIN));

static const int W = 800, H = 480;
static const int NDAYS = 5;
static const int LABEL_W = 120;
static const int COL_W = (W - LABEL_W) / NDAYS;  // 136
static const int HEAD_H = 40, DAYS_H = 30, ROW_H = 106;

static const char* COMPASS[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
static const char* compass(int deg) { return COMPASS[((int)lroundf(deg / 22.5f)) % 16]; }

enum Align { LEFT, CENTER, RIGHT };

// Draw text with its baseline at y. Returns the advance width.
static int text(int x, int y, const char* s, const GFXfont* f, uint16_t color = GxEPD_BLACK, Align a = LEFT) {
  display.setFont(f);
  display.setTextColor(color);
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  int adv = w + x1;
  int cx = a == LEFT ? x : a == CENTER ? x - adv / 2 : x - adv;
  display.setCursor(cx, y);
  display.print(s);
  return adv;
}

static int textWidth(const char* s, const GFXfont* f) {
  display.setFont(f);
  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return w + x1;
}

static void thickLine(float x0, float y0, float x1, float y1, uint16_t c) {
  display.drawLine(x0, y0, x1, y1, c);
  display.drawLine(x0 + 1, y0, x1 + 1, y1, c);
  display.drawLine(x0, y0 + 1, x1, y1 + 1, c);
}

// Arrow pointing the way the wind/swell travels (meteorological "from" direction).
static void arrow(int cx, int cy, int degFrom, int r = 8) {
  float a = (degFrom + 180) * DEG_TO_RAD;
  float tx = cx + sinf(a) * r, ty = cy - cosf(a) * r;
  thickLine(cx - sinf(a) * r, cy + cosf(a) * r, tx, ty, GxEPD_BLACK);
  for (int s : {150, -150}) {
    float b = (degFrom + 180 + s) * DEG_TO_RAD;
    thickLine(tx, ty, tx + sinf(b) * 6, ty - cosf(b) * 6, GxEPD_BLACK);
  }
}

static const char* windQuality(int facing, int fromDeg) {
  int diff = abs(((fromDeg - (facing + 180)) % 360 + 540) % 360 - 180);
  return diff <= 45 ? "off" : diff <= 110 ? "cross" : "on";
}

static void dayLabel(const char* date, const struct tm& now, char* out, size_t n) {
  struct tm t = {};
  t.tm_year = atoi(date) - 1900;
  t.tm_mon = atoi(date + 5) - 1;
  t.tm_mday = atoi(date + 8);
  t.tm_hour = 12;
  mktime(&t);
  if (t.tm_year == now.tm_year && t.tm_yday == now.tm_yday) {
    strlcpy(out, "Today", n);
  } else {
    strftime(out, n, "%a %e", &t);
  }
}

static void drawHeader(const Bundle& b, const struct tm& now, float batteryV) {
  display.fillRect(0, 0, W, HEAD_H, GxEPD_BLACK);
  text(14, 28, "SURF FORECAST", &FreeSansBold12pt7b, GxEPD_WHITE);
  char buf[48];
  char tbuf[24];
  strftime(tbuf, sizeof(tbuf), "%a %l:%M %p", &now);
  snprintf(buf, sizeof(buf), "updated %s", tbuf);
  int x = W - 14 - textWidth(buf, &FreeSans9pt7b);
  text(x, 26, buf, &FreeSans9pt7b, GxEPD_WHITE);
  if (b.waterTempF > -99) {
    snprintf(buf, sizeof(buf), "Water %dF", b.waterTempF);
    int wx = x - 28 - textWidth(buf, &FreeSans9pt7b);
    int adv = text(wx, 26, buf, &FreeSans9pt7b, GxEPD_WHITE);
    display.drawCircle(wx + adv - 15, 15, 2, GxEPD_WHITE);  // degree sign before the F
    x = wx;
  }
  if (batteryV < BATTERY_LOW_V) {  // small empty battery icon
    int bx = x - 50;
    display.drawRect(bx, 13, 26, 14, GxEPD_WHITE);
    display.fillRect(bx + 26, 17, 3, 6, GxEPD_WHITE);
    display.fillRect(bx + 3, 16, 4, 8, GxEPD_WHITE);
  }
}

static void drawCell(int x, int y0, const DayForecast& d, int facing) {
  // Surf height range (placeholder: 0.8-1.0x model wave height until per-spot multipliers exist)
  int lo = max(1, (int)floorf(d.waveMaxFt * 0.8f));
  int hi = max(2, (int)ceilf(d.waveMaxFt));
  char buf[16];
  snprintf(buf, sizeof(buf), "%d-%d", lo, hi);
  int adv = text(x, y0 + 42, buf, &FreeSansBold24pt7b);
  text(x + adv + 3, y0 + 42, "ft", &FreeSans9pt7b);

  // Swell: period (inverted when long-period) + direction
  int sy = y0 + 67;
  snprintf(buf, sizeof(buf), "%ds", d.swellPeriodS);
  int pw = textWidth(buf, &FreeSansBold9pt7b);
  if (d.swellPeriodS >= 14) {
    display.fillRect(x - 3, sy - 15, pw + 6, 20, GxEPD_BLACK);
    text(x, sy, buf, &FreeSansBold9pt7b, GxEPD_WHITE);
  } else {
    text(x, sy, buf, &FreeSansBold9pt7b);
  }
  int ax = x + pw + 14;
  arrow(ax, sy - 5, d.swellDirDeg);
  text(ax + 12, sy, compass(d.swellDirDeg), &FreeSansBold9pt7b);

  // Dawn wind: arrow, mph, off/cross/on pill
  if (!d.hasWindAm) return;
  int wy = y0 + 93;
  arrow(x + 7, wy - 5, d.windAmDir);
  snprintf(buf, sizeof(buf), "%d", d.windAmMph);
  int mw = text(x + 20, wy, buf, &FreeSansBold9pt7b);
  const char* q = windQuality(facing, d.windAmDir);
  int qx = x + 20 + mw + 6;
  int tw = textWidth(q, &FreeSans9pt7b) + 10;
  if (q[1] == 'f') {  // "off"
    display.fillRoundRect(qx, wy - 15, tw, 20, 4, GxEPD_BLACK);
    text(qx + 5, wy, q, &FreeSans9pt7b, GxEPD_WHITE);
  } else {
    display.drawRoundRect(qx, wy - 15, tw, 20, 4, GxEPD_BLACK);
    text(qx + 5, wy, q, &FreeSans9pt7b);
  }
}

static void drawTides(const TideTable& tt, int i, const char* date) {
  int ty = HEAD_H + DAYS_H + NUM_SPOTS * ROW_H;
  int x = LABEL_W + i * COL_W + 10;
  int k = 0;
  for (int e = 0; e < tt.count && k < 4; e++) {
    const TideEvent& ev = tt.events[e];
    if (strncmp(ev.date, date, 10) != 0) continue;
    int h12 = ev.hour % 12 == 0 ? 12 : ev.hour % 12;
    char buf[24];
    snprintf(buf, sizeof(buf), "%c  %d:%02d%c", ev.type, h12, ev.minute, ev.hour < 12 ? 'a' : 'p');
    const GFXfont* f = (ev.type == 'L' && ev.ft <= 0.5f) ? &FreeSansBold9pt7b : &FreeSans9pt7b;
    int y = ty + 19 + k * 21;
    text(x, y, buf, f);
    snprintf(buf, sizeof(buf), "%.1f", ev.ft);
    text(x + COL_W - 20, y, buf, f, GxEPD_BLACK, RIGHT);
    k++;
  }
}

void displayInit() {
  hspi.begin(EPD_SCK_PIN, -1, EPD_MOSI_PIN, -1);
  display.epd2.selectSPI(hspi, SPISettings(2000000, MSBFIRST, SPI_MODE0));
  display.init(0);
  display.setRotation(0);
}

void renderForecast(const Bundle& b, const struct tm& now, float batteryV) {
  // Keep today's column until sunset, then start from tomorrow.
  int nowMin = now.tm_hour * 60 + now.tm_min;
  int start = nowMin >= b.sunsetHour * 60 + b.sunsetMinute ? 1 : 0;

  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    drawHeader(b, now, batteryV);

    // Day header
    for (int i = 0; i < NDAYS; i++) {
      int di = start + i;
      if (di >= b.spots[0].numDays) break;
      char lbl[16];
      dayLabel(b.spots[0].days[di].date, now, lbl, sizeof(lbl));
      text(LABEL_W + i * COL_W + COL_W / 2, HEAD_H + 21, lbl, &FreeSansBold9pt7b, GxEPD_BLACK, CENTER);
    }
    display.fillRect(0, HEAD_H + DAYS_H - 1, W, 2, GxEPD_BLACK);

    // Spot rows
    for (int r = 0; r < NUM_SPOTS; r++) {
      int y0 = HEAD_H + DAYS_H + r * ROW_H;
      char name[24];
      strlcpy(name, SPOTS[r].name, sizeof(name));
      char* sp = strchr(name, ' ');
      if (sp) {
        *sp = 0;
        text(12, y0 + 45, name, &FreeSansBold9pt7b);
        text(12, y0 + 66, sp + 1, &FreeSansBold9pt7b);
      } else {
        text(12, y0 + 55, name, &FreeSansBold9pt7b);
      }
      for (int i = 0; i < NDAYS; i++) {
        int di = start + i;
        if (di >= b.spots[r].numDays) break;
        drawCell(LABEL_W + i * COL_W + 12, y0, b.spots[r].days[di], SPOTS[r].facing);
      }
      display.drawFastHLine(0, y0 + ROW_H, W, GxEPD_BLACK);
    }
    for (int i = 0; i < NDAYS; i++) {
      display.drawFastVLine(LABEL_W + i * COL_W, HEAD_H + DAYS_H, H - HEAD_H - DAYS_H, GxEPD_BLACK);
    }

    // Tide row
    int ty = HEAD_H + DAYS_H + NUM_SPOTS * ROW_H;
    text(12, ty + 24, "TIDES", &FreeSansBold9pt7b);
    text(12, ty + 44, "SF", &FreeSans9pt7b);
    for (int i = 0; i < NDAYS; i++) {
      int di = start + i;
      if (di >= b.spots[0].numDays) break;
      drawTides(b.tides[DISPLAY_TIDE_STATION], i, b.spots[0].days[di].date);
    }
  } while (display.nextPage());
}

void renderMessage(const char* title, const char* line) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(GxEPD_WHITE);
    text(W / 2, 220, title, &FreeSansBold24pt7b, GxEPD_BLACK, CENTER);
    text(W / 2, 270, line, &FreeSans9pt7b, GxEPD_BLACK, CENTER);
  } while (display.nextPage());
}

void displaySleep() { display.hibernate(); }
