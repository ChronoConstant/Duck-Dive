// Draws layout v3: 5-day grid with an hourly swell graph per spot row.
// Mirrors tools/render_graph_color.py (color) and tools/render_graph.py (mono).
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <GxEPD2_7C.h>
#include <Fonts/FreeSans9pt7b.h>
#include <Fonts/FreeSansBold9pt7b.h>
#include <Fonts/FreeSansBold12pt7b.h>
#include <Fonts/FreeSansBold18pt7b.h>
#include <Fonts/FreeSansBold24pt7b.h>
#include <qrcode.h>
#include "render.h"

static SPIClass hspi(HSPI);

#if defined(MODEL_E1002)
// 7.3" six-color panel. Paged drawing: the full 4-bit frame would not fit in internal RAM.
#define MAX_DISPLAY_BUFFER_SIZE 16000u
#define PAGE_ROWS(EPD) ((EPD::HEIGHT <= MAX_DISPLAY_BUFFER_SIZE / (EPD::WIDTH / 2)) ? EPD::HEIGHT : MAX_DISPLAY_BUFFER_SIZE / (EPD::WIDTH / 2))
static GxEPD2_7C<GxEPD2_730c_GDEP073E01, PAGE_ROWS(GxEPD2_730c_GDEP073E01)> display(
    GxEPD2_730c_GDEP073E01(EPD_CS_PIN, EPD_DC_PIN, EPD_RES_PIN, EPD_BUSY_PIN));
static const bool COLOR = true;
#else
static GxEPD2_BW<GxEPD2_750_GDEY075T7, GxEPD2_750_GDEY075T7::HEIGHT> display(
    GxEPD2_750_GDEY075T7(EPD_CS_PIN, EPD_DC_PIN, EPD_RES_PIN, EPD_BUSY_PIN));
static const bool COLOR = false;
#endif

static const uint16_t INK = GxEPD_BLACK, PAPER = GxEPD_WHITE;
static const int W = 800, H = 480;
static const int NDAYS = 5;
static const int LABEL_W = 120;
static const int COL_W = (W - LABEL_W) / NDAYS;  // 136
static const int HEAD_H = 40, DAYS_H = 28, TIDE_H = 88;
static const int ROWS_H = H - HEAD_H - DAYS_H - TIDE_H;  // 324 px shared by the spot rows
static int rowH = ROWS_H / MAX_SPOTS;                     // rows stretch to fill when fewer spots are picked

// ---------- Themes ----------
enum FillKind { NONE, SOLID, HGRAD, VGRAD, MIX };
struct Fill { FillKind kind; uint16_t c1, c2; float frac; };
struct Theme {
  Fill head; uint16_t title;
  Fill band; uint16_t bandText;
  Fill day; Fill night; uint16_t crest, now;
  uint16_t off, cross, on;          // wind tag backgrounds
  uint16_t longPeriod, lowTide;
};

static const Theme TROPICAL = {
  {HGRAD, GxEPD_GREEN, GxEPD_BLUE, 0}, GxEPD_YELLOW,
  {MIX, GxEPD_BLUE, PAPER, 0.75f}, INK,
  {VGRAD, GxEPD_GREEN, GxEPD_BLUE, 0}, {MIX, GxEPD_GREEN, PAPER, 0.45f}, GxEPD_YELLOW, GxEPD_RED,
  GxEPD_GREEN, GxEPD_YELLOW, GxEPD_RED,
  GxEPD_YELLOW, GxEPD_RED,
};
static const Theme MONO = {
  {SOLID, INK, INK, 0}, PAPER,
  {NONE, 0, 0, 0}, INK,
  {SOLID, INK, INK, 0}, {MIX, INK, PAPER, 0.5f}, INK, INK,
  INK, PAPER, PAPER,
  INK, INK,
};
static const Theme& T = COLOR ? TROPICAL : MONO;

static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static inline uint16_t mix(uint16_t c1, uint16_t c2, float frac, int x, int y) {
  return (BAYER[y & 3][x & 3] + 0.5f) / 16.0f < frac ? c2 : c1;
}

static void paint(int x0, int y0, int x1, int y1, const Fill& f) {
  if (f.kind == NONE) return;
  if (f.kind == SOLID) { display.fillRect(x0, y0, x1 - x0, y1 - y0, f.c1); return; }
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x < x1; x++) {
      float t = f.kind == HGRAD ? float(x - x0) / max(1, x1 - x0 - 1)
              : f.kind == VGRAD ? float(y - y0) / max(1, y1 - y0 - 1) : f.frac;
      display.drawPixel(x, y, mix(f.c1, f.c2, t, x, y));
    }
  }
}

