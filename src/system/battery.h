#ifndef BATTERY_H
#define BATTERY_H

#include <Arduino.h>
#include "cyd_config.h"

#if CYD_HAS_BATTERY
// Read battery voltage (mV) and state of charge (0-100).
// Returns false if the reading is implausible (sensor not present / floating).
bool batteryRead(uint16_t &millivolts, uint8_t &percent);

// Draw the battery indicator into the status bar at (x, y): "4.1V/93%",
// or "bat: ?" when the reading is implausible.
void drawBatteryIndicator(int x, int y);
#else
static inline bool batteryRead(uint16_t &, uint8_t &) { return false; }
static inline void drawBatteryIndicator(int, int) {}
#endif

#endif // BATTERY_H
