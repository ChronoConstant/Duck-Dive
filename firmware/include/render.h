#pragma once
#include "model.h"

void displayInit();
// page 0 = overview, 1..numSpots = that spot's detail page
void renderPage(const Bundle& b, int page, const struct tm& now, float batteryV, const String& pairCode);
void renderMessage(const char* title, const char* line);
void renderSetup(const String& apName);   // QR code to join the setup hotspot
void displaySleep();