// ---------- Text and shapes ----------
static const char* COMPASS[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
static const char* compass(int deg) { return COMPASS[((int)lroundf(deg / 22.5f)) % 16]; }

enum Align { LEFT, CENTER, RIGHT };

static int textWidth(const char* s, const GFXfont* f) {
  display.setFont(f);
  int16_t x1, y1; uint16_t w, h;
  display.getTextBounds(s, 0, 0, &x1, &y1, &w, &h);
  return w + x1;
}

// Baseline at y (GFX fonts). f == nullptr uses the built-in 6x8 font with y as the top.
static int text(int x, int y, const char* s, const GFXfont* f, uint16_t color = INK, Align a = LEFT) {
  int adv = textWidth(s, f);
  display.setFont(f);
  display.setTextColor(color);
  display.setTextSize(1);
  display.setCursor(a == LEFT ? x : a == CENTER ? x - adv / 2 : x - adv, y);
  display.print(s);
  return adv;
}

static void thickLine(float x0, float y0, float x1, float y1, uint16_t c) {
  display.drawLine(x0, y0, x1, y1, c);
  display.drawLine(x0 + 1, y0, x1 + 1, y1, c);
}

static void arrow(int cx, int cy, int degFrom, int r = 7) {
  float a = (degFrom + 180) * DEG_TO_RAD;
  float tx = cx + sinf(a) * r, ty = cy - cosf(a) * r;
  thickLine(cx - sinf(a) * r, cy + cosf(a) * r, tx, ty, INK);
  for (int s : {150, -150}) {
    float b = (degFrom + 180 + s) * DEG_TO_RAD;
    thickLine(tx, ty, tx + sinf(b) * 5, ty - cosf(b) * 5, INK);
  }
}

static const char* windQuality(int facing, int fromDeg) {
  int diff = abs(((fromDeg - (facing + 180)) % 360 + 540) % 360 - 180);
  return diff <= 45 ? "off" : diff <= 110 ? "cross" : "on";
}

static bool sameDay(const char* date, const struct tm& now) {
  return atoi(date) == now.tm_year + 1900 && atoi(date + 5) == now.tm_mon + 1 && atoi(date + 8) == now.tm_mday;
}

static void dayLabel(const char* date, const struct tm& now, char* out, size_t n) {
  if (sameDay(date, now)) { strlcpy(out, "Today", n); return; }
  struct tm t = {};
  t.tm_year = atoi(date) - 1900; t.tm_mon = atoi(date + 5) - 1; t.tm_mday = atoi(date + 8); t.tm_hour = 12;
  mktime(&t);
  strftime(out, n, "%a %e", &t);
}

// ---------- Sections ----------
static void drawHeader(const Bundle& b, const struct tm& now, float batteryV) {
  paint(0, 0, W, HEAD_H, T.head);
  text(14, 28, "SURF FORECAST", &FreeSansBold12pt7b, T.title);
  char tbuf[24], buf[64];
  strftime(tbuf, sizeof(tbuf), "%a %l:%M %p", &now);
  snprintf(buf, sizeof(buf), "updated %s", tbuf);
  int x = W - 14 - textWidth(buf, &FreeSans9pt7b);
  text(x, 26, buf, &FreeSans9pt7b, T.title);
  if (b.waterTempF > -99) {
    snprintf(buf, sizeof(buf), "Water %d F", b.waterTempF);
    int wx = x - 28 - textWidth(buf, &FreeSans9pt7b);
    int adv = text(wx, 26, buf, &FreeSans9pt7b, T.title);
    display.drawCircle(wx + adv - 15, 14, 2, T.title);  // degree sign in the gap before F
    x = wx;
  }
  if (batteryV < BATTERY_LOW_V) {
    int bx = x - 46;
    display.drawRect(bx, 13, 26, 14, T.title);
    display.fillRect(bx + 26, 17, 3, 6, T.title);
    display.fillRect(bx + 3, 16, 4, 8, COLOR ? GxEPD_RED : T.title);
  }
}

// Hourly height for the graph: the Open-Meteo offshore curve gives the shape through
// the day, scaled so the day's peak matches OpenSwells' surf height for this spot.
static float graphFt(const SpotForecast& sf, int idx) {
  if (idx >= sf.numHours) return NAN;
  float v = sf.hourlyWaveFt[idx];
  int di = idx / 24;
  if (isnan(v) || di >= sf.numDays) return v;
  const DayForecast& d = sf.days[di];
  if (d.hasSurf && d.waveMaxFt > 0.1f) v *= d.surfHiFt / d.waveMaxFt;
  return v;
}

static void drawGraph(const SpotForecast& sf, int start, int y0, float topFt, const struct tm& now, int sunsetH) {
  const int gy0 = y0 + 36, gy1 = y0 + rowH - 26, gx0 = LABEL_W, gx1 = LABEL_W + NDAYS * COL_W;
  // scale lines + labels
  int step = topFt <= 6 ? 2 : 4;
  for (int ft = step; ft <= topFt; ft += step) {
    int yy = gy1 - (gy1 - gy0) * ft / topFt;
    char lbl[8]; snprintf(lbl, sizeof(lbl), "%dft", ft);
    display.setFont(nullptr);
    display.setTextColor(INK);
    display.setCursor(LABEL_W - 6 - 6 * strlen(lbl), yy - 4);
    display.print(lbl);
    for (int xx = gx0; xx < gx1; xx += 5) display.drawPixel(xx, yy, INK);
  }
  int n = NDAYS * 24;
  for (int k = 0; k < n; k++) {
    int idx = start * 24 + k;
    float ft = graphFt(sf, idx);
    if (isnan(ft)) continue;
    int xa = gx0 + (gx1 - gx0) * k / n, xb = gx0 + (gx1 - gx0) * (k + 1) / n;
    int ytop = gy1 - (int)((gy1 - gy0) * min(ft, topFt) / topFt);
    int hod = k % 24;
    bool night = hod < 6 || hod >= sunsetH;
    for (int xx = xa; xx < xb; xx++) {
      for (int yy = ytop; yy < gy1; yy++) {
        uint16_t c;
        if (night) c = mix(T.night.c1, T.night.c2, T.night.frac, xx, yy);
        else if (T.day.kind == VGRAD) c = mix(T.day.c1, T.day.c2, float(yy - ytop) / max(1, gy1 - ytop), xx, yy);
        else c = T.day.c1;
        display.drawPixel(xx, yy, c);
      }
    }
    display.drawFastHLine(xa, ytop, xb - xa, T.crest);
    display.drawFastHLine(xa, ytop + 1, xb - xa, T.crest);
  }
  display.drawFastHLine(gx0, gy1, gx1 - gx0, INK);
  if (start == 0) {
    int nx = gx0 + COL_W * (now.tm_hour * 60 + now.tm_min) / (24 * 60);
    display.fillRect(nx, gy0 - 2, 2, gy1 - gy0 + 2, T.now);
  }
}

static void tag(int x, int y, const char* label, uint16_t bg) {
  int tw = textWidth(label, &FreeSans9pt7b) + 8;
  uint16_t fg = (bg == PAPER || bg == GxEPD_YELLOW) ? INK : PAPER;
  display.fillRoundRect(x, y - 14, tw, 18, 3, bg);
  if (bg == PAPER) display.drawRoundRect(x, y - 14, tw, 18, 3, INK);
  text(x + 4, y, label, &FreeSans9pt7b, fg);
}

static void drawCell(int x, int y0, const DayForecast& d, const SpotSetting& spot) {
  int facing = spot.facing;
  char buf[16];
  if (d.hasSurf && d.surfLo == 0) snprintf(buf, sizeof(buf), "<%d", d.surfHi);
  else if (d.hasSurf) snprintf(buf, sizeof(buf), "%d-%d", d.surfLo, d.surfHi);
  else snprintf(buf, sizeof(buf), "%d-%d", max(0, (int)floorf(d.waveMaxFt * 0.8f)),
                max(1, (int)ceilf(d.waveMaxFt)));  // OpenSwells unavailable: offshore model
  int adv = text(x, y0 + 28, buf, &FreeSansBold18pt7b);
  text(x + adv + 2, y0 + 28, "ft", &FreeSans9pt7b);

  int px = x + 74;
  snprintf(buf, sizeof(buf), "%ds", d.swellPeriodS);
  if (d.swellPeriodS >= 14) {
    int pw = textWidth(buf, &FreeSansBold9pt7b);
    display.fillRect(px - 2, y0 + 2, pw + 4, 18, T.longPeriod);
    text(px, y0 + 16, buf, &FreeSansBold9pt7b, T.longPeriod == GxEPD_YELLOW ? INK : PAPER);
  } else {
    text(px, y0 + 16, buf, &FreeSansBold9pt7b);
  }
  text(px, y0 + 32, compass(d.swellDirDeg), &FreeSansBold9pt7b);

  // Wind strip: morning / midday / afternoon blocks colored by off / cross / on
  int sy0 = y0 + rowH - 20, sh = 18;
  int seg = (COL_W - 14) / 3;
  for (int w = 0; w < 3; w++) {
    if (!d.hasWind[w]) continue;
    int sx = x + w * seg, sw = seg - 3;
    const char* q = windQuality(facing, d.windDir[w]);
    uint16_t bg = q[1] == 'f' ? T.off : q[0] == 'c' ? T.cross : T.on;
    uint16_t fg = (bg == PAPER || bg == GxEPD_YELLOW) ? INK : PAPER;
    display.fillRoundRect(sx, sy0, sw, sh, 3, bg);
    if (bg == PAPER) {
      display.drawRoundRect(sx, sy0, sw, sh, 3, INK);
      if (q[0] == 'o') display.drawRoundRect(sx + 1, sy0 + 1, sw - 2, sh - 2, 3, INK);  // mono "on": double outline
    }
    snprintf(buf, sizeof(buf), "%d", d.windMph[w]);
    text(sx + sw / 2, sy0 + 14, buf, &FreeSansBold9pt7b, fg, CENTER);
  }
}

static void drawTides(const TideTable& tt, int col, const char* date) {
  int ty = H - TIDE_H;
  int x = LABEL_W + col * COL_W + 8, k = 0;
  for (int e = 0; e < tt.count && k < 4; e++) {
    const TideEvent& ev = tt.events[e];
    if (strncmp(ev.date, date, 10) != 0) continue;
    bool low = ev.type == 'L' && ev.ft <= 0.5f;
    const GFXfont* f = low ? &FreeSansBold9pt7b : &FreeSans9pt7b;
    uint16_t c = low ? T.lowTide : INK;
    int h12 = ev.hour % 12 == 0 ? 12 : ev.hour % 12;
    char buf[24];
    snprintf(buf, sizeof(buf), "%c %d:%02d%c", ev.type, h12, ev.minute, ev.hour < 12 ? 'a' : 'p');
    int y = ty + 16 + k * 16;
    text(x, y, buf, f, c);
    snprintf(buf, sizeof(buf), "%.1f", ev.ft);
    text(x + COL_W - 16, y, buf, f, c, RIGHT);
    k++;
  }
}

// ---------- Public ----------
void displayInit() {
  hspi.begin(EPD_SCK_PIN, -1, EPD_MOSI_PIN, -1);
  display.epd2.selectSPI(hspi, SPISettings(2000000, MSBFIRST, SPI_MODE0));
  display.init(0);
  display.setRotation(0);
}

void renderForecast(const Bundle& b, const struct tm& now, float batteryV, const String& pairCode) {
  rowH = ROWS_H / max(1, settings.numSpots);
  int nowMin = now.tm_hour * 60 + now.tm_min;
  int start = nowMin >= b.sunsetHour * 60 + b.sunsetMinute ? 1 : 0;  // keep "Today" until sunset

  float maxFt = 0;
  for (int s = 0; s < settings.numSpots; s++)
    for (int k = start * 24; k < (start + NDAYS) * 24 && k < b.spots[s].numHours; k++)
      if (!isnan(graphFt(b.spots[s], k))) maxFt = max(maxFt, graphFt(b.spots[s], k));
  float topFt = max(4.0f, ceilf(maxFt / 2) * 2);

  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(PAPER);
    drawHeader(b, now, batteryV);
    paint(0, HEAD_H, W, HEAD_H + DAYS_H, T.band);
    for (int i = 0; i < NDAYS; i++) {
      int di = start + i;
      if (di >= b.spots[0].numDays) break;
      char lbl[16];
      dayLabel(b.spots[0].days[di].date, now, lbl, sizeof(lbl));
      text(LABEL_W + i * COL_W + COL_W / 2, HEAD_H + 20, lbl, &FreeSansBold9pt7b, T.bandText, CENTER);
    }
    display.fillRect(0, HEAD_H + DAYS_H - 1, W, 2, INK);

    for (int r = 0; r < settings.numSpots; r++) {
      int y0 = HEAD_H + DAYS_H + r * rowH;
      char name[24];
      strlcpy(name, settings.spots[r].name, sizeof(name));
      for (char* c = name; *c; c++) *c = toupper(*c);
      char* sp = strchr(name, ' ');
      if (sp) *sp = 0;
      text(12, y0 + 22, name, &FreeSansBold9pt7b);
      if (sp) text(12, y0 + 42, sp + 1, &FreeSansBold9pt7b);
      display.setFont(nullptr);
      display.setTextColor(INK);
      display.setCursor(12, y0 + rowH - 15);
      display.print("wind 7a 12p 4p");
      drawGraph(b.spots[r], start, y0, topFt, now, b.sunsetHour);
      for (int i = 0; i < NDAYS; i++) {
        int di = start + i;
        if (di >= b.spots[r].numDays) break;
        drawCell(LABEL_W + i * COL_W + 8, y0, b.spots[r].days[di], settings.spots[r]);
      }
      display.drawFastHLine(0, y0 + rowH, W, INK);
    }
    for (int i = 0; i < NDAYS; i++)
      display.drawFastVLine(LABEL_W + i * COL_W, HEAD_H + DAYS_H, H - HEAD_H - DAYS_H, INK);

    int ty = H - TIDE_H;
    text(12, ty + 18, "TIDES", &FreeSansBold9pt7b);
    text(12, ty + 36, settings.spots[0].tideName, &FreeSans9pt7b);
    display.setFont(nullptr);
    display.setTextColor(INK);
    if (pairCode.length()) {
      // Not linked to an owner yet: show the code to enter on the website.
      display.setCursor(8, ty + 46);
      display.print("Pair at " SITE_URL);
      text(8, ty + 72, pairCode.c_str(), &FreeSansBold9pt7b, COLOR ? GxEPD_RED : INK);
    } else {
      display.setCursor(8, ty + 64);
      display.print("data: openswells.com");
    }
    for (int i = 0; i < NDAYS; i++) {
      int di = start + i;
      if (di >= b.spots[0].numDays) break;
      drawTides(b.tides[0], i, b.spots[0].days[di].date);
    }
  } while (display.nextPage());
}

