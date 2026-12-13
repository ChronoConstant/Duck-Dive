#pragma once
#include <Arduino.h>

// Registers with the backend if needed, then pulls this device's settings.
// Fills pairCode while the device is not yet linked to an owner. Returns false
// if the backend could not be reached (the device then keeps its saved settings).
bool syncWithBackend(String& pairCode);
