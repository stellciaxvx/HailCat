#ifndef BLE_COMMON_H
#define BLE_COMMON_H

#include <Arduino.h>

// ═══════════════════════════════════════════════════════════════════════════
// HailCat BLE common helpers - shared by the src/ble/ module tree.
//
// g_classicBtReleased and releaseClassicBtMemory() were file-scope statics in
// bluetooth_attacks.cpp. `static` gives internal linkage, which would break
// every module now that each lives in its own translation unit, so both lost
// the keyword (the same change Stage 2 made to applyNewRotation).
// ═══════════════════════════════════════════════════════════════════════════

extern bool g_classicBtReleased;
void releaseClassicBtMemory();

#endif // BLE_COMMON_H