void renderMessage(const char* title, const char* line) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(PAPER);
    paint(0, 0, W, HEAD_H, T.head);
    text(14, 28, "DUCK-DIVE", &FreeSansBold12pt7b, T.title);
    text(W / 2, 220, title, &FreeSansBold24pt7b, INK, CENTER);
    text(W / 2, 270, line, &FreeSans9pt7b, INK, CENTER);
  } while (display.nextPage());
}

struct QrCtx { int x0, y0, scale; };

static QrCtx qrCtx;  // global so it works whichever callback form the core calls

static void qrDraw(esp_qrcode_handle_t qr) {
  QrCtx* c = &qrCtx;
  int size = esp_qrcode_get_size(qr);
  display.fillRect(c->x0 - 2 * c->scale, c->y0 - 2 * c->scale, (size + 4) * c->scale, (size + 4) * c->scale, PAPER);
  for (int y = 0; y < size; y++)
    for (int x = 0; x < size; x++)
      if (esp_qrcode_get_module(qr, x, y))
        display.fillRect(c->x0 + x * c->scale, c->y0 + y * c->scale, c->scale, c->scale, INK);
}

// Uses the QR encoder built into the ESP32 core.
static void drawQr(const char* payload, int x0, int y0, int scale) {
  qrCtx = {x0, y0, scale};
  esp_qrcode_config_t cfg = {};
  cfg.display_func = qrDraw;
  cfg.max_qrcode_version = 6;
  cfg.qrcode_ecc_level = ESP_QRCODE_ECC_MED;
  esp_qrcode_generate(&cfg, payload);
}

