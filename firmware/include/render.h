#pragma once
#include "model.h"

void displayInit();
void renderForecast(const Bundle& b, const struct tm& now, float batteryV, const String& pairCode);
void renderMessage(const char* title, const char* line);
void renderSetup(const String& apName);   // QR code to join the setup hotspot
void displaySleep();
