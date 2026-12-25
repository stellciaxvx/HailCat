#ifndef SHARED_H
#define SHARED_H

// ═══════════════════════════════════════════════════════════════════════════
// HailCat Shared Definitions
// Color palette and shared state variables
// Created: 2026-02-06
// ═══════════════════════════════════════════════════════════════════════════

#include "cyd_config.h"
#include "theme.h"

// ═══════════════════════════════════════════════════════════════════════════
// MENU STATE VARIABLES
// ═══════════════════════════════════════════════════════════════════════════

extern bool in_sub_menu;
extern bool feature_active;
extern bool submenu_initialized;
extern bool is_main_menu;
extern bool feature_exit_requested;

// ═══════════════════════════════════════════════════════════════════════════
// CYD-SPECIFIC STATE
// ═══════════════════════════════════════════════════════════════════════════

extern bool gps_enabled;
extern bool gps_has_fix;

// CC1101 PA MODULE STATE
extern bool cc1101_pa_module;       // E07-433M20S PA module active (persisted in EEPROM)

// JAMMING ATTACKS MASTER SWITCH
extern bool jamming_enabled;        // Jamming Attack submenu enabled (persisted in EEPROM)

// WEB FILE SERVER PASSWORD
extern char web_password[33];       // AP WPA2 passphrase / web password (persisted in EEPROM)

// BATTERY SENSE STATE
extern uint16_t batteryDividerX10;  // Battery divider ratio × 10 (20 = 2.0:1)

// ═══════════════════════════════════════════════════════════════════════════
// FUNCTION DECLARATIONS
// ═══════════════════════════════════════════════════════════════════════════

void displaySubmenu();

// ═══════════════════════════════════════════════════════════════════════════
// SCREEN DIMENSIONS (from cyd_config.h)
// ═══════════════════════════════════════════════════════════════════════════

#define SCREEN_WIDTH  CYD_SCREEN_WIDTH
#define SCREEN_HEIGHT CYD_SCREEN_HEIGHT

// ═══════════════════════════════════════════════════════════════════════════
// STATUS BAR HEIGHT (for GPS indicator, battery, etc.)
// ═══════════════════════════════════════════════════════════════════════════

#define STATUS_BAR_HEIGHT 0

#endif // SHARED_H
