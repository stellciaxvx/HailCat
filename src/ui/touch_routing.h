#ifndef TOUCH_ROUTING_H
#define TOUCH_ROUTING_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "ui_state.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat submenu touch routing - declarations for touch_routing.cpp
// Moved verbatim from main.ino (Stage 2).
// ═══════════════════════════════════════════════════════════════════════════

// ── Submenu touch handlers (defined in touch_routing.cpp) ──
void handleWiFiSubmenuTouch();
void handleBluetoothSubmenuTouch();
void handleAirTagHubTouch();
void handleNRFSubmenuTouch();
void handleSubGHzSubmenuTouch();
void showSigintPlaceholder(const char* title);
void handleRFIDSubmenuTouch();
void handleJammingSubmenuTouch();
void handleJammingAttackTouch();
void handleJammingDetectTouch();
void handleSIGINTSubmenuTouch();
void handleToolsSubmenuTouch();
void handleSettingsSubmenuTouch();
void handleCounterSurveillanceTouch();

// ── Declared here because they stay in main.ino but are called from the UI layer ──
void pinSetupLoop();

#endif // TOUCH_ROUTING_H