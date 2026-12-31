#include "touch_routing.h"
#include "menu.h"
#include "settings_screens.h"
#include "device_info.h"
#include "utils.h"
#include "touch_buttons.h"
#include "spi_manager.h"
#include "subconfig.h"
#include "nrf24_config.h"

// Attack modules
#include "wifi_attacks.h"
#include "bluetooth_attacks.h"
#include "subghz_attacks.h"
#include "nrf24_attacks.h"
#include "gps_module.h"
#include "serial_monitor.h"
#include "firmware_update.h"
#include "wardriving_screen.h"
#include "eapol_capture.h"
#include "karma_attack.h"
#include "saved_captures.h"
#include "radio_test.h"
#include "iot_recon.h"
#include "loot_manager.h"
#include "rfid_attacks.h"
#include "jam_detect.h"
#include "file_server.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat submenu touch routing - moved verbatim from main.ino (Stage 2)
// ═══════════════════════════════════════════════════════════════════════════

// ═══════════════════════════════════════════════════════════════════════════
// SUBMENU BACK ROW — fixed virtual row, outside the item arrays
//
// Returns true when the Back zone was tapped; the caller decides where Back goes.
// The two page arrows are handled here: they page in place and never wrap, and a
// tap on a greyed-out arrow does nothing. Item rows cannot collide with the Back
// row — the last one ends SUBMENU_TOUCH_H above SUBMENU_BACK_Y.
// ═══════════════════════════════════════════════════════════════════════════

static bool submenuBackRowTap() {
    if (isTouchInArea(10, SUBMENU_BACK_Y, SUBMENU_BACK_TOUCH_W, SUBMENU_TOUCH_H)) {
        return true;
    }

    if (isTouchInArea(SUBMENU_ARROW_PREV_X, SUBMENU_BACK_Y, SUBMENU_ARROW_W, SUBMENU_TOUCH_H)) {
        if (submenu_page > 0) {
            submenu_page--;
            submenu_initialized = false;
            displaySubmenu();
        }
        return false;
    }

    if (isTouchInArea(SUBMENU_ARROW_NEXT_X, SUBMENU_BACK_Y, SUBMENU_ARROW_W, SUBMENU_TOUCH_H)) {
        if (submenu_page < submenuLastPage()) {
            submenu_page++;
            submenu_initialized = false;
            displaySubmenu();
        }
        return false;
    }

    return false;
}

