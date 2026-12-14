// Host-side check of the firmware renderer: draws every page from sample data to PPM files.
// Build + run: tools/host_render/run.sh
#include <cstdio>
#include "render.h"
uint16_t g_frame[480][800];
Settings settings;
void fillBundle(Bundle& b, struct tm& now);

static void rgb(uint16_t c, uint8_t* p) {
  switch (c) {   // roughly how the pigments look (same values as tools/preview_pages.py)
    case 0x0000: p[0] = 28; p[1] = 28; p[2] = 32; break;
    case 0xF800: p[0] = 196; p[1] = 40; p[2] = 36; break;
    case 0xFFE0: p[0] = 236; p[1] = 200; p[2] = 40; break;
    case 0x001F: p[0] = 30; p[1] = 84; p[2] = 186; break;
    case 0x07E0: p[0] = 36; p[1] = 116; p[2] = 64; break;
    case 0xFFFF: p[0] = 243; p[1] = 242; p[2] = 236; break;
    default: p[0] = 255; p[1] = 0; p[2] = 255;   // anything else is a bug: magenta
  }
}

int main(int argc, char** argv) {
  setenv("TZ", "PST8PDT,M3.2.0,M11.1.0", 1);
  tzset();
  static Bundle b;
  struct tm now;
  fillBundle(b, now);
  const char* out = argc > 1 ? argv[1] : ".";
  const char* pair = argc > 2 ? argv[2] : "";
  for (int page = 0; page <= b.numSpots; page++) {
    renderPage(b, page, now, argc > 3 ? atof(argv[3]) : 4.0f, String(pair));
    char path[256];
    snprintf(path, sizeof(path), "%s/page%d.ppm", out, page);
    FILE* f = fopen(path, "wb");
    fprintf(f, "P6 800 480 255\n");
    for (auto& row : g_frame) for (uint16_t c : row) { uint8_t p[3]; rgb(c, p); fwrite(p, 1, 3, f); }
    fclose(f);
  }
  return 0;
}
