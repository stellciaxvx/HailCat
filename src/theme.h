#ifndef THEME_H
#define THEME_H

#include <Arduino.h>

// ═══════════════════════════════════════════════════════════════════════════
// HailCat Theme — every colour token lives here
// Theme colors are extern — runtime-adjustable for colorblind modes
// ═══════════════════════════════════════════════════════════════════════════

// Theme colors — changed by applyColorMode() at runtime
extern uint16_t HALEHOUND_MAGENTA;   // Primary (selected items)
extern uint16_t HALEHOUND_HOTPINK;   // Accents
extern uint16_t HALEHOUND_BRIGHT;    // Highlights
extern uint16_t HALEHOUND_VIOLET;    // Accent color
extern uint16_t HALEHOUND_CYAN;      // Text color
extern uint16_t HALEHOUND_GREEN;     // Secondary accent

// Fixed colors — never change with color mode
const uint16_t HALEHOUND_DARK = 0x08A4;       // Night blue panels
const uint16_t HALEHOUND_BLACK = 0x0000;      // Pure black
const uint16_t HALEHOUND_GUNMETAL = 0x9537;   // Slate — dim text
const uint16_t HALEHOUND_PANEL = 0x18E3;      // Dark fills / icon bars

// Status colours
const uint16_t HALEHOUND_RED = 0xF800;
const uint16_t HALEHOUND_RED_DARK = 0x5000;
const uint16_t HALEHOUND_GREEN_OK = 0x07E0;
const uint16_t HALEHOUND_WHITE = 0xFFFF;
const uint16_t HALEHOUND_YELLOW = 0xFFE0;
const uint16_t HALEHOUND_CYAN_BRIGHT = 0x07FF;
const uint16_t HALEHOUND_ORANGE = 0xFD20;

// Skull watermark tints
const uint16_t HALEHOUND_WATERMARK = 0x2945;
const uint16_t HALEHOUND_WATERMARK_DIM = 0x0041;
const uint16_t HALEHOUND_WATERMARK_WARM = 0xA800;
const uint16_t HALEHOUND_WATERMARK_DEEP = 0x1841;

// ═══════════════════════════════════════════════════════════════════════════
// LEGACY COLOR MAPPINGS (for compatibility with original code)
// Macros so they follow theme color changes at runtime
// ═══════════════════════════════════════════════════════════════════════════

#define SHREDDY_TEAL    HALEHOUND_MAGENTA
#define SHREDDY_PINK    HALEHOUND_MAGENTA
#define SHREDDY_BLACK   HALEHOUND_BLACK
#define SHREDDY_BLUE    HALEHOUND_MAGENTA
#define SHREDDY_PURPLE  HALEHOUND_VIOLET
#define SHREDDY_GREEN   HALEHOUND_GREEN
#define SHREDDY_GUNMETAL HALEHOUND_GUNMETAL

// Standard colors
#define ORANGE          HALEHOUND_MAGENTA
const uint16_t GRAY = 0x8410;
#define BLUE            HALEHOUND_MAGENTA
const uint16_t RED = 0xF800;
#define GREEN           HALEHOUND_GREEN
const uint16_t BLACK = 0x0000;
const uint16_t WHITE = 0xFFFF;
const uint16_t LIGHT_GRAY = 0xC618;
const uint16_t DARK_GRAY = HALEHOUND_PANEL;

// TFT color defines
#define TFT_DARKBLUE  0x3166
#define TFT_LIGHTBLUE HALEHOUND_MAGENTA
#define TFTWHITE     0xFFFF
#define TFT_GRAY      0x8410
#define SELECTED_ICON_COLOR HALEHOUND_MAGENTA

// Apply color mode palette (0=Default Ice, 1=Colorblind, 2=High Contrast)
void applyColorMode(uint8_t mode);

#endif // THEME_H