// ═══════════════════════════════════════════════════════════════════════════
// WIFI SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleWiFiSubmenuTouch() {
    touchButtonsUpdate();

    // Back button
    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // Packet Monitor
                    PacketMonitor::setup();
                    while (!feature_exit_requested) {
                        PacketMonitor::loop();
                        if (PacketMonitor::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    PacketMonitor::cleanup();
                    break;
                case 1: // Beacon Spammer
                    BeaconSpammer::setup();
                    while (!feature_exit_requested) {
                        BeaconSpammer::loop();
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    BeaconSpammer::cleanup();
                    break;
                case 2: // Deauther
                    Deauther::setup();
                    while (!feature_exit_requested) {
                        Deauther::loop();
                        touchButtonsUpdate();
                        if (Deauther::isExitRequested()) feature_exit_requested = true;
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    Deauther::cleanup();
                    break;
                case 3: // Probe Sniffer (with Evil Twin spawn)
                    DeauthDetect::setup();
                    while (!feature_exit_requested) {
                        DeauthDetect::loop();
                        touchButtonsUpdate();
                        if (DeauthDetect::isExitRequested()) feature_exit_requested = true;
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    // Check if user wants to spawn Evil Twin
                    if (DeauthDetect::isEvilTwinRequested()) {
                        char ssid[33];
                        strncpy(ssid, DeauthDetect::getSelectedSSID(), 32);
                        ssid[32] = '\0';
                        DeauthDetect::clearEvilTwinRequest();
                        DeauthDetect::cleanup();
                        // Set SSID and launch Captive Portal
                        CaptivePortal::setSSID(ssid);
                        CaptivePortal::setup();
                        feature_exit_requested = false;
                        while (!feature_exit_requested) {
                            CaptivePortal::loop();
                            touchButtonsUpdate();
                            if (CaptivePortal::isExitRequested()) feature_exit_requested = true;
                            if (isBackButtonTapped()) feature_exit_requested = true;
                        }
                        CaptivePortal::cleanup();
                    } else {
                        DeauthDetect::cleanup();
                    }
                    break;
                case 4: // WiFi Scanner v2.0 (with Tap-to-Attack)
                    WifiScan::setup();
                    while (!feature_exit_requested) {
                        WifiScan::loop();
                        if (WifiScan::isExitRequested()) feature_exit_requested = true;
                    }
                    // Check for attack handoff
                    if (WifiScan::isDeauthRequested()) {
                        // Pre-select target in Deauther from WifiScan
                        char bssid[18];
                        strncpy(bssid, WifiScan::getSelectedBSSID(), 17);
                        bssid[17] = '\0';
                        char ssid[33];
                        strncpy(ssid, WifiScan::getSelectedSSID(), 32);
                        ssid[32] = '\0';
                        int channel = WifiScan::getSelectedChannel();
                        WifiScan::clearAttackRequest();
                        WifiScan::cleanup();
                        Deauther::setTarget(bssid, ssid, channel);
                        Deauther::setup();
                        feature_exit_requested = false;
                        while (!feature_exit_requested) {
                            Deauther::loop();
                            touchButtonsUpdate();
                            if (Deauther::isExitRequested()) feature_exit_requested = true;
                            if (isBackButtonTapped()) feature_exit_requested = true;
                        }
                        Deauther::cleanup();
                    } else if (WifiScan::isCloneRequested()) {
                        char ssid[33];
                        strncpy(ssid, WifiScan::getSelectedSSID(), 32);
                        ssid[32] = '\0';
                        WifiScan::clearAttackRequest();
                        WifiScan::cleanup();
                        CaptivePortal::setSSID(ssid);
                        CaptivePortal::setup();
                        feature_exit_requested = false;
                        while (!feature_exit_requested) {
                            CaptivePortal::loop();
                            touchButtonsUpdate();
                            if (CaptivePortal::isExitRequested()) feature_exit_requested = true;
                            if (isBackButtonTapped()) feature_exit_requested = true;
                        }
                        CaptivePortal::cleanup();
                    } else {
                        WifiScan::cleanup();
                    }
                    break;
                case 5: // Captive Portal (GARMR Evil Twin)
                    CaptivePortal::setup();
                    while (!feature_exit_requested) {
                        CaptivePortal::loop();
                        touchButtonsUpdate();
                        if (CaptivePortal::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(50); if (IS_BOOT_PRESSED()) feature_exit_requested = true; }
                    }
                    CaptivePortal::cleanup();
                    break;
                case 6: // Station Scanner (with Deauth handoff)
                    StationScan::setup();
                    while (!feature_exit_requested) {
                        StationScan::loop();
                        if (StationScan::isExitRequested()) feature_exit_requested = true;
                    }
                    // Check for deauth handoff
                    if (StationScan::isDeauthRequested()) {
                        // Get selected station MACs and launch deauther
                        // Note: Station Scanner provides raw MACs, Deauther needs broadcast deauth
                        int selCount = StationScan::getSelectedCount();
                        StationScan::clearDeauthRequest();
                        StationScan::cleanup();
                        // For now, launch Deauther in scan mode - user picks network
                        // Future: Add client-targeted deauth to Deauther
                        Deauther::setup();
                        feature_exit_requested = false;
                        while (!feature_exit_requested) {
                            Deauther::loop();
                            touchButtonsUpdate();
                            if (Deauther::isExitRequested()) feature_exit_requested = true;
                            if (isBackButtonTapped()) feature_exit_requested = true;
                        }
                        Deauther::cleanup();
                    } else {
                        StationScan::cleanup();
                    }
                    break;
                case 7: // Auth Flood
                    AuthFlood::setup();
                    while (!feature_exit_requested) {
                        AuthFlood::loop();
                        if (AuthFlood::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    AuthFlood::cleanup();
                    break;
                case 8: // EAPOL Capture
                    EapolCapture::setup();
                    while (!feature_exit_requested) {
                        EapolCapture::loop();
                        if (EapolCapture::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                        // No external isBackButtonTapped() — EAPOL handles its own
                        // back navigation internally (CAPTURE→SCAN→EXIT)
                    }
                    EapolCapture::cleanup();
                    break;
                case 9: // Karma Attack
                    KarmaAttack::setup();
                    while (!feature_exit_requested) {
                        KarmaAttack::loop();
                        if (KarmaAttack::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    KarmaAttack::cleanup();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// BLUETOOTH SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleBluetoothSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // BLE Jammer
                    BleJammer::setup();
                    while (!feature_exit_requested) {
                        BleJammer::loop();
                        if (BleJammer::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    BleJammer::cleanup();
                    break;
                case 1: // BLE Spoofer
                    BleSpoofer::setup();
                    while (!feature_exit_requested) {
                        BleSpoofer::loop();
                        if (BleSpoofer::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    BleSpoofer::cleanup();
                    break;
                case 2: // BLE Beacon
                    BleBeacon::setup();
                    while (!feature_exit_requested) {
                        BleBeacon::loop();
                        if (BleBeacon::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    BleBeacon::cleanup();
                    break;
                case 3: // Sniffer
                    BleSniffer::setup();
                    while (!feature_exit_requested) {
                        BleSniffer::loop();
                        if (BleSniffer::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    BleSniffer::cleanup();
                    break;
                case 4: // BLE Scanner
                    BleScan::setup();
                    while (!feature_exit_requested) {
                        BleScan::loop();
                        if (BleScan::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    BleScan::cleanup();
                    break;
                case 5: // WhisperPair (CVE-2025-36911)
                    WhisperPair::setup();
                    while (!feature_exit_requested) {
                        WhisperPair::loop();
                        if (WhisperPair::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    WhisperPair::cleanup();
                    break;
                case 6: // AirTag Hub — sub-submenu
                    handleAirTagHubTouch();
                    break;
                case 7: // BLE Ducky
                    BleDucky::setup();
                    while (!feature_exit_requested) {
                        BleDucky::loop();
                        if (BleDucky::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    BleDucky::cleanup();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// AIRTAG HUB SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleAirTagHubTouch() {
    // Swap active submenu pointers to AirTag hub arrays (cast: flash arrays are const * const)
    active_submenu_items = (const char **)airtag_submenu_items_flash;
    active_submenu_size = airtag_NUM_SUBMENU_ITEMS;
    active_submenu_icons = (const unsigned char **)airtag_submenu_icons_flash;
    current_submenu_index = 0;
    submenu_page = 0;
    submenu_initialized = false;
    displaySubmenu();
    delay(200);

    bool in_airtag_hub = true;
    while (in_airtag_hub) {
        touchButtonsUpdate();

        // Icon bar back button — exit to Bluetooth menu
        if (isBackButtonTapped()) {
            break;
        }

        // Back row: the hub is a sub-submenu, so Back leaves for the Bluetooth
        // submenu (the caller's returnToSubmenu()), not the main menu
        if (submenuBackRowTap()) {
            in_airtag_hub = false;
            break;
        }

        for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
            int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

            if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
                current_submenu_index = i;
                last_interaction_time = millis();
                displaySubmenu();
                delay(200);

                feature_active = true;
                feature_exit_requested = false;
                waitForTouchRelease();

                switch (current_submenu_index) {
                    case 0: // Phantom Flood (FindMy BLE Flood)
                        PhantomFlood::setup();
                        while (!feature_exit_requested) {
                            PhantomFlood::loop();
                            if (PhantomFlood::isExitRequested()) feature_exit_requested = true;
                            touchButtonsUpdate();
                            if (isBackButtonTapped()) feature_exit_requested = true;
                            if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                        }
                        PhantomFlood::cleanup();
                        break;
                    case 1: // AirTag Replay (Sniff + Replay)
                        AirTagReplay::setup();
                        while (!feature_exit_requested) {
                            AirTagReplay::loop();
                            if (AirTagReplay::isExitRequested()) feature_exit_requested = true;
                            touchButtonsUpdate();
                            if (isBackButtonTapped()) feature_exit_requested = true;
                            if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                        }
                        AirTagReplay::cleanup();
                        break;
                }

                // After module exits, return to AirTag hub (NOT Bluetooth menu)
                feature_active = false;
                feature_exit_requested = false;
                active_submenu_items = (const char **)airtag_submenu_items_flash;
                active_submenu_size = airtag_NUM_SUBMENU_ITEMS;
                active_submenu_icons = (const unsigned char **)airtag_submenu_icons_flash;
                current_submenu_index = 0;
                submenu_page = 0;
                submenu_initialized = false;
                displaySubmenu();
                delay(200);
                break;  // break out of for loop, continue while loop
            }
        }
    }

    // Restore Bluetooth submenu pointers for caller's returnToSubmenu()
    active_submenu_items = bluetooth_submenu_items;
    active_submenu_size = bluetooth_NUM_SUBMENU_ITEMS;
    active_submenu_icons = bluetooth_submenu_icons;
    current_submenu_index = 0;
    submenu_page = 0;
    submenu_initialized = false;
}

// ═══════════════════════════════════════════════════════════════════════════
// NRF24 2.4GHz SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleNRFSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // Scanner
                    Scanner::scannerSetup();
                    while (!feature_exit_requested) {
                        Scanner::scannerLoop();
                        if (Scanner::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    Scanner::cleanup();
                    break;
                case 1: // Spectrum Analyzer
                    Analyzer::analyzerSetup();
                    while (!feature_exit_requested) {
                        Analyzer::analyzerLoop();
                        if (Analyzer::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    Analyzer::cleanup();
                    break;
                case 2: // NRF Sniffer
                    NrfSniffer::setup();
                    while (!feature_exit_requested) {
                        NrfSniffer::loop();
                        if (NrfSniffer::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    NrfSniffer::cleanup();
                    break;
                case 3: // MouseJack
                    MouseJack::setup();
                    while (!feature_exit_requested) {
                        MouseJack::loop();
                        if (MouseJack::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    MouseJack::cleanup();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SUBGHZ SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleSubGHzSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // Replay Attack
                    ReplayAttack::setup();
                    while (!feature_exit_requested) {
                        ReplayAttack::loop();
                        if (ReplayAttack::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    ReplayAttack::cleanup();
                    break;
                case 1: // Brute Force
                    SubBrute::setup();
                    while (!feature_exit_requested) {
                        SubBrute::loop();
                        if (SubBrute::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;  // BOOT button direct
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    SubBrute::cleanup();
                    break;
                case 2: // Spectrum Analyzer
                    SubAnalyzer::setup();
                    while (!feature_exit_requested) {
                        SubAnalyzer::loop();
                        if (SubAnalyzer::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;  // BOOT button direct
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    SubAnalyzer::cleanup();
                    break;
                case 3: // Saved Profile
                    SavedProfile::saveSetup();
                    while (!feature_exit_requested) {
                        SavedProfile::saveLoop();
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SIGINT SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void showSigintPlaceholder(const char* title) {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(75, title);
    drawGlitchStatus(110, "BUILDING...", HALEHOUND_HOTPINK);
    drawCenteredText(150, "Module under construction", HALEHOUND_MAGENTA, 1);

    while (true) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) break;
        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// RFID SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleRFIDSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // Card Scanner
                    RFIDScanner::setup();
                    while (!feature_exit_requested) {
                        RFIDScanner::loop();
                        if (RFIDScanner::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (isInoBackTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    RFIDScanner::cleanup();
                    break;
                case 1: // Card Reader
                    RFIDReader::setup();
                    while (!feature_exit_requested) {
                        RFIDReader::loop();
                        if (RFIDReader::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (isInoBackTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    RFIDReader::cleanup();
                    break;
                case 2: // Card Clone
                    RFIDClone::setup();
                    while (!feature_exit_requested) {
                        RFIDClone::loop();
                        if (RFIDClone::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (isInoBackTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    RFIDClone::cleanup();
                    break;
                case 3: // Key Brute Force
                    RFIDBrute::setup();
                    while (!feature_exit_requested) {
                        RFIDBrute::loop();
                        if (RFIDBrute::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (isInoBackTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    RFIDBrute::cleanup();
                    break;
                case 4: // Card Emulate
                    RFIDEmulate::setup();
                    while (!feature_exit_requested) {
                        RFIDEmulate::loop();
                        if (RFIDEmulate::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (isInoBackTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    RFIDEmulate::cleanup();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// JAMMING SUBMENU HANDLERS (hub → Attack / Detect)
// ═══════════════════════════════════════════════════════════════════════════

static void jammingRestoreHub() {
    active_submenu_items = jamming_submenu_items;
    active_submenu_size = jamming_NUM_SUBMENU_ITEMS;
    active_submenu_icons = jamming_submenu_icons;
    current_submenu_index = 0;
    submenu_page = 0;
    submenu_initialized = false;
    displaySubmenu();
}

static void showJammingDisabled() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();
    drawGlitchTitle(80, "JAMMING");
    drawCenteredText(140, "Jamming Disabled,", HALEHOUND_HOTPINK, 1);
    drawCenteredText(160, "You can change this in settings", HALEHOUND_MAGENTA, 1);

    while (true) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) break;
        delay(50);
    }
}

void handleJammingSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
            waitForTouchRelease();

            if (current_submenu_index == 0) handleJammingAttackTouch();
            else if (current_submenu_index == 1) handleJammingDetectTouch();
            break;
        }
    }
}

void handleJammingAttackTouch() {
    active_submenu_items = jamming_attack_submenu_items;
    active_submenu_size = jamming_attack_NUM_SUBMENU_ITEMS;
    active_submenu_icons = jamming_attack_submenu_icons;
    current_submenu_index = 0;
    submenu_page = 0;
    submenu_initialized = false;
    displaySubmenu();
    delay(200);

    while (true) {
        touchButtonsUpdate();

        if (isBackButtonTapped() || submenuBackRowTap()) break;

        for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
            int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

            if (!isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) continue;

            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
            waitForTouchRelease();

            if (!jamming_enabled) {
                showJammingDisabled();
                current_submenu_index = 0;
                submenu_page = 0;
                submenu_initialized = false;
                displaySubmenu();
                break;
            }

            feature_active = true;
            feature_exit_requested = false;

            switch (current_submenu_index) {
                case 0: // WLAN Jammer
                    WLANJammer::wlanjammerSetup();
                    while (!feature_exit_requested) {
                        WLANJammer::wlanjammerLoop();
                        if (WLANJammer::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    WLANJammer::cleanup();
                    break;
                case 1: // SubGHz Jammer
                    SubJammer::setup();
                    while (!feature_exit_requested) {
                        SubJammer::loop();
                        if (SubJammer::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    SubJammer::cleanup();
                    break;
                case 2: // Wifi Jammer
                case 3: // Bluetooth Jammer
                case 4: // Video TX Jammer
                case 5: // RC Jammer
                case 6: // USB Jammer
                case 7: // Zigbee Jammer
                case 8: // NRF24
                {
                    static const ProtoKill::OperationMode pkModes[7] = {
                        ProtoKill::WiFi_MODULE,
                        ProtoKill::Bluetooth_MODULE,
                        ProtoKill::VIDEO_TX_MODULE,
                        ProtoKill::RC_MODULE,
                        ProtoKill::USB_WIRELESS_MODULE,
                        ProtoKill::ZIGBEE_MODULE,
                        ProtoKill::NRF24_MODULE
                    };
                    ProtoKill::prokillSetup(pkModes[current_submenu_index - 2]);
                    while (!feature_exit_requested) {
                        ProtoKill::prokillLoop();
                        if (ProtoKill::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    ProtoKill::cleanup();
                    break;
                }
            }

            feature_active = false;
            feature_exit_requested = false;
            active_submenu_items = jamming_attack_submenu_items;
            active_submenu_size = jamming_attack_NUM_SUBMENU_ITEMS;
            active_submenu_icons = jamming_attack_submenu_icons;
            current_submenu_index = 0;
            submenu_page = 0;
            submenu_initialized = false;
            displaySubmenu();
            delay(200);
            break;
        }
    }

    jammingRestoreHub();
}

void handleJammingDetectTouch() {
    active_submenu_items = jamming_detect_submenu_items;
    active_submenu_size = jamming_detect_NUM_SUBMENU_ITEMS;
    active_submenu_icons = jamming_detect_submenu_icons;
    current_submenu_index = 0;
    submenu_page = 0;
    submenu_initialized = false;
    displaySubmenu();
    delay(200);

    while (true) {
        touchButtonsUpdate();

        if (isBackButtonTapped() || submenuBackRowTap()) break;

        for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
            int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

            if (!isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) continue;

            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // WiFi Guardian
                    WiFiGuardian::setup();
                    while (!feature_exit_requested) {
                        WiFiGuardian::loop();
                        if (WiFiGuardian::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    WiFiGuardian::cleanup();
                    break;
                case 1: // SubGHz Sentinel
                    SubSentinel::setup();
                    while (!feature_exit_requested) {
                        SubSentinel::loop();
                        if (SubSentinel::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    SubSentinel::cleanup();
                    break;
                case 2: // 2.4GHz Watchdog
                    GHzWatchdog::setup();
                    while (!feature_exit_requested) {
                        GHzWatchdog::loop();
                        if (GHzWatchdog::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    GHzWatchdog::cleanup();
                    break;
                case 3: // Full Spectrum
                    FullSpectrum::setup();
                    while (!feature_exit_requested) {
                        FullSpectrum::loop();
                        if (FullSpectrum::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) { delay(200); feature_exit_requested = true; }
                    }
                    FullSpectrum::cleanup();
                    break;
            }

            feature_active = false;
            feature_exit_requested = false;
            active_submenu_items = jamming_detect_submenu_items;
            active_submenu_size = jamming_detect_NUM_SUBMENU_ITEMS;
            active_submenu_icons = jamming_detect_submenu_icons;
            current_submenu_index = 0;
            submenu_page = 0;
            submenu_initialized = false;
            displaySubmenu();
            delay(200);
            break;
        }
    }

    jammingRestoreHub();
}

// ═══════════════════════════════════════════════════════════════════════════
// SIGINT SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleSIGINTSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // Wardriving
                    wardrivingScreen();
                    break;
                case 1: // Saved Captures
                    SavedCaptures::setup();
                    while (!feature_exit_requested) {
                        SavedCaptures::loop();
                        if (SavedCaptures::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                    }
                    SavedCaptures::cleanup();
                    break;
                case 2: // IoT Recon
                    IotRecon::setup();
                    while (!feature_exit_requested) {
                        IotRecon::loop();
                        if (IotRecon::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    IotRecon::cleanup();
                    break;
                case 3: // Loot
                    LootManager::setup();
                    while (!feature_exit_requested) {
                        LootManager::loop();
                        if (LootManager::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    LootManager::cleanup();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// TOOLS SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleToolsSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);
            waitForTouchRelease();

            // Touch Calibrate - run calibration routine
            if (current_submenu_index == 2) {
                runTouchCalibration();
                returnToSubmenu();
                break;
            }

            // GPS - launch GPS screen
            if (current_submenu_index == 3) {
                gpsScreen();
                returnToSubmenu();
                break;
            }

            // Radio Test - NRF24 / CC1101 / GPS / PN532 verification
            if (current_submenu_index == 4) {
                radioTestScreen();
                returnToSubmenu();
                break;
            }

            // File Server - web file manager over WiFi
            if (current_submenu_index == 5) {
                fileServerScreen();
                returnToSubmenu();
                break;
            }

            // Serial Monitor - launch UART terminal
            if (current_submenu_index == 0) {
                serialMonitorScreen();
                returnToSubmenu();
                break;
            }

            // Firmware Update - flash .bin from SD card
            if (current_submenu_index == 1) {
                firmwareUpdateScreen();
                returnToSubmenu();
                break;
            }
        }
    }
}

void handleSettingsSubmenuTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    // Touch on submenu items (page-local rows, global indices)
    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // Brightness
                    brightnessControlLoop();
                    break;
                case 1: // Screen Timeout
                    screenTimeoutControlLoop();
                    break;
                case 2: // Swap Colors
                    colorSwapLoop();
                    break;
                case 3: // Invert Display
                    invertDisplayLoop();
                    break;
                case 4: // Color Mode
                    colorModeLoop();
                    break;
                case 5: // Rotation
                    rotationControlLoop();
                    break;
                case 6: // Device Info
                    displayDeviceInfo();
                    break;
                case 7: // Set PIN
                    pinSetupLoop();
                    break;
                case 8: // CC1101 Module Type
                    cc1101ModuleLoop();
                    break;
                case 9: // About
                    handleAboutPage();
                    break;
                case 10: // Battery Divider
                    batteryDividerLoop();
                    break;
                case 11: // Enable Jamming
                    jammingEnableLoop();
                    break;
                case 12: // Web Password
                    webPasswordLoop();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// COUNTER SURVEILLANCE SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleCounterSurveillanceTouch() {
    touchButtonsUpdate();

    if (isBackButtonTapped()) {
        returnToMainMenu();
        return;
    }

    if (submenuBackRowTap()) { returnToMainMenu(); return; }

    for (int i = submenuPageFirst(); i < submenuPageLast(); i++) {
        int yPos = SUBMENU_Y_START + (i - submenuPageFirst()) * SUBMENU_Y_SPACING;

        if (isTouchInArea(10, yPos, SUBMENU_TOUCH_W, SUBMENU_TOUCH_H)) {
            current_submenu_index = i;
            last_interaction_time = millis();
            displaySubmenu();
            delay(200);

            feature_active = true;
            feature_exit_requested = false;
            waitForTouchRelease();

            switch (current_submenu_index) {
                case 0: // AirTag Detect
                    AirTagDetect::setup();
                    while (!feature_exit_requested) {
                        AirTagDetect::loop();
                        if (AirTagDetect::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (isBackButtonTapped()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    AirTagDetect::cleanup();
                    break;
                case 1: // Lunatic Fringe
                    LunaticFringe::setup();
                    while (!feature_exit_requested) {
                        LunaticFringe::loop();
                        if (LunaticFringe::isExitRequested()) feature_exit_requested = true;
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    LunaticFringe::cleanup();
                    break;
                case 2: // Axon Detector
                    AxonDetect::setup();
                    while (!feature_exit_requested) {
                        AxonDetect::loop();
                        if (AxonDetect::isExitRequested()) feature_exit_requested = true;
                        touchButtonsUpdate();
                        if (IS_BOOT_PRESSED()) feature_exit_requested = true;
                    }
                    AxonDetect::cleanup();
                    break;
            }

            returnToSubmenu();
            break;
        }
    }
}
