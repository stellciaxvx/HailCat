#ifndef NOSIFER_FONT_H
#define NOSIFER_FONT_H

// ═══════════════════════════════════════════════════════════════════════════
// Nosifer Font — Dripping Horror Display Font
// Converted from Nosifer-Regular.ttf using Adafruit fontconvert
// I use this for all my glitch titles — way better than FreeSerif
// 18pt for big titles, 12pt for subtitles/status text
// ═══════════════════════════════════════════════════════════════════════════

#include <TFT_eSPI.h>

// ── 18pt Nosifer (titles) ────────────────────────────────────────────────

extern const uint8_t Nosifer_Regular18pt7bBitmaps[];

extern const GFXglyph Nosifer_Regular18pt7bGlyphs[];

extern const GFXfont Nosifer_Regular18pt7b;

// Approx. 9956 bytes

// ── 12pt Nosifer (subtitles/status) ──────────────────────────────────────

extern const uint8_t Nosifer_Regular12pt7bBitmaps[];

extern const GFXglyph Nosifer_Regular12pt7bGlyphs[];

extern const GFXfont Nosifer_Regular12pt7b;

// Approx. 4741 bytes

// ── 10pt Nosifer (module screen titles) ──────────────────────────────────

extern const uint8_t Nosifer_Regular10pt7bBitmaps[];

extern const GFXglyph Nosifer_Regular10pt7bGlyphs[];

extern const GFXfont Nosifer_Regular10pt7b;

// Approx. 3402 bytes


#endif // NOSIFER_FONT_H
