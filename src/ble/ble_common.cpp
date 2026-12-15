#include "ble_common.h"
#include "bluetooth_attacks.h"
#include <BLEDevice.h>
#include "esp_bt.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat BLE common helpers - moved verbatim from bluetooth_attacks.cpp
// (Stage 3, Part C). The two `static` keywords were dropped for cross-TU use.
// ═══════════════════════════════════════════════════════════════════════════

// ── Classic BT memory release ───────────────────────────────────────────
// ESP32 Bluedroid reserves ~28KB for Classic BT by default.
// HaleHound only uses BLE — release that memory once, permanently.
// Must be called BEFORE BLEDevice::init() triggers esp_bt_controller_init().
bool g_classicBtReleased = false;
void releaseClassicBtMemory() {
    if (!g_classicBtReleased) {
        esp_err_t err = esp_bt_controller_mem_release(ESP_BT_MODE_CLASSIC_BT);
        if (err == ESP_OK) {
            g_classicBtReleased = true;
            Serial.printf("[BLE] Classic BT memory released OK, heap: %u\n", ESP.getFreeHeap());
        } else {
            Serial.printf("[BLE] mem_release FAILED: 0x%x, heap: %u\n", err, ESP.getFreeHeap());
            // Don't set flag — try again next time
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// BLE UTILITIES
// ═══════════════════════════════════════════════════════════════════════════

void bleInit() {
    releaseClassicBtMemory();
    BLEDevice::init("HaleHound");
}

void bleCleanup() {
    BLEDevice::deinit(false);  // false = library bug: deinit(true) never resets initialized flag
}