void renderSetup(const String& apName) {
  String payload = "WIFI:T:nopass;S:" + apName + ";;";
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(PAPER);
    paint(0, 0, W, HEAD_H, T.head);
    text(14, 28, "DUCK-DIVE", &FreeSansBold12pt7b, T.title);
    text(W - 14, 26, "Let's get you set up", &FreeSans9pt7b, T.title, RIGHT);
    drawQr(payload.c_str(), 60, 110, 8);
    int x = 380;
    text(x, 120, "1. Scan with your phone", &FreeSansBold12pt7b);
    text(x, 146, "or join this Wi-Fi network:", &FreeSans9pt7b);
    text(x, 176, apName.c_str(), &FreeSansBold12pt7b, COLOR ? GxEPD_BLUE : INK);
    text(x, 230, "2. A setup page opens.", &FreeSansBold12pt7b);
    text(x, 256, "If not, browse to 192.168.4.1", &FreeSans9pt7b);
    text(x, 310, "3. Pick your home Wi-Fi", &FreeSansBold12pt7b);
    text(x, 336, "and type its password.", &FreeSans9pt7b);
    text(x, 400, "Setup waits 10 minutes. To start again,", &FreeSans9pt7b);
    text(x, 422, "hold the left button for 3 seconds.", &FreeSans9pt7b);
  } while (display.nextPage());
}

void displaySleep() { display.hibernate(); }
