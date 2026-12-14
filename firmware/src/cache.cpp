// Keeps the last good forecast in flash so page turns don't need Wi-Fi.
// Uses LittleFS on the data partition (NVS is too small for ~8 KB blobs).
#include <LittleFS.h>
#include "model.h"

static const char* PATH = "/forecast.bin";
static const uint32_t VERSION = sizeof(Bundle);  // a layout change invalidates old data

static bool mount() {
  static bool mounted = false;
  if (!mounted) mounted = LittleFS.begin(true);  // formats on first use
  return mounted;
}

void saveBundle(const Bundle& b) {
  if (!mount()) return;
  File f = LittleFS.open(PATH, "w");
  if (!f) return;
  f.write((const uint8_t*)&VERSION, sizeof(VERSION));
  f.write((const uint8_t*)&b, sizeof(Bundle));
  f.close();
}

bool loadBundle(Bundle& b) {
  if (!mount()) return false;
  File f = LittleFS.open(PATH, "r");
  if (!f) return false;
  uint32_t v = 0;
  bool ok = f.read((uint8_t*)&v, sizeof(v)) == sizeof(v) && v == VERSION &&
            f.read((uint8_t*)&b, sizeof(Bundle)) == sizeof(Bundle);
  f.close();
  return ok && b.ok;
}
