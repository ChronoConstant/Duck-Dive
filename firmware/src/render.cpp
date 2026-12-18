// Draws the layout: an overview page plus one detail page per spot.
// To see changes without the device: tools/host_render/run.sh compiles this
// file on a PC and writes each page to PNG.
#include <SPI.h>
#include <GxEPD2_BW.h>
#include <GxEPD2_7C.h>
#include <qrcode.h>
#include "fonts.h"
#include "render.h"

static SPIClass hspi(HSPI);

#if defined(MODEL_E1002)
// 7.3" six-color panel. Paged drawing: the full 4-bit frame would not fit in internal RAM.
#define MAX_DISPLAY_BUFFER_SIZE 16000u
#define PAGE_ROWS(EPD) ((EPD::HEIGHT <= MAX_DISPLAY_BUFFER_SIZE / (EPD::WIDTH / 2)) ? EPD::HEIGHT : MAX_DISPLAY_BUFFER_SIZE / (EPD::WIDTH / 2))
static GxEPD2_7C<GxEPD2_730c_GDEP073E01, PAGE_ROWS(GxEPD2_730c_GDEP073E01)> display(
    GxEPD2_730c_GDEP073E01(EPD_CS_PIN, EPD_DC_PIN, EPD_RES_PIN, EPD_BUSY_PIN));
static const bool COLOR = true;
static const uint16_t BLUE = GxEPD_BLUE, GREEN = GxEPD_GREEN, RED = GxEPD_RED, YELLOW = GxEPD_YELLOW;
#else
// 7.5" black/white panel: every accent colour becomes black; yellow becomes white
// with a black outline wherever it is used as a fill.
static GxEPD2_BW<GxEPD2_750_GDEY075T7, GxEPD2_750_GDEY075T7::HEIGHT> display(
    GxEPD2_750_GDEY075T7(EPD_CS_PIN, EPD_DC_PIN, EPD_RES_PIN, EPD_BUSY_PIN));
static const bool COLOR = false;
static const uint16_t BLUE = GxEPD_BLACK, GREEN = GxEPD_BLACK, RED = GxEPD_BLACK, YELLOW = GxEPD_WHITE;
#endif

static const uint16_t INK = GxEPD_BLACK, WHITE = GxEPD_WHITE;
static const int W = 800, H = 480;
static const int HEAD_H = 34;
static const int NDAYS = 5;

// ---------- small helpers ----------
static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
static inline uint16_t mix(uint16_t c1, uint16_t c2, float frac, int x, int y) {
  return (BAYER[y & 3][x & 3] + 0.5f) / 16.0f < frac ? c2 : c1;
}
static inline bool dark(uint16_t c) { return c != WHITE && c != YELLOW; }
static inline uint16_t textOn(uint16_t bg) { return dark(bg) ? WHITE : INK; }

