// ═══════════════════════════════════════════════════════════════════════════
// HailCat Theme — colour storage and runtime palette switching
// ═══════════════════════════════════════════════════════════════════════════

#include "theme.h"
#include "cyd_config.h"

// ═══════════════════════════════════════════════════════════════════════════
// THEME COLOR DEFINITIONS — default palette (ice / snow, hint of blood)
// These are the actual storage for the extern declarations in theme.h
// ═══════════════════════════════════════════════════════════════════════════

uint16_t HALEHOUND_MAGENTA = 0x96BF;  // Ice cyan — primary (selected items)
uint16_t HALEHOUND_HOTPINK = 0xA0A4;  // Blood red — accents
uint16_t HALEHOUND_BRIGHT  = 0xF7DF;  // Snow white — highlights
uint16_t HALEHOUND_VIOLET  = 0x5C17;  // Deep frost blue — accent
uint16_t HALEHOUND_CYAN    = 0xE79F;  // Pale ice — text
uint16_t HALEHOUND_GREEN   = 0x7F1A;  // Frost teal — secondary accent

// ═══════════════════════════════════════════════════════════════════════════
// COLOR MODE — 3 palette presets for colorblind accessibility
// ═══════════════════════════════════════════════════════════════════════════

void applyColorMode(uint8_t mode) {
    switch (mode) {
        case 1: // Deuteranopia — blue + yellow (red-green colorblind safe)
            HALEHOUND_MAGENTA = 0x067F;  // Bright Blue — primary selection
            HALEHOUND_HOTPINK = 0xFFE0;  // Yellow — accents
            HALEHOUND_BRIGHT  = 0xFFE0;  // Yellow — highlights
            HALEHOUND_VIOLET  = 0x067F;  // Bright Blue — accent
            HALEHOUND_CYAN    = 0xFFE0;  // Yellow — text
            HALEHOUND_GREEN   = 0x067F;  // Bright Blue — secondary
            break;
        case 2: // High Contrast — white + cyan (maximum visibility)
            HALEHOUND_MAGENTA = 0x07FF;  // Bright Cyan — primary selection
            HALEHOUND_HOTPINK = 0xFFFF;  // White — accents
            HALEHOUND_BRIGHT  = 0xFFFF;  // White — highlights
            HALEHOUND_VIOLET  = 0x07FF;  // Bright Cyan — accent
            HALEHOUND_CYAN    = 0xFFFF;  // White — text
            HALEHOUND_GREEN   = 0x07E0;  // True Green — secondary
            break;
        default: // Mode 0 — Default (ice / snow, hint of blood)
            HALEHOUND_MAGENTA = 0x96BF;  // Ice cyan
            HALEHOUND_HOTPINK = 0xA0A4;  // Blood red
            HALEHOUND_BRIGHT  = 0xF7DF;  // Snow white
            HALEHOUND_VIOLET  = 0x5C17;  // Deep frost blue
            HALEHOUND_CYAN    = 0xE79F;  // Pale ice
            HALEHOUND_GREEN   = 0x7F1A;  // Frost teal
            break;
    }

    #if CYD_DEBUG
    Serial.printf("[UTILS] Color mode applied: %d\n", mode);
    #endif
}
