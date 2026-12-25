#ifndef SETTINGS_SCREENS_H
#define SETTINGS_SCREENS_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "ui_state.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat settings screens - declarations for settings_screens.cpp
// Moved verbatim from main.ino (Stage 2).
// applyNewRotation lost its `static` so the touch router and this module
// resolve the same symbol.
// ═══════════════════════════════════════════════════════════════════════════

// ── Interactive settings screens ──
void displayBrightnessControl();
void displayTimeoutControl();
void displayColorSwap();
void displayInvertScreen();
void colorModeScreen();
void displayRotationScreen();
void displayBatteryDivider();
void displayJammingEnable();
void displayWebPassword();

// ── Per-screen input loops ──
void brightnessControlLoop();
void screenTimeoutControlLoop();
void colorSwapLoop();
void invertDisplayLoop();
void colorModeLoop();
void rotationControlLoop();
void batteryDividerLoop();
void jammingEnableLoop();
void webPasswordLoop();

// ── Helpers ──
int getTimeoutOptionIndex();
void applyNewRotation(uint8_t newRot);

#endif // SETTINGS_SCREENS_H