#ifndef SKULL_BG_H
#define SKULL_BG_H

#include <pgmspace.h>
#include "cyd_config.h"

// ── Background watermark ────────────────────────────────────────────────────
// One piece of art, used on every board. 1 bit per pixel, MSB first, row major,
// no row padding (240 and 320 are both whole numbers of bytes).
//
//   2.8" panels (standard CYD + E32R28T): 240 x 320 ->  9,600 bytes
//   3.5" panel  (CYD_35):                 320 x 480 -> 19,200 bytes
//
// The 3.5" bitmap is the same art scaled uniformly by 4/3 to fit the 320px
// width and centred vertically, so the composition is unchanged.
//
// Drawn by tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT,
// colour) — the colour is passed at the call site, so the same bitmap renders at
// different brightness per screen (see the draw sites).

#ifndef CYD_35
// ═══ 2.8" Watermark - 240x320 monochrome ═══
#define SKULL_BG_WIDTH 240
#define SKULL_BG_HEIGHT 320
#else
// ═══ 3.5" Watermark - 320x480 monochrome ═══
#define SKULL_BG_WIDTH 320
#define SKULL_BG_HEIGHT 480
#endif // CYD_35

extern const unsigned char skull_bg_bitmap[];

#endif // SKULL_BG_H
