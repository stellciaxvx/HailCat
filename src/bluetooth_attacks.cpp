// ═══════════════════════════════════════════════════════════════════════════
// HaleHound-CYD Bluetooth Attack Modules Implementation
// BLE Spoofer - Apple Device Popup Spam
// Created: 2026-02-06
// ═══════════════════════════════════════════════════════════════════════════

#include "bluetooth_attacks.h"
#include "ble/ble_common.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include "nrf24_config.h"
#include <BLEDevice.h>
#include <BLEAdvertising.h>
#include <SPI.h>
#include "esp_gap_ble_api.h"
#include "esp_bt_main.h"
#include "esp_bt.h"
#include "esp_wifi.h"
#include <WiFi.h>
#include "skull_bg.h"
#include "ble_database.h"
#include <SD.h>
#include "spi_manager.h"
#include "wp_loot_viewer.h"
