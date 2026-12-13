#pragma once
#include <Arduino.h>

// Runs the setup hotspot + captive page until Wi-Fi is saved (returns true)
// or PORTAL_TIMEOUT_MS passes (returns false).
bool runSetupPortal(const String& apName);
