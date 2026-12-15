#ifndef WIFI_COMMON_H
#define WIFI_COMMON_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "wifi_attacks.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include "skull_bg.h"
#include "nuke_icon.h"
#include "wardriving.h"
#include "gps_module.h"
#include "spi_manager.h"
#include "portal_pages.h"
#include <SD.h>
#include <Preferences.h>
#include <arduinoFFT.h>
#include "esp_bt.h"

// ===========================================================================
// HailCat wifi shared preamble - declarations (Stage 4 split).
// ===========================================================================

// ── Shared state and helpers (definitions in wifi_common.cpp) ──
void wifiPromiscuousInit();
void wifiAPInit();
void wifiCleanup();

#endif // WIFI_COMMON_H
