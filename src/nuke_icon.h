#ifndef NUKE_ICON_H
#define NUKE_ICON_H

// =============================================================================
// Mushroom Cloud Icon — Nuclear Explosion Silhouette
// I use this as a watermark in NUKE mode (beacon spammer)
// Big 200x200 fills the screen, drawn in dark red behind the blood rain
// =============================================================================

#include <Arduino.h>

#define NUKE_CLOUD_WIDTH     64
#define NUKE_CLOUD_HEIGHT    64
#define NUKE_CLOUD_LG_WIDTH  128
#define NUKE_CLOUD_LG_HEIGHT 128
#define NUKE_CLOUD_XL_WIDTH  200
#define NUKE_CLOUD_XL_HEIGHT 200

extern const unsigned char bitmap_nuke_cloud_xl[];

extern const unsigned char bitmap_nuke_cloud[];

extern const unsigned char bitmap_nuke_cloud_lg[];

#endif // NUKE_ICON_H