static const char* COMPASS[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                                "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
static const char* compass(int deg) { return COMPASS[((int)lroundf(((deg % 360) + 360) % 360 / 22.5f)) % 16]; }

// ---------- text ----------
enum HAlign { L, C, R };
enum VAlign { TOP, MID, BASE, BOTTOM };   // like PIL anchors a / m / s / d

static int advance(const char* s, const Font& f) {
  int w = 0;
  for (; *s; s++) {
    uint8_t c = *s;
    if (c < f.gfx->first || c > f.gfx->last) continue;
    w += pgm_read_byte(&f.gfx->glyph[c - f.gfx->first].xAdvance);
  }
  return w;
}

static int text(float x, float y, const char* s, const Font& f, uint16_t color = INK, HAlign h = L, VAlign v = TOP) {
  int adv = advance(s, f);
  int bx = h == L ? x : h == C ? x - adv / 2.0f : x - adv;
  int by = v == TOP ? y + f.ascent : v == MID ? y + (f.ascent - f.descent) / 2.0f : v == BASE ? y : y - f.descent;
  display.setFont(f.gfx);
  display.setTextColor(color);
  display.setTextSize(1);
  display.setCursor(bx, by);
  display.print(s);
  return adv;
}

// "3-5" with a small "ft" after it. y is the top of the big text.
static int withFt(float x, float y, const char* label, const Font& big, const Font& small, uint16_t color, bool center) {
  int wl = advance(label, big);
  int total = wl + 3 + advance("ft", small);
  if (center) x -= total / 2.0f;
  text(x, y, label, big, color);
  text(x + wl + 3, y + big.ascent * 0.42f, "ft", small, color);
  return total;
}

// ---------- shapes ----------
static bool insideRound(int x, int y, int x0, int y0, int x1, int y1, int r) {
  int cx = x < x0 + r ? x0 + r : x > x1 - r ? x1 - r : x;
  int cy = y < y0 + r ? y0 + r : y > y1 - r ? y1 - r : y;
  return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}

static const uint16_t NOFILL = 0x1234;  // "no fill": not one of the panel colours

static void roundBox(int x0, int y0, int x1, int y1, int r, uint16_t fill, uint16_t edge, int width = 2) {
  if (fill != NOFILL) display.fillRoundRect(x0, y0, x1 - x0 + 1, y1 - y0 + 1, r, fill);
  for (int i = 0; i < width; i++)
    display.drawRoundRect(x0 + i, y0 + i, x1 - x0 + 1 - 2 * i, y1 - y0 + 1 - 2 * i, max(1, r - i), edge);
}


static void card(int x0, int y0, int x1, int y1, int r = 10) { roundBox(x0, y0, x1, y1, r, WHITE, INK); }

static void disc(float cx, float cy, float r, uint16_t c) {
  for (int y = floorf(cy - r); y <= ceilf(cy + r); y++)
    for (int x = floorf(cx - r); x <= ceilf(cx + r); x++)
      if ((x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r) display.drawPixel(x, y, c);
}

static void thickLine(float x0, float y0, float x1, float y1, float w, uint16_t c) {
  float len = hypotf(x1 - x0, y1 - y0);
  int n = max(1, (int)ceilf(len));
  for (int i = 0; i <= n; i++) disc(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n, w / 2, c);
}

struct P { float x, y; };

static P bez(P a, P b, P c, P d, float t) {
  float u = 1 - t;
  return {u * u * u * a.x + 3 * u * u * t * b.x + 3 * u * t * t * c.x + t * t * t * d.x,
          u * u * u * a.y + 3 * u * u * t * b.y + 3 * u * t * t * c.y + t * t * t * d.y};
}

// Even-odd scanline fill of a polygon.
static void fillPoly(const P* pts, int n, uint16_t c) {
  float ymin = 1e9, ymax = -1e9;
  for (int i = 0; i < n; i++) { ymin = min(ymin, pts[i].y); ymax = max(ymax, pts[i].y); }
  float xs[64];
  for (int y = (int)ceilf(ymin); y <= (int)floorf(ymax); y++) {
    int k = 0;
    for (int i = 0; i < n && k < 64; i++) {
      P a = pts[i], b = pts[(i + 1) % n];
      if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) xs[k++] = a.x + (y - a.y) * (b.x - a.x) / (b.y - a.y);
    }
    for (int i = 1; i < k; i++)
      for (int j = i; j > 0 && xs[j - 1] > xs[j]; j--) { float t = xs[j]; xs[j] = xs[j - 1]; xs[j - 1] = t; }
    for (int i = 0; i + 1 < k; i += 2) display.drawFastHLine((int)ceilf(xs[i]), y, (int)floorf(xs[i + 1]) - (int)ceilf(xs[i]) + 1, c);
  }
}

static void arcStroke(float cx, float cy, float r, float a0, float a1, float w, uint16_t c) {
  int n = max(8, (int)(fabsf(a1 - a0) / 6));
  for (int i = 0; i <= n; i++) {
    float a = (a0 + (a1 - a0) * i / n) * DEG_TO_RAD;
    disc(cx + r * cosf(a), cy + r * sinf(a), w / 2, c);
  }
}

// ---------- icons (x, y = top-left, s = size) ----------
static void iconWave(float x, float y, float s, uint16_t c) {
  // breaking-wave silhouette, four Bezier segments
  static const P seg[4][4] = {
      {{0, 0.95}, {0.25, 0.9}, {0.3, 0.1}, {0.68, 0.08}},
      {{0.68, 0.08}, {0.95, 0.06}, {1.02, 0.4}, {0.86, 0.5}},
      {{0.86, 0.5}, {0.8, 0.3}, {0.58, 0.3}, {0.56, 0.55}},
      {{0.56, 0.55}, {0.55, 0.75}, {0.75, 0.9}, {1.0, 0.95}}};
  P pts[44];
  int n = 0;
  for (int k = 0; k < 4; k++)
    for (int i = (k ? 1 : 0); i <= 10; i++) {
      P q = bez(seg[k][0], seg[k][1], seg[k][2], seg[k][3], i / 10.0f);
      pts[n++] = {x + q.x * s, y + q.y * s};
    }
  fillPoly(pts, n, c);
}

// Condition waves ("Option A"): chains of Bezier segments in a unit square.
struct Stroke { int nseg; float p[2 + 6 * 8]; };
static const Stroke GOOD[] = {
    {3, {0.03, 0.84, 0.38, 0.84, 0.36, 0.12, 0.62, 0.12, 0.84, 0.12, 0.96, 0.28, 0.92, 0.46, 0.90, 0.56, 0.78, 0.56, 0.78, 0.46}},
    {1, {0.58, 0.16, 0.48, 0.36, 0.50, 0.74, 0.97, 0.84}},
    {1, {0.03, 0.86, 0.35, 0.86, 0.65, 0.86, 0.97, 0.86}}};
static const Stroke FAIR[] = {
    {3, {0.02, 0.76, 0.16, 0.76, 0.20, 0.36, 0.38, 0.36, 0.50, 0.36, 0.58, 0.46, 0.55, 0.56, 0.54, 0.62, 0.46, 0.62, 0.47, 0.54}},
    {1, {0.35, 0.40, 0.30, 0.56, 0.36, 0.74, 0.58, 0.78}},
    {3, {0.52, 0.78, 0.64, 0.78, 0.66, 0.54, 0.78, 0.54, 0.88, 0.54, 0.93, 0.62, 0.91, 0.68, 0.90, 0.72, 0.84, 0.72, 0.85, 0.66}},
    {1, {0.76, 0.57, 0.73, 0.66, 0.78, 0.76, 0.98, 0.78}}};
static const Stroke POOR[] = {
    {8, {0.02, 0.70, 0.10, 0.70, 0.12, 0.48, 0.22, 0.48, 0.30, 0.48, 0.32, 0.62, 0.27, 0.64,
         0.33, 0.72, 0.38, 0.70, 0.40, 0.68, 0.46, 0.66, 0.47, 0.48, 0.56, 0.48,
         0.64, 0.48, 0.66, 0.62, 0.61, 0.64, 0.67, 0.72, 0.72, 0.70, 0.74, 0.68,
         0.80, 0.66, 0.81, 0.48, 0.89, 0.48, 0.96, 0.48, 0.98, 0.60, 0.94, 0.64}}};
static const Stroke FLAT[] = {
    {1, {0.08, 0.46, 0.36, 0.46, 0.64, 0.46, 0.92, 0.46}},
    {1, {0.08, 0.66, 0.36, 0.66, 0.64, 0.66, 0.92, 0.66}}};

static void strokes(const Stroke* st, int n, float x, float y, float s, uint16_t c) {
  float r = 0.0425f * s;
  for (int k = 0; k < n; k++) {
    P p0 = {st[k].p[0], st[k].p[1]};
    for (int g = 0; g < st[k].nseg; g++) {
      const float* q = st[k].p + 2 + g * 6;
      P c1 = {q[0], q[1]}, c2 = {q[2], q[3]}, p3 = {q[4], q[5]};
      for (int i = 0; i <= 40; i++) {
        P pt = bez(p0, c1, c2, p3, i / 40.0f);
        disc(x + pt.x * s, y + pt.y * s, r, c);
      }
      p0 = p3;
    }
  }
}

static void iconCondition(float x, float y, float s, const char* cond, uint16_t c) {
  if (!strcmp(cond, "epic") || !strcmp(cond, "good")) {
    strokes(GOOD, 3, x, y, s, c);
    if (!strcmp(cond, "epic")) {
      disc(x + 0.90f * s, y + 0.10f * s, 0.055f * s, c);
      disc(x + 0.80f * s, y + 0.02f * s, 0.045f * s, c);
      disc(x + 0.98f * s, y + 0.24f * s, 0.04f * s, c);
    }
  } else if (!strcmp(cond, "fair")) strokes(FAIR, 4, x, y, s, c);
  else if (!strcmp(cond, "poor")) strokes(POOR, 1, x, y, s, c);
  else strokes(FLAT, 2, x, y, s, c);
}

static void iconWind(float x, float y, float s, uint16_t c) {
  float w = max(2.0f, s * 0.12f);
  thickLine(x, y + s * 0.25f, x + s * 0.8f, y + s * 0.25f, w, c);
  thickLine(x, y + s * 0.5f, x + s, y + s * 0.5f, w, c);
  thickLine(x, y + s * 0.75f, x + s * 0.6f, y + s * 0.75f, w, c);
  arcStroke(x + s * 0.775f, y + s * 0.25f, s * 0.2f, -90, 90, w, c);
}

static void iconTide(float x, float y, float s, uint16_t c) {
  float w = max(2.0f, s * 0.11f);
  for (int k = 0; k < 3; k++) {
    float yy = y + s * (0.25f + 0.27f * k);
    for (int i = 0; i <= 24; i++) disc(x + s * i / 24.0f, yy + sinf(i / 24.0f * TWO_PI) * s * 0.08f, w / 2, c);
  }
}

static void iconBars(float x, float y, float s, uint16_t c) {
  const float hs[4] = {0.4, 0.6, 0.8, 1.0};
  for (int k = 0; k < 4; k++) {
    float bx = x + k * s * 0.27f;
    display.fillRect(bx, y + s * (1 - hs[k]), max(2.0f, s * 0.18f), s * hs[k] + 1, c);
  }
}

static void iconThermo(float x, float y, float s, uint16_t c) {
  roundBox(x + s * 0.38f, y, x + s * 0.62f, y + s * 0.7f, s * 0.12f, NOFILL, c, 2);
  disc(x + s * 0.5f, y + s * 0.8f, s * 0.25f, c);
  thickLine(x + s * 0.5f, y + s * 0.3f, x + s * 0.5f, y + s * 0.7f, 3, c);
}

static void iconSun(float x, float y, float s, uint16_t c) {
  float cx = x + s * 0.4f, cy = y + s * 0.4f, r = s * 0.2f;
  for (int k = 0; k < 8; k++) {
    float a = k * PI / 4;
    thickLine(cx + cosf(a) * r * 1.4f, cy + sinf(a) * r * 1.4f, cx + cosf(a) * r * 2, cy + sinf(a) * r * 2, 2, c);
  }
  disc(cx, cy, r, c);
}

static void iconCloud(float x, float y, float s, uint16_t c) {
  disc(x + s * 0.5f, y + s * 0.55f, s * 0.2f, c);
  disc(x + s * 0.75f, y + s * 0.65f, s * 0.2f, c);
  display.fillRoundRect(x + s * 0.2f, y + s * 0.6f, s * 0.8f, s * 0.25f, s * 0.12f, c);
}

static void iconBolt(float x, float y, float s, uint16_t c) {
  P pts[6] = {{x + s * 0.55f, y}, {x + s * 0.15f, y + s * 0.6f}, {x + s * 0.45f, y + s * 0.6f},
              {x + s * 0.35f, y + s}, {x + s * 0.85f, y + s * 0.4f}, {x + s * 0.55f, y + s * 0.4f}};
  fillPoly(pts, 6, c);
}

static void iconLayers(float x, float y, float s, uint16_t c) {
  for (int k = 0; k < 3; k++) {
    float yy = y + s * (0.15f + 0.25f * k);
    P q[5] = {{x, yy + s * 0.15f}, {x + s * 0.5f, yy}, {x + s, yy + s * 0.15f}, {x + s * 0.5f, yy + s * 0.3f}, {x, yy + s * 0.15f}};
    for (int i = 0; i < 4; i++) thickLine(q[i].x, q[i].y, q[i + 1].x, q[i + 1].y, 2, c);
  }
}

static void iconSunset(float x, float y, float s, uint16_t c) {
  float cx = x + s * 0.5f, cy = y + s * 0.7f, r = s * 0.3f;
  for (int yy = cy - r; yy <= cy; yy++)
    for (int xx = cx - r; xx <= cx + r; xx++)
      if ((xx - cx) * (xx - cx) + (yy - cy) * (yy - cy) <= r * r) display.drawPixel(xx, yy, c);
  thickLine(x, cy, x + s, cy, 2, INK);
  const int as[5] = {200, 240, 270, 300, 340};
  for (int a : as) {
    float ra = a * DEG_TO_RAD;
    thickLine(cx + cosf(ra) * r * 1.3f, cy + sinf(ra) * r * 1.3f, cx + cosf(ra) * r * 1.7f, cy + sinf(ra) * r * 1.7f, 2, c);
  }
}

static void iconPin(float x, float y, float s, uint16_t c) {
  P tri[3] = {{x + s * 0.1f, y + s * 0.65f}, {x + s * 0.9f, y + s * 0.65f}, {x + s * 0.5f, y + s * 1.45f}};
  fillPoly(tri, 3, c);
  disc(x + s * 0.5f, y + s * 0.5f, s * 0.5f, c);
  disc(x + s * 0.5f, y + s * 0.5f, s * 0.18f, WHITE);
}

static void iconRain(float x, float y, float s, uint16_t c) {
  iconCloud(x, y - s * 0.15f, s, c);
  for (int k = 0; k < 3; k++) thickLine(x + s * (0.35f + 0.22f * k), y + s * 0.8f, x + s * (0.28f + 0.22f * k), y + s, 2, c);
}

static void iconFog(float x, float y, float s, uint16_t c) {
  for (int k = 0; k < 3; k++) thickLine(x + s * 0.05f, y + s * (0.35f + 0.22f * k), x + s * 0.95f, y + s * (0.35f + 0.22f * k), 2, c);
}

// ---------- forecast helpers ----------
struct DayView {
  const DayForecast* d;
  char surf[24];
  float hiFt;
  const char* cond;
};

static const char* condFromHeight(float h) {
  return h < 1 ? "flat" : h < 3 ? "poor" : h < 5 ? "fair" : h < 10 ? "good" : "epic";
}

static DayView view(const DayForecast& d) {
  DayView v;
  v.d = &d;
  if (d.hasSurf) {
    if (d.surfLo == 0) snprintf(v.surf, sizeof(v.surf), "<%d", d.surfHi);
    else snprintf(v.surf, sizeof(v.surf), "%d-%d", d.surfLo, d.surfHi);
    v.hiFt = d.surfHiFt;
  } else {  // OpenSwells unavailable: offshore model
    snprintf(v.surf, sizeof(v.surf), "%d-%d", max(0, (int)floorf(d.waveMaxFt * 0.8f)), max(1, (int)ceilf(d.waveMaxFt)));
    v.hiFt = d.waveMaxFt;
  }
  bool known = !strcmp(d.condition, "epic") || !strcmp(d.condition, "good") || !strcmp(d.condition, "fair") ||
               !strcmp(d.condition, "poor") || !strcmp(d.condition, "flat");
  v.cond = known ? d.condition : condFromHeight(v.hiFt);
  return v;
}

static uint16_t condColor(const char* c) {
  return !strcmp(c, "epic") ? BLUE : !strcmp(c, "good") ? GREEN : !strcmp(c, "fair") ? YELLOW : !strcmp(c, "poor") ? RED : NOFILL;
}

// Best day: highest OpenSwells score, else biggest surf.
static float dayRank(const DayForecast& d) { return d.score >= 0 ? d.score : view(d).hiFt; }

static int bestDay(const SpotForecast& sf, int start) {
  int best = 0;
  for (int i = 1; i < NDAYS && start + i < sf.numDays; i++)
    if (dayRank(sf.days[start + i]) > dayRank(sf.days[start + best])) best = i;
  return best;
}

static const char* windQuality(int facing, int fromDeg) {
  int diff = abs(((fromDeg - (facing + 180)) % 360 + 540) % 360 - 180);
  return diff <= 45 ? "off" : diff <= 110 ? "cross" : "on";
}
// Black and white panel: offshore filled, cross-shore outlined, onshore double outline.
static uint16_t windColor(const char* q) { return q[1] == 'f' ? GREEN : q[0] == 'c' ? YELLOW : (COLOR ? RED : WHITE); }

static void dayName(const char* date, char* out, size_t n) {
  struct tm t = {};
  t.tm_year = atoi(date) - 1900; t.tm_mon = atoi(date + 5) - 1; t.tm_mday = atoi(date + 8); t.tm_hour = 12;
  mktime(&t);
  strftime(out, n, "%a %e", &t);
  // "%e" pads single digits with a space: "Sun  3" -> "Sun 3"
  char* dbl = strstr(out, "  ");
  if (dbl) memmove(dbl, dbl + 1, strlen(dbl));
}

static void hm(const TideEvent& e, char* out, size_t n) {
  int h12 = e.hour % 12 == 0 ? 12 : e.hour % 12;
  snprintf(out, n, "%d:%02d%c", h12, e.minute, e.hour < 12 ? 'a' : 'p');
}

static int startDay(const Bundle& b, const struct tm& now) {
  // Keep "today" until sunset, then roll to tomorrow. Also skip days that are
  // already over when an old saved forecast is shown.
  char today[11];
  strftime(today, sizeof(today), "%Y-%m-%d", &now);
  int start = 0;
  const SpotForecast& sf = b.spots[0];
  while (start + 1 < sf.numDays && strcmp(sf.days[start].date, today) < 0) start++;
  bool isToday = strcmp(sf.days[start].date, today) == 0;
  if (isToday && now.tm_hour * 60 + now.tm_min >= b.sunsetHour * 60 + b.sunsetMinute && start + 1 < sf.numDays) start++;
  return min(start, max(0, sf.numDays - NDAYS));
}

// Hourly height for the graph: the Open-Meteo offshore shape scaled so each
// day's peak matches OpenSwells' surf height.
static float graphFt(const SpotForecast& sf, int idx) {
  if (idx >= sf.numHours) return NAN;
  float v = sf.hourlyWaveFt[idx];
  int di = idx / 24;
  if (isnan(v) || di >= sf.numDays) return v;
  const DayForecast& d = sf.days[di];
  if (d.hasSurf && d.waveMaxFt > 0.1f) v *= d.surfHiFt / d.waveMaxFt;
  return v;
}

// ---------- shared pieces ----------
static void header(int waterF, time_t fetched, int pg, int pages, float batteryV) {
  display.fillRect(0, 0, W, HEAD_H + 1, BLUE);
  iconWave(10, 5, 24, WHITE);
  int x = 44 + text(44, 17, "Surf & Tide Forecast", F_XB18, WHITE, L, MID) + 14;
  thickLine(x, 9, x, HEAD_H - 9, 2, WHITE);
  char buf[64], tbuf[24];
  struct tm t;
  localtime_r(&fetched, &t);
  strftime(tbuf, sizeof(tbuf), "%a %l:%M %p", &t);
  char* p = tbuf; while (*p == ' ') p++;
  char* dbl = strstr(p, "  "); if (dbl) memmove(dbl, dbl + 1, strlen(dbl));
  if (waterF > -99) snprintf(buf, sizeof(buf), "Water %d\x7F" "F  \xB7  Updated %s", waterF, p);
  else snprintf(buf, sizeof(buf), "Updated %s", p);
  // \xB7 (middle dot) isn't in the font; draw " - " instead
  for (char* c = buf; *c; c++) if ((uint8_t)*c == 0xB7) *c = '-';
  text(x + 14, 17, buf, F_SB14, WHITE, L, MID);
  int dotsX = W - 16 - (pages - 1) * 16;
  for (int k = 0; k < pages; k++) {
    int cx = dotsX + k * 16;
    if (k == pg) display.fillCircle(cx, 17, 5, WHITE);
    else { display.drawCircle(cx, 17, 4, WHITE); display.drawCircle(cx, 17, 3, WHITE); }
  }
  // Battery, always shown left of the page dots: 4 bars, one red bar when low.
  int bars = batteryV >= 3.95f ? 4 : batteryV >= 3.80f ? 3 : batteryV >= 3.65f ? 2 : batteryV >= BATTERY_LOW_V ? 1 : 0;
  int bx = dotsX - 46;
  display.drawRect(bx, 10, 28, 15, WHITE);
  display.drawRect(bx + 1, 11, 26, 13, WHITE);
  display.fillRect(bx + 28, 14, 3, 7, WHITE);
  for (int k = 0; k < bars; k++) display.fillRect(bx + 4 + k * 6, 14, 4, 7, WHITE);
  if (bars == 0) display.fillRect(bx + 4, 14, 4, 7, COLOR ? RED : WHITE);
}

static void chip(int x0, int y0, int x1, int y1, const char* s, bool hot) {
  roundBox(x0, y0, x1, y1, 6, hot ? RED : WHITE, hot ? RED : INK);
  text((x0 + x1) / 2.0f, (y0 + y1) / 2.0f, s, F_B13, hot ? textOn(RED) : INK, C, MID);
}

static void dayChips(const SpotForecast& sf, int start, int hot, int w) {
  const int gap = 6, y = 42;
  int x = 790 - NDAYS * w - (NDAYS - 1) * gap;
  for (int i = 0; i < NDAYS && start + i < sf.numDays; i++) {
    char nm[12];
    dayName(sf.days[start + i].date, nm, sizeof(nm));
    chip(x, y, x + w, y + 26, nm, i == hot);
    x += w + gap;
  }
}

// Wind pills: green offshore, yellow cross-shore, red onshore. On the black and
// white panel: filled = offshore, outline = cross, double outline = onshore.
static void pills(int x, int y, int facing, const DayForecast& d, int w, int h, int gap, const Font& f) {
  for (int j = 0; j < 3; j++) {
    if (!d.hasWind[j]) continue;
    const char* q = windQuality(facing, d.windDir[j]);
    uint16_t bg = windColor(q);
    int px = x + j * (w + gap);
    roundBox(px, y, px + w, y + h, 4, bg, dark(bg) ? bg : INK, 1);
    if (!COLOR && q[0] == 'o' && q[1] == 'n') roundBox(px + 2, y + 2, px + w - 2, y + h - 2, 3, NOFILL, INK, 1);
    char buf[8];
    snprintf(buf, sizeof(buf), "%d", d.windMph[j]);
    text(px + w / 2.0f, y + h / 2.0f, buf, f, textOn(bg), C, MID);
  }
}

static void bestBorder(int x0, int y0, int x1, int y1) { roundBox(x0, y0, x1, y1, 6, NOFILL, RED, 3); }

static void tag(int x, int y, const char* cond) {
  char up[8];
  strlcpy(up, cond, sizeof(up));
  for (char* c = up; *c; c++) *c = toupper(*c);
  uint16_t col = condColor(cond);
  int tw = advance(up, F_XB12) + 16;
  bool light = col == NOFILL || !dark(col);
  roundBox(x, y, x + tw, y + 18, 5, col == NOFILL ? WHITE : col, light ? INK : col, col == NOFILL ? 2 : 1);
  text(x + tw / 2.0f, y + 9, up, F_XB12, light ? INK : WHITE, C, MID);
}

// ---------- overview ----------
static void drawOverview(const Bundle& b, const struct tm& now, float batteryV, const String& pairCode) {
  int n = max(1, b.numSpots);
  int start = startDay(b, now);
  header(b.waterTempF, b.fetched, 0, 1 + n, batteryV);
  text(14, 36, "Overview", F_XB30);
  display.fillRect(14, 73, 95, 4, RED);

  // overall best day, for the chips and the tide table
  int hot = 0;
  float bestSum = -1;
  for (int i = 0; i < NDAYS; i++) {
    float sum = 0;
    for (int s = 0; s < n; s++) if (start + i < b.spots[s].numDays) sum += dayRank(b.spots[s].days[start + i]);
    if (sum > bestSum) { bestSum = sum; hot = i; }
  }
  if (pairCode.length()) {
    // Not linked to an owner yet: show the code to enter on the website.
    text(790, 46, "Pair this display at " SITE_URL, F_SB11, INK, R);
    char code[32];
    snprintf(code, sizeof(code), "code %s", pairCode.c_str());
    text(790, 60, code, F_XB15, RED, R);
  } else {
    dayChips(b.spots[0], start, hot, 70);
  }

  const int top = 82, bottom = 338, gap = 5, TX = 404;
  float ch = (bottom - top - gap * (n - 1)) / (float)n;
  float cw = (786 - TX) / (float)NDAYS;
  for (int r = 0; r < n; r++) {
    const SpotForecast& sf = b.spots[r];
    const SpotSetting& sp = settings.spots[r];
    int y0 = top + r * (ch + gap), y1 = y0 + ch;
    float ym = (y0 + y1) / 2.0f;
    card(8, y0, 792, y1);
    DayView today = view(sf.days[start]);

    // spot tile, name, rating
    display.fillRoundRect(16, ym - 26, 53, 53, 9, GREEN);
    iconCondition(20, ym - 22, 44, today.cond, WHITE);
    char name[24];
    strlcpy(name, sp.name, sizeof(name));
    char* cut = nullptr;
    int words = 1;
    for (char* c = name; *c; c++) if (*c == ' ') words++;
    if (words > 1) {  // split near the middle word, like the preview
      int target = words / 2, seen = 0;
      for (char* c = name; *c; c++) if (*c == ' ' && ++seen == target) { cut = c; break; }
    }
    if (cut) { *cut = 0; text(76, ym - 32, name, F_XB18); text(76, ym - 13, cut + 1, F_XB18); }
    else text(76, ym - 32, name, F_XB18);
    tag(76, ym + 9, today.cond);
    thickLine(180, y0 + 10, 180, y1 - 10, 2, INK);

    // today's surf
    iconWave(188, ym - 26, 24, BLUE);
    withFt(216, ym - 33, today.surf, F_XB30, F_B16, INK, false);
    char buf[24];
    snprintf(buf, sizeof(buf), "%ds %s", today.d->swellPeriodS, compass(today.d->swellDirDeg));
    text(216, ym + 8, buf, F_B16);

    // today's wind
    int peak = 0;
    for (int j = 0; j < 3; j++) if (today.d->hasWind[j]) peak = max(peak, today.d->windMph[j]);
    iconWind(318, ym - 30, 18, BLUE);
    snprintf(buf, sizeof(buf), "%d", peak);
    text(342, ym - 33, buf, F_XB18);
    text(342, ym - 14, "mph", F_B11);
    pills(316, ym + 8, sp.facing, *today.d, 24, 20, 3, F_B13);
    thickLine(TX - 4, y0 + 10, TX - 4, y1 - 10, 2, INK);

    // five days
    int bi = bestDay(sf, start);
    for (int i = 0; i < NDAYS && start + i < sf.numDays; i++) {
      DayView v = view(sf.days[start + i]);
      float x0 = TX + i * cw, cx = x0 + cw / 2;
      if (i == bi) bestBorder(x0 + 2, y0 + 5, x0 + cw - 2, y1 - 5);
      else if (i && i - 1 != bi) display.drawFastVLine(x0, y0 + 14, (y1 - 14) - (y0 + 14), INK);
      uint16_t col = INK;   // best day is marked by its red border only
      char nm[12];
      dayName(v.d->date, nm, sizeof(nm));
      text(cx, ym - 30, nm, F_B13, col, C);
      withFt(cx, ym - 13, v.surf, F_XB18, F_B9, col, true);
      text(cx, ym + 10, compass(v.d->swellDirDeg), F_B13, col, C);
    }
  }

  // tide card (first spot's station)
  const int ty0 = 343, ty1 = 468;
  // The tide table gets wider columns than the spot rows (the curve gives up
  // the room) so four bold times and heights fit per day.
  const int TTX = 330;
  const float tcw = (786 - TTX) / (float)NDAYS;
  card(8, ty0, 792, ty1);
  const TideTable& tt = b.tides[0];
  iconTide(18, ty0 + 8, 24, BLUE);
  char buf[48];
  snprintf(buf, sizeof(buf), "Tide %s", settings.spots[0].tideName[0] ? settings.spots[0].tideName : "");
  text(48, ty0 + 6, buf, F_XB18);
  // range over the shown days
  char d0[11], d5[11];
  strlcpy(d0, b.spots[0].days[start].date, sizeof(d0));
  strlcpy(d5, b.spots[0].days[min(start + NDAYS, b.spots[0].numDays) - 1].date, sizeof(d5));
  float hiFt = -99, loFt = 99;
  for (int e = 0; e < tt.count; e++) {
    if (strcmp(tt.events[e].date, d0) < 0 || strcmp(tt.events[e].date, d5) > 0) continue;
    hiFt = max(hiFt, tt.events[e].ft);
    loFt = min(loFt, tt.events[e].ft);
  }
  if (hiFt > -99) {
    snprintf(buf, sizeof(buf), "H %.1f ft - L %.1f ft", hiFt, loFt);
    text(48, ty0 + 28, buf, F_SB11);
    // tide curve: cosine between NOAA highs and lows, filled blue
    const int gx0 = 50, gx1 = TTX - 18, gy0 = ty0 + 50, gy1 = ty1 - 18;
    float vlo = floorf(loFt) - 1, vhi = ceilf(hiFt) + 1;
    for (int v = (int)vlo + 1; v < (int)vhi; v += 2) {
      float yy = gy1 - (gy1 - gy0) * (v - vlo) / (vhi - vlo);
      snprintf(buf, sizeof(buf), "%d ft", v);
      text(gx0 - 6, yy, buf, F_B9, INK, R, MID);
    }
    float spanMin = NDAYS * 24 * 60.0f;
    // minutes since midnight of the first shown day for each event
    auto evMin = [&](const TideEvent& e) {
      struct tm a = {}, z = {};
      a.tm_year = atoi(d0) - 1900; a.tm_mon = atoi(d0 + 5) - 1; a.tm_mday = atoi(d0 + 8); a.tm_hour = 12;
      z.tm_year = atoi(e.date) - 1900; z.tm_mon = atoi(e.date + 5) - 1; z.tm_mday = atoi(e.date + 8); z.tm_hour = 12;
      long days = lroundf(difftime(mktime(&z), mktime(&a)) / 86400.0f);
      return days * 1440.0f + e.hour * 60 + e.minute;
    };
    for (int x = gx0; x <= gx1; x++) {
      float m = spanMin * (x - gx0) / (gx1 - gx0);
      for (int e = 0; e + 1 < tt.count; e++) {
        float ma = evMin(tt.events[e]), mb = evMin(tt.events[e + 1]);
        if (m < ma || m > mb || mb <= ma) continue;
        float f = (m - ma) / (mb - ma);
        float h = tt.events[e].ft + (tt.events[e + 1].ft - tt.events[e].ft) * (1 - cosf(PI * f)) / 2;
        int yy = gy1 - (gy1 - gy0) * (h - vlo) / (vhi - vlo);
        display.drawFastVLine(x, yy, gy1 - yy + 1, BLUE);
        break;
      }
    }
    for (int i = 0; i < NDAYS && start + i < b.spots[0].numDays; i++) {
      char nm[12];
      dayName(b.spots[0].days[start + i].date, nm, sizeof(nm));
      nm[3] = 0;
      text(gx0 + (gx1 - gx0) * (i + 0.5f) / NDAYS, gy1 + 3, nm, F_B11, INK, C);
    }
  }
  // Extra-bold reads best on the panel. If any day's longest pair (like
  // "12:53p -0.3") wouldn't fit its column, use the smaller font for all of them.
  bool xbFits = true;
  for (int e = 0; e < tt.count; e++) {
    char t[12], h[8];
    hm(tt.events[e], t, sizeof(t));
    snprintf(h, sizeof(h), "%.1f", tt.events[e].ft);
    if (15 + advance(t, F_XB12) + 4 + advance(h, F_XB12) > tcw - 7) xbFits = false;
  }
  const Font& tideFont = xbFits ? F_XB12 : F_B11;
  thickLine(TTX - 4, ty0 + 10, TTX - 4, ty1 - 10, 2, INK);
  for (int i = 0; i < NDAYS && start + i < b.spots[0].numDays; i++) {
    const char* date = b.spots[0].days[start + i].date;
    float x0 = TTX + i * tcw, cx = x0 + tcw / 2;
    if (i == hot) bestBorder(x0 + 2, ty0 + 5, x0 + tcw - 2, ty1 - 5);
    else if (i && i - 1 != hot) display.drawFastVLine(x0, ty0 + 14, (ty1 - 14) - (ty0 + 14), INK);
    char nm[12];
    dayName(date, nm, sizeof(nm));
    text(cx, ty0 + 10, nm, F_B13, INK, C);
    // every tide that day, in order: marker (up = high, down = low), time, height
    int k = 0;
    for (int e = 0; e < tt.count && k < 4; e++) {
      const TideEvent& ev = tt.events[e];
      if (strncmp(ev.date, date, 10) != 0) continue;
      bool low = ev.type == 'L';
      uint16_t c = low ? RED : INK;
      int yy = ty0 + 34 + k * 23;            // row top
      int mx = x0 + 10, my = yy + 6;
      if (low) display.fillTriangle(mx - 4, my - 3, mx + 4, my - 3, mx, my + 3, c);
      else     display.fillTriangle(mx - 4, my + 3, mx + 4, my + 3, mx, my - 3, c);
      char t[12], h[8];
      hm(ev, t, sizeof(t));
      snprintf(h, sizeof(h), "%.1f", ev.ft);
      const int tx = x0 + 15, hx = x0 + tcw - 7;
      const Font& f = tideFont;
      text(tx, yy, t, f, c);
      text(hx, yy, h, f, c, R);
      k++;
    }
  }
  // Data credits (OpenSwells asks for a link back; Open-Meteo data is CC-BY 4.0)
  text(786, 478, "v" FW_VERSION "  -  openswells.com - Open-Meteo - NOAA", F_B9, INK, R, BASE);
}

// ---------- detail page ----------
static const char* oceanName(float lat, float lon) {
  if (lon < -100) return "Pacific";
  if (lat < 30.7f && lon > -98 && lon < -81.5f) return "Gulf";
  return "Atlantic";
}

static void beachMap(int x0, int y0, int x1, int y1, const SpotSetting& sp, const DayForecast& today) {
  int w = x1 - x0, h = y1 - y0;
  float fa = sp.facing * DEG_TO_RAD;
  float nx = sinf(fa), ny = -cosf(fa);            // seaward, screen coords
  float tx = -ny, ty = nx;                        // along the shore
  float cx = w / 2.0f - nx * w * 0.12f, cy = h / 2.0f - ny * h * 0.12f;  // shore point
  for (int y = 0; y <= h; y++) {
    for (int x = 0; x <= w; x++) {
      if (!insideRound(x, y, 0, 0, w, h, 12)) continue;
      float side = (x - cx) * nx + (y - cy) * ny;  // > 0 at sea
      uint16_t c;
      if (fabsf(side) < 4) c = COLOR ? YELLOW : WHITE;                  // the sand
      else if (side > 0) c = BLUE;
      else {
        float inland = -side, along = (x - cx) * tx + (y - cy) * ty;
        bool street = inland > 14 && (fmodf(inland - 14, 22) < 2 || fmodf(along + 2800, 28) < 2);
        c = COLOR ? (street ? WHITE : GREEN) : mix(WHITE, INK, 0.25f, x, y);
      }
      display.drawPixel(x0 + x, y0 + y, c);
    }
  }
  // swell crests, square to the swell direction
  float sa = today.swellDirDeg * DEG_TO_RAD;
  float px = cosf(sa), py = sinf(sa);   // perpendicular to (sin, -cos)
  float sx = sinf(sa), sy = -cosf(sa);
  for (int k = 1; k <= 3; k++) {
    float mx = cx + nx * 38 * k, my = cy + ny * 38 * k;
    for (int t = -70; t <= 70; t++) {
      float tt = t / 5.0f;
      float qx = mx + px * tt * 5 + sx * 3 * sinf(tt * 0.9f), qy = my + py * tt * 5 + sy * 3 * sinf(tt * 0.9f);
      if (qx < 4 || qy < 4 || qx > w - 4 || qy > h - 4) continue;
      if ((qx - cx) * nx + (qy - cy) * ny < 8) continue;  // stay in the water
      disc(x0 + qx, y0 + qy, 1.5f, WHITE);
    }
  }
  float ox = constrain(cx + nx * w * 0.36f, 60.0f, w - 60.0f), oy = constrain(cy + ny * h * 0.36f, 30.0f, h - 30.0f);
  text(x0 + ox, y0 + oy - 11, oceanName(sp.lat, sp.lon), F_XB18, WHITE, C, MID);
  text(x0 + ox, y0 + oy + 11, "Ocean", F_XB18, WHITE, C, MID);
  iconPin(x0 + cx - 9, y0 + cy - 28, 18, RED);
  int lw = advance(sp.name, F_B13) + 16;
  float lx = min(cx + 14, (float)(w - lw - 6));
  roundBox(x0 + lx, y0 + cy - 34, x0 + lx + lw, y0 + cy - 12, 6, WHITE, INK);
  text(x0 + lx + lw / 2.0f, y0 + cy - 23, sp.name, F_B13, INK, C, MID);
  roundBox(x0, y0, x1, y1, 12, NOFILL, INK);
}

static void waveDeco(int x0, int y0, int x1, int y1) {
  card(x0, y0, x1, y1);
  float xs = x0 + (x1 - x0) * 0.45f;
  P pts[43];
  int n = 0;
  for (int i = 0; i <= 40; i++) {
    float f = i / 40.0f;
    pts[n++] = {xs + (x1 - 6 - xs) * f, y1 - 4 - 20 * powf(f, 1.6f) - 3 * sinf(f * TWO_PI)};
  }
  pts[n++] = {(float)x1 - 4, (float)y1 - 4};
  pts[n++] = {xs, (float)y1 - 4};
  fillPoly(pts, n, BLUE);
  roundBox(x0, y0, x1, y1, 10, NOFILL, INK);
}

static void cardTitle(int x0, int y0, const char* t, void (*icon)(float, float, float, uint16_t), uint16_t c = BLUE) {
  if (icon) icon(x0 + 10, y0 + 9, 18, c);
  text(x0 + 34, y0 + 8, t, F_XB15);
}

static void weatherText(int code, const char** l1, const char** l2) {
  *l2 = "";
  if (code < 0) { *l1 = "No data"; return; }
  if (code == 0) { *l1 = "Clear"; return; }
  if (code == 1) { *l1 = "Mostly"; *l2 = "Clear"; return; }
  if (code == 2) { *l1 = "Partly"; *l2 = "Cloudy"; return; }
  if (code == 3) { *l1 = "Overcast"; return; }
  if (code == 45 || code == 48) { *l1 = "Fog"; return; }
  if (code >= 51 && code <= 57) { *l1 = "Drizzle"; return; }
  if (code >= 61 && code <= 67) { *l1 = "Rain"; return; }
  if (code >= 71 && code <= 77) { *l1 = "Snow"; return; }
  if (code >= 80 && code <= 82) { *l1 = "Showers"; return; }
  if (code >= 95) { *l1 = "Thunder-"; *l2 = "storms"; return; }
  *l1 = "Mixed";
}

static void drawDetail(const Bundle& b, int idx, const struct tm& now, float batteryV) {
  const SpotForecast& sf = b.spots[idx];
  const SpotSetting& sp = settings.spots[idx];
  int start = startDay(b, now);
  DayView today = view(sf.days[start]);
  int bi = bestDay(sf, start);
  header(sf.waterTempF, b.fetched, idx + 1, 1 + max(1, b.numSpots), batteryV);

  // title row: back button, name, day chips
  roundBox(10, 42, 52, 70, 7, WHITE, INK);
  thickLine(20, 56, 42, 56, 3, INK);
  thickLine(20, 56, 28, 48, 3, INK);
  thickLine(20, 56, 28, 64, 3, INK);
  text(62, 37, sp.name, F_XB24);
  char buf[64];
  snprintf(buf, sizeof(buf), "beach faces %s  -  tides %s", compass(sp.facing), sp.tideName[0] ? sp.tideName : "n/a");
  text(63, 76, buf, F_SB11, INK, L, BASE);
  display.fillRect(63, 79, 38, 3, RED);
  dayChips(sf, start, bi, 62);

  // map + 5-day trend
  beachMap(10, 86, 388, 222, sp, *today.d);
  const int tb0 = 396, tb1 = 790;
  card(tb0, 86, tb1, 222, 12);
  iconBars(406, 93, 15, BLUE);
  text(430, 90, "5-Day Surf Trend", F_XB15);
  float cw = (tb1 - tb0 - 16) / (float)NDAYS;
  for (int i = 0; i < NDAYS && start + i < sf.numDays; i++) {
    DayView v = view(sf.days[start + i]);
    float x0 = tb0 + 8 + i * cw, cx = x0 + cw / 2;
    if (i == bi) bestBorder(x0 + 1, 110, x0 + cw - 1, 170);
    else if (i && i - 1 != bi) display.drawFastVLine(x0, 116, 50, INK);
    uint16_t c = INK;
    char nm[12];
    dayName(v.d->date, nm, sizeof(nm));
    text(cx, 113, nm, F_B11, c, C);
    withFt(cx, 128, v.surf, F_XB18, F_B9, c, true);
    snprintf(buf, sizeof(buf), "%ds %s", v.d->swellPeriodS, compass(v.d->swellDirDeg));
    text(cx, 151, buf, F_B11, c, C);
  }
  // hourly swell: daylight solid, night dithered
  {
    const int gx0 = tb0 + 8, gx1 = tb1 - 8, gy0 = 176, gy1 = 214;
    int nH = NDAYS * 24;
    float top = 0.1f;
    for (int k = 0; k < nH; k++) { float v = graphFt(sf, start * 24 + k); if (!isnan(v)) top = max(top, v); }
    for (int k = 0; k < nH; k++) {
      float v = graphFt(sf, start * 24 + k);
      if (isnan(v)) continue;
      int xa = gx0 + (gx1 - gx0) * k / nH, xb = gx0 + (gx1 - gx0) * (k + 1) / nH;
      int yt = gy1 - (int)((gy1 - gy0) * v / top);
      int hod = k % 24;
      bool night = hod < 7 || hod * 60 >= b.sunsetHour * 60 + b.sunsetMinute;
      for (int x = xa; x < max(xa + 1, xb); x++)
        for (int y = yt; y <= gy1; y++) display.drawPixel(x, y, night ? mix(BLUE, WHITE, 0.55f, x, y) : BLUE);
    }
  }

  // 4 x 2 cards
  const float ccw = (780 - 3 * 8) / 4.0f;
  const int rows[2][2] = {{230, 348}, {356, 474}};
  int bx[8][4];
  for (int r = 0; r < 2; r++)
    for (int c = 0; c < 4; c++) {
      int* q = bx[r * 4 + c];
      q[0] = 10 + c * (ccw + 8); q[1] = rows[r][0]; q[2] = 10 + c * (ccw + 8) + ccw; q[3] = rows[r][1];
    }

  // surf
  int* q = bx[0];
  waveDeco(q[0], q[1], q[2], q[3]);
  cardTitle(q[0], q[1], "Surf", iconWave);
  withFt(q[0] + 14, q[1] + 34, today.surf, F_XB34, F_B16, INK, false);
  snprintf(buf, sizeof(buf), "%ds %s", today.d->swellPeriodS, compass(today.d->swellDirDeg));
  text(q[0] + 14, q[1] + 80, buf, F_B16);

  // wind
  q = bx[1];
  waveDeco(q[0], q[1], q[2], q[3]);
  cardTitle(q[0], q[1], "Wind", iconWind);
  const char* lbl[3] = {"7a", "12p", "4p"};
  for (int j = 0; j < 3; j++) text(q[0] + 14 + j * 52 + 22, q[1] + 34, lbl[j], F_B11, INK, C);
  pills(q[0] + 14, q[1] + 50, sp.facing, *today.d, 44, 28, 8, F_B16);
  if (today.d->hasWind[0]) {
    const char* wq = windQuality(sp.facing, today.d->windDir[0]);
    snprintf(buf, sizeof(buf), "%s AM", wq[1] == 'f' ? "Offshore" : wq[0] == 'c' ? "Cross-shore" : "Onshore");
    text(q[0] + 14, q[1] + 86, buf, F_B13);
  }

  // tides today (this spot's station)
  q = bx[2];
  card(q[0], q[1], q[2], q[3]);
  snprintf(buf, sizeof(buf), "Tide (%s)", sp.tideName[0] ? sp.tideName : "n/a");
  cardTitle(q[0], q[1], buf, iconTide);
  const TideTable& tt = b.tides[idx];
  int k = 0;
  for (int e = 0; e < tt.count && k < 4; e++) {
    const TideEvent& ev = tt.events[e];
    if (strncmp(ev.date, today.d->date, 10) != 0) continue;
    uint16_t c = ev.type == 'L' && ev.ft <= 0.5f ? RED : INK;
    int yy = q[1] + 32 + k * 20;
    char t[12], s[2] = {ev.type, 0};
    hm(ev, t, sizeof(t));
    text(q[0] + 16, yy, s, F_B16, c);
    text(q[0] + 36, yy, t, F_B16, c);
    snprintf(buf, sizeof(buf), "%.1f", ev.ft);
    text(q[2] - 14, yy, buf, F_B16, c, R);
    k++;
  }

  // water temperature
  q = bx[3];
  waveDeco(q[0], q[1], q[2], q[3]);
  cardTitle(q[0], q[1], "Water Temp", iconThermo);
  int wt = sf.waterTempF;
  if (wt > -99) {
    snprintf(buf, sizeof(buf), "%d\x7F" "F", wt);
    text(q[0] + 14, q[1] + 30, buf, F_XB34);
    text(q[0] + 14, q[1] + 80, wt < 56 ? "4/3 + booties" : wt < 62 ? "4/3 wetsuit" : "3/2 wetsuit", F_B13);
  }

  // weather
  q = bx[4];
  waveDeco(q[0], q[1], q[2], q[3]);
  int wc = today.d->weatherCode;
  if (wc <= 1) iconSun(q[0] + 8, q[1] + 5, 22, COLOR ? YELLOW : INK);
  else if (wc == 2) { iconSun(q[0] + 8, q[1] + 5, 22, COLOR ? YELLOW : INK); iconCloud(q[0] + 12, q[1] + 11, 18, BLUE); }
  else if (wc == 45 || wc == 48) iconFog(q[0] + 10, q[1] + 6, 20, BLUE);
  else if ((wc >= 51 && wc <= 67) || (wc >= 80 && wc <= 82)) iconRain(q[0] + 10, q[1] + 8, 20, BLUE);
  else if (wc >= 95) { iconCloud(q[0] + 10, q[1] + 4, 20, BLUE); iconBolt(q[0] + 16, q[1] + 16, 12, COLOR ? YELLOW : INK); }
  else iconCloud(q[0] + 10, q[1] + 8, 20, BLUE);
  text(q[0] + 38, q[1] + 8, "Weather", F_XB15);
  const char *l1, *l2;
  weatherText(wc, &l1, &l2);
  text(q[0] + 14, q[1] + 36, l1, F_XB22);
  if (*l2) text(q[0] + 14, q[1] + 61, l2, F_XB22);

  // swell power: offshore wave power ~ 0.49 * Hs(m)^2 * T(s) kW/m
  q = bx[5];
  waveDeco(q[0], q[1], q[2], q[3]);
  cardTitle(q[0], q[1], "Swell Power", iconBolt);
  float hs = today.d->swellMaxFt * 0.3048f;
  float kw = 0.49f * hs * hs * today.d->swellPeriodS;
  const char* lvl = kw < 10 ? "Low" : kw < 30 ? "Moderate" : "High";
  text(q[0] + 14, q[1] + 34, lvl, kw < 10 || kw >= 30 ? F_XB24 : F_XB22);
  snprintf(buf, sizeof(buf), "%.0f kW/m offshore", kw);
  text(q[0] + 14, q[1] + 70, buf, F_B13);

  // sunset
  q = bx[6];
  waveDeco(q[0], q[1], q[2], q[3]);
  cardTitle(q[0], q[1], "Sunset", iconSunset, RED);
  int sh = b.sunsetHour % 12 == 0 ? 12 : b.sunsetHour % 12;
  snprintf(buf, sizeof(buf), "%d:%02d", sh, b.sunsetMinute);
  int tw = text(q[0] + 14, q[1] + 32, buf, F_XB34);
  text(q[0] + 18 + tw, q[1] + 50, b.sunsetHour < 12 ? "am" : "pm", F_B16);

  // consistency from swell period
  q = bx[7];
  waveDeco(q[0], q[1], q[2], q[3]);
  cardTitle(q[0], q[1], "Consistency", iconLayers);
  int p = today.d->swellPeriodS;
  const char* cl = p >= 14 ? "High" : p >= 11 ? "Medium" : "Low";
  uint16_t ccol = p >= 14 ? RED : p >= 11 ? YELLOW : GREEN;
  int pw = advance(cl, F_XB22) + 24;
  roundBox(q[0] + 14, q[1] + 34, q[0] + 14 + pw, q[1] + 64, 7, ccol, dark(ccol) ? ccol : INK);
  text(q[0] + 14 + pw / 2.0f, q[1] + 49, cl, F_XB22, textOn(ccol), C, MID);
  snprintf(buf, sizeof(buf), "%ds %s", p, p >= 14 ? "groundswell" : p >= 11 ? "mid-period" : "short-period");
  text(q[0] + 14, q[1] + 72, buf, F_B11);
}

// ---------- public ----------
void displayInit() {
  hspi.begin(EPD_SCK_PIN, -1, EPD_MOSI_PIN, -1);
  display.epd2.selectSPI(hspi, SPISettings(2000000, MSBFIRST, SPI_MODE0));
  display.init(0);
  display.setRotation(0);
}

void renderPage(const Bundle& b, int page, const struct tm& now, float batteryV, const String& pairCode) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(WHITE);
    if (page <= 0 || page > b.numSpots) drawOverview(b, now, batteryV, pairCode);
    else drawDetail(b, page - 1, now, batteryV);
  } while (display.nextPage());
}

