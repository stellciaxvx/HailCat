#include "wifi_common.h"

// ===========================================================================
// HailCat wifi shared preamble - split out of wifi_attacks.cpp (Stage 4).
// Definitions are verbatim; `static` was dropped only on the symbols that
// other modules now link against.
// ===========================================================================

void wifiPromiscuousInit() {
    wifiCleanup();
    nvs_flash_init();
    esp_err_t err;
    for (int attempt = 0; attempt < 3; attempt++) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            #if CYD_DEBUG
            Serial.printf("[WIFI] promiscuousInit: init failed (0x%x), retry %d\n", err, attempt);
            #endif
            esp_wifi_deinit();
            delay(100);
            continue;
        }
        esp_wifi_set_storage(WIFI_STORAGE_RAM);
        err = esp_wifi_set_mode(WIFI_MODE_NULL);
        if (err != ESP_OK) { esp_wifi_deinit(); delay(100); continue; }
        err = esp_wifi_start();
        if (err != ESP_OK) { esp_wifi_stop(); esp_wifi_deinit(); delay(100); continue; }
        break;
    }
    #if CYD_DEBUG
    if (err != ESP_OK) Serial.println("[WIFI] promiscuousInit: FAILED after 3 attempts");
    #endif
}

void wifiAPInit() {
    wifiCleanup();
    esp_err_t err;
    for (int attempt = 0; attempt < 3; attempt++) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            #if CYD_DEBUG
            Serial.printf("[WIFI] APInit: init failed (0x%x), retry %d\n", err, attempt);
            #endif
            esp_wifi_deinit();
            delay(100);
            continue;
        }
        esp_wifi_set_storage(WIFI_STORAGE_RAM);
        err = esp_wifi_set_mode(WIFI_MODE_AP);
        if (err != ESP_OK) { esp_wifi_deinit(); delay(100); continue; }
        err = esp_wifi_start();
        if (err != ESP_OK) { esp_wifi_stop(); esp_wifi_deinit(); delay(100); continue; }
        esp_wifi_set_promiscuous(true);
        break;
    }
    #if CYD_DEBUG
    if (err != ESP_OK) Serial.println("[WIFI] APInit: FAILED after 3 attempts");
    #endif
}

void wifiCleanup() {
    // Full radio teardown — call BEFORE any WiFi module init
    // Handles any prior state: promiscuous, STA, AP, APSTA, raw ESP-IDF, AND BLE

    // 1. Kill promiscuous mode if it was on
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(NULL);

    // 2. Arduino-level shutdown (sets internal flags so Arduino doesn't fight ESP-IDF)
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(50);

    // 3. Release BT controller if a BLE module left it initialized
    //    BLEDevice::deinit(false) only disables the controller, doesn't deinit it
    //    Controller holds ~60KB + radio resources that WiFi needs
    //    Returns ESP_ERR_INVALID_STATE if already deinited — harmless
    esp_bt_controller_disable();
    esp_bt_controller_deinit();

    // 4. ESP-IDF level stop — do NOT call esp_wifi_deinit() here.
    //    Deinit desyncs Arduino's lowLevelInitDone flag — next WiFi.mode(WIFI_STA)
    //    skips esp_wifi_init() because it thinks the driver is still up, but it's gone.
    //    Raw ESP-IDF modules (PM, Beacon, Deauther) do their own deinit+init in retry loops.
    esp_wifi_stop();
    delay(100);

    #if CYD_DEBUG
    Serial.println("[WIFI] Full radio teardown complete");
    #endif
}
