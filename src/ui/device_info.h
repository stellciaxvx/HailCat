#ifndef DEVICE_INFO_H
#define DEVICE_INFO_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "ui_state.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat device info screens - declarations for device_info.cpp
// Moved verbatim from main.ino (Stage 2).
// ═══════════════════════════════════════════════════════════════════════════

void displayDeviceInfo();
void displayCC1101ModuleScreen();
void cc1101ModuleLoop();
void handleAboutPage();

#endif // DEVICE_INFO_H