static void plainHeader(const char* right) {
  display.fillRect(0, 0, W, HEAD_H + 1, BLUE);
  iconWave(10, 5, 24, WHITE);
  text(44, 17, "Duck-Dive", F_XB18, WHITE, L, MID);
  if (right) text(W - 14, 17, right, F_SB14, WHITE, R, MID);
}

void renderMessage(const char* title, const char* line) {
  display.setFullWindow();
  display.firstPage();
  do {
    display.fillScreen(WHITE);
    plainHeader(nullptr);
    text(W / 2, 220, title, F_XB34, INK, C, MID);
    text(W / 2, 268, line, F_SB14, INK, C, MID);
  } while (display.nextPage());
}

struct QrCtx { int x0, y0, scale; };
static QrCtx qrCtx;  // global so it works whichever callback form the core calls

static void qrDraw(esp_qrcode_handle_t qr) {
  QrCtx* c = &qrCtx;
  int size = esp_qrcode_get_size(qr);
  display.fillRect(c->x0 - 2 * c->scale, c->y0 - 2 * c->scale, (size + 4) * c->scale, (size + 4) * c->scale, WHITE);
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
    display.fillScreen(WHITE);
    plainHeader("Let's get you set up");
    drawQr(payload.c_str(), 60, 110, 8);
    int x = 380;
    text(x, 100, "1. Scan with your phone", F_XB18);
    text(x, 126, "or join this Wi-Fi network:", F_SB14);
    text(x, 152, apName.c_str(), F_XB18, BLUE);
    text(x, 210, "2. A setup page opens.", F_XB18);
    text(x, 236, "If not, browse to 192.168.4.1", F_SB14);
    text(x, 290, "3. Pick your home Wi-Fi", F_XB18);
    text(x, 316, "and type its password.", F_SB14);
    text(x, 386, "Setup waits 10 minutes. To start again,", F_SB14);
    text(x, 408, "hold the green button for 3 seconds.", F_SB14);
  } while (display.nextPage());
}

void displaySleep() { display.hibernate(); }
