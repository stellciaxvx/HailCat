#ifndef SKULL_BG_H
#define SKULL_BG_H

#include <pgmspace.h>
#include "cyd_config.h"

#ifndef CYD_35
// ═══ 2.8" Watermark - 240x320 monochrome ═══
#define SKULL_BG_WIDTH 240
#define SKULL_BG_HEIGHT 320

#ifdef CYD_E32R28T
// ═══ E32R28T: Flaming Skull Pile — Jesse's custom art (converted 2026-03-07) ═══
extern const unsigned char skull_bg_bitmap[];
#else
// ═══ Standard CYD: Skull Splatter — Jesse's custom art (converted 2026-03-08) ═══
extern const unsigned char skull_bg_bitmap[];
#endif // CYD_E32R28T

#else
// ═══ 3.5" CYD: Wolf Skull Watermark - 320x480 monochrome (exclusive) ═══
#define SKULL_BG_WIDTH 320
#define SKULL_BG_HEIGHT 480

extern const unsigned char skull_bg_bitmap[];
#endif // CYD_35 / CYD_28

#endif // SKULL_BG_H
