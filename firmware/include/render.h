#pragma once
#include "model.h"

void displayInit();
void renderForecast(const Bundle& b, const struct tm& now, float batteryV);
void renderMessage(const char* title, const char* line);
void displaySleep();
