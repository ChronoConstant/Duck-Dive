// A GxEPD2 stand-in that draws into a memory frame instead of a panel.
#pragma once
#include <Adafruit_GFX.h>
#define GxEPD_BLACK 0x0000
#define GxEPD_WHITE 0xFFFF
#define GxEPD_RED 0xF800
#define GxEPD_YELLOW 0xFFE0
#define GxEPD_BLUE 0x001F
#define GxEPD_GREEN 0x07E0
extern uint16_t g_frame[480][800];
struct FakePanel {
  static const int WIDTH = 800, HEIGHT = 480;
  FakePanel(int, int, int, int) {}
  template <class A, class B> void selectSPI(A&, B) {}
};
template <class D, int ROWS>
class FakeDisplay : public Adafruit_GFX {
 public:
  D epd2;
  FakeDisplay(D d) : Adafruit_GFX(800, 480), epd2(d) {}
  void drawPixel(int16_t x, int16_t y, uint16_t c) override { if (x >= 0 && y >= 0 && x < 800 && y < 480) g_frame[y][x] = c; }
  void init(int) {}
  void setFullWindow() {}
  void firstPage() {}
  bool nextPage() { return false; }
  void hibernate() {}
  void fillScreen(uint16_t c) override { for (auto& r : g_frame) for (auto& p : r) p = c; }
};
