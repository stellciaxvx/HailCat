// ===========================================================================
// HailCat LunaticFringe - split out of bluetooth_attacks.cpp (Stage 3, Part C).
// Body is verbatim, including the namespace wrapper.
#include "bluetooth_attacks.h"
#include "ble/ble_common.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include "nrf24_config.h"
#include "spi_manager.h"
#include "wp_loot_viewer.h"
#include <BLEDevice.h>
#include <BLEAdvertising.h>
#include <SPI.h>
#include <WiFi.h>
#include <SD.h>
#include "esp_gap_ble_api.h"
#include "esp_bt_main.h"
#include "esp_bt.h"
#include "esp_wifi.h"

// ===========================================================================

// ═══════════════════════════════════════════════════════════════════════════
// LUNATIC FRINGE IMPLEMENTATION - Multi-Platform BLE Tracker Detection
// Detects: Google FMDN (0xFEAA), Samsung SmartTag (0xFD5A), Tile (0xFEED),
//          Chipolo (0xFE33), Apple AirTag (0x004C type 0x12)
// Verified signatures from Bluetooth SIG Assigned Numbers & Google FMDN Spec
// ═══════════════════════════════════════════════════════════════════════════

namespace LunaticFringe {

#define TD_MAX_TRACKERS    20
#define TD_MAX_VISIBLE     10
#define TD_LINE_HEIGHT     18
#define TD_SCAN_DURATION   4
#define TD_RESCAN_INTERVAL 5000
#define TD_ICON_SIZE       16

// Tracker type enum
enum TrackerType : uint8_t {
    TRACKER_GOOGLE_FMDN = 0,
    TRACKER_SAMSUNG_TAG,
    TRACKER_TILE,
    TRACKER_CHIPOLO,
    TRACKER_APPLE_AIRTAG,
    TRACKER_UNKNOWN
};

// Tracked device struct
struct TrackedDevice {
    uint8_t mac[6];
    int rssi;
    TrackerType type;
    uint8_t statusByte;
    unsigned long firstSeen;
    unsigned long lastSeen;
    bool isNew;
};

static TrackedDevice devices[TD_MAX_TRACKERS];
static int deviceCount = 0;
static int currentIndex = 0;
static int listStartIndex = 0;

static bool initialized = false;
static bool exitRequested = false;
static bool scanning = false;
static bool detailView = false;
static bool alertFlash = false;
static unsigned long lastScanTime = 0;
static unsigned long alertStart = 0;
static int totalScans = 0;

static BLEScan* pTdScan = nullptr;

// Service data UUIDs — BT SIG Assigned Numbers verified
static BLEUUID UUID_FMDN((uint16_t)0xFEAA);     // Google LLC
static BLEUUID UUID_SAMSUNG((uint16_t)0xFD5A);   // Samsung Electronics Co., Ltd.
static BLEUUID UUID_TILE((uint16_t)0xFEED);       // Tile, Inc.
static BLEUUID UUID_CHIPOLO((uint16_t)0xFE33);    // CHIPOLO d.o.o.

// ═══════════════════════════════════════════════════════════════════════════
// HELPERS
// ═══════════════════════════════════════════════════════════════════════════

static const char* typeStr(TrackerType t) {
    switch (t) {
        case TRACKER_GOOGLE_FMDN:  return "Google FMDN";
        case TRACKER_SAMSUNG_TAG:  return "Samsung SmartTag";
        case TRACKER_TILE:         return "Tile";
        case TRACKER_CHIPOLO:      return "Chipolo";
        case TRACKER_APPLE_AIRTAG: return "Apple AirTag";
        default:                   return "Unknown";
    }
}

static const char* typeShort(TrackerType t) {
    switch (t) {
        case TRACKER_GOOGLE_FMDN:  return "FMDN";
        case TRACKER_SAMSUNG_TAG:  return "SMRT";
        case TRACKER_TILE:         return "TILE";
        case TRACKER_CHIPOLO:      return "CHIP";
        case TRACKER_APPLE_AIRTAG: return "ATAG";
        default:                   return "????";
    }
}

static uint16_t typeColor(TrackerType t) {
    switch (t) {
        case TRACKER_GOOGLE_FMDN:  return HALEHOUND_GREEN;
        case TRACKER_SAMSUNG_TAG:  return HALEHOUND_VIOLET;
        case TRACKER_TILE:         return HALEHOUND_BRIGHT;
        case TRACKER_CHIPOLO:      return HALEHOUND_MAGENTA;
        case TRACKER_APPLE_AIRTAG: return HALEHOUND_HOTPINK;
        default:                   return HALEHOUND_GUNMETAL;
    }
}

static String tdMacToStr(const uint8_t* mac) {
    char buf[18];
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return String(buf);
}

// Find existing device by MAC, returns index or -1
static int findDevice(const uint8_t* mac) {
    for (int i = 0; i < deviceCount; i++) {
        if (memcmp(devices[i].mac, mac, 6) == 0) return i;
    }
    return -1;
}

// Add or update a tracked device
static bool addOrUpdateDevice(const uint8_t* mac, int rssi, TrackerType type, uint8_t status) {
    int idx = findDevice(mac);
    if (idx >= 0) {
        // Update existing
        devices[idx].rssi = rssi;
        devices[idx].lastSeen = millis();
        devices[idx].isNew = false;
        return false;  // Not new
    }
    if (deviceCount >= TD_MAX_TRACKERS) return false;

    // Add new device
    memcpy(devices[deviceCount].mac, mac, 6);
    devices[deviceCount].rssi = rssi;
    devices[deviceCount].type = type;
    devices[deviceCount].statusByte = status;
    devices[deviceCount].firstSeen = millis();
    devices[deviceCount].lastSeen = millis();
    devices[deviceCount].isNew = true;
    deviceCount++;
    return true;  // New device found
}

// Estimate distance from RSSI
static const char* tdProximityStr(int rssi) {
    if (rssi > -40) return "< 1m";
    if (rssi > -55) return "1-3m";
    if (rssi > -70) return "3-8m";
    if (rssi > -85) return "8-15m";
    return "> 15m";
}

// Draw RSSI bar (5 segments)
static void tdDrawRssiBar(int x, int y, int rssi) {
    int bars = 0;
    if (rssi > -40) bars = 5;
    else if (rssi > -55) bars = 4;
    else if (rssi > -65) bars = 3;
    else if (rssi > -75) bars = 2;
    else if (rssi > -90) bars = 1;

    for (int i = 0; i < 5; i++) {
        int barH = 3 + i * 2;
        int barY = y + (12 - barH);
        uint16_t color = (i < bars) ? HALEHOUND_HOTPINK : HALEHOUND_PANEL;
        tft.fillRect(x + i * 4, barY, 3, barH, color);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING
// ═══════════════════════════════════════════════════════════════════════════

static void tdDrawIconBar() {
    tft.drawLine(0, 19, SCREEN_WIDTH, 19, HALEHOUND_MAGENTA);
    tft.fillRect(0, 20, SCREEN_WIDTH, 16, HALEHOUND_PANEL);
    tft.drawBitmap(10, 20, bitmap_icon_go_back, TD_ICON_SIZE, TD_ICON_SIZE, HALEHOUND_MAGENTA);
    tft.drawBitmap(210, 20, bitmap_icon_undo, TD_ICON_SIZE, TD_ICON_SIZE, HALEHOUND_MAGENTA);
    tft.drawLine(0, 36, SCREEN_WIDTH, 36, HALEHOUND_HOTPINK);
}

static void tdDrawTitle() {
    tft.drawLine(0, 38, SCREEN_WIDTH, 38, HALEHOUND_HOTPINK);
    drawGlitchTitle(50, "LUNATIC");
    drawGlitchStatus(66, "FRINGE", HALEHOUND_VIOLET);
    tft.drawLine(0, 72, SCREEN_WIDTH, 72, HALEHOUND_HOTPINK);
}

static void drawDeviceList() {
    tft.fillRect(0, 73, SCREEN_WIDTH, SCREEN_HEIGHT - 73, HALEHOUND_BLACK);

    // Header line
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setCursor(5, 77);
    tft.printf("FOUND: %d", deviceCount);
    tft.setCursor(120, 77);
    tft.printf("SCANS: %d", totalScans);

    if (deviceCount == 0) {
        tft.setTextColor(HALEHOUND_MAGENTA);
        tft.setCursor(10, 100);
        tft.print("No trackers detected");
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setCursor(10, 120);
        tft.print("Scanning for Google, Samsung,");
        tft.setCursor(10, 135);
        tft.print("Tile, Chipolo, Apple...");

        // Scanning animation
        if (scanning) {
            static int dots = 0;
            dots = (dots + 1) % 4;
            tft.setTextColor(HALEHOUND_HOTPINK);
            tft.setCursor(10, 160);
            tft.print("[*] SCANNING");
            for (int d = 0; d < dots; d++) tft.print(".");
        }
        return;
    }

    int y = 80;
    for (int i = 0; i < TD_MAX_VISIBLE && i + listStartIndex < deviceCount; i++) {
        int idx = i + listStartIndex;
        TrackedDevice& d = devices[idx];

        if (idx == currentIndex) {
            tft.fillRect(0, y - 2, SCREEN_WIDTH, TD_LINE_HEIGHT, HALEHOUND_DARK);
        }

        // RSSI bars
        tdDrawRssiBar(5, y, d.rssi);

        // Type label (short)
        tft.setTextColor(typeColor(d.type));
        tft.setCursor(28, y + 2);
        tft.print(typeShort(d.type));

        // MAC address (shortened)
        uint16_t textCol = (idx == currentIndex) ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA;
        tft.setTextColor(textCol);
        tft.setCursor(64, y + 2);
        char shortMac[12];
        snprintf(shortMac, sizeof(shortMac), "%02X:%02X:%02X",
                 d.mac[3], d.mac[4], d.mac[5]);
        tft.print(shortMac);

        // RSSI value
        tft.setTextColor(HALEHOUND_VIOLET);
        tft.setCursor(125, y + 2);
        tft.printf("%ddB", d.rssi);

        // Proximity
        tft.setTextColor(HALEHOUND_BRIGHT);
        tft.setCursor(175, y + 2);
        tft.print(tdProximityStr(d.rssi));

        // New indicator
        if (d.isNew) {
            tft.fillCircle(SCREEN_WIDTH - 8, y + 5, 3, HALEHOUND_HOTPINK);
        }

        y += TD_LINE_HEIGHT;
    }

    // Footer
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(5, SCREEN_HEIGHT - 12);
    tft.print("UP/DN=Nav SELECT=Details");
}

static void drawDeviceDetail() {
    tft.fillRect(0, 73, SCREEN_WIDTH, SCREEN_HEIGHT - 73, HALEHOUND_BLACK);

    if (deviceCount == 0 || currentIndex >= deviceCount) return;

    TrackedDevice& d = devices[currentIndex];
    int y = 82;

    // Type
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Type: ");
    tft.setTextColor(typeColor(d.type));
    tft.print(typeStr(d.type));
    y += 18;

    // MAC
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("MAC: ");
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.print(tdMacToStr(d.mac));
    y += 18;

    // RSSI + Proximity
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("RSSI: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.printf("%d dBm  (%s)", d.rssi, tdProximityStr(d.rssi));
    y += 18;

    // Large proximity bar
    int barWidth = map(constrain(d.rssi, -100, -30), -100, -30, 5, 200);
    tft.fillRect(10, y, barWidth, 10, HALEHOUND_HOTPINK);
    tft.drawRect(10, y, 200, 10, HALEHOUND_VIOLET);
    y += 18;

    // Battery
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Battery: ");
    if (d.type == TRACKER_APPLE_AIRTAG) {
        // AirTag battery from status byte bits 6-7
        uint8_t bat = (d.statusByte >> 6) & 0x03;
        const char* batLabels[] = {"FULL", "MED", "LOW", "CRIT"};
        uint16_t batColors[] = {HALEHOUND_GREEN, HALEHOUND_MAGENTA, HALEHOUND_HOTPINK, (uint16_t)HALEHOUND_RED};
        tft.setTextColor(batColors[bat]);
        tft.print(batLabels[bat]);
    } else {
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.print("N/A");
    }
    y += 18;

    // Status byte raw
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Status: ");
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.printf("0x%02X", d.statusByte);
    y += 18;

    // Time tracking
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("First seen: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    unsigned long elapsed = (millis() - d.firstSeen) / 1000;
    if (elapsed < 60) {
        tft.printf("%lus ago", elapsed);
    } else {
        tft.printf("%lum %lus ago", elapsed / 60, elapsed % 60);
    }
    y += 18;

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, y);
    tft.print("Last seen: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    unsigned long lastElapsed = (millis() - d.lastSeen) / 1000;
    tft.printf("%lus ago", lastElapsed);

    // Footer
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(5, SCREEN_HEIGHT - 12);
    tft.print("BACK=Return to list");
}

static void tdDrawAlertFlash() {
    if (!alertFlash) return;
    if (millis() - alertStart > 800) {
        alertFlash = false;
        return;
    }
    // Flash border
    bool on = ((millis() - alertStart) / 100) % 2 == 0;
    uint16_t color = on ? HALEHOUND_HOTPINK : HALEHOUND_BLACK;
    tft.drawRect(0, 73, SCREEN_WIDTH, 3, color);
    tft.drawRect(0, SCREEN_HEIGHT - 15, SCREEN_WIDTH, 3, color);
}

// ═══════════════════════════════════════════════════════════════════════════
// SCANNING
// ═══════════════════════════════════════════════════════════════════════════

static void processScanResults(BLEScanResults results) {
    int count = results.getCount();
    bool foundNew = false;

    for (int i = 0; i < count; i++) {
        BLEAdvertisedDevice device = results.getDevice(i);

        uint8_t mac[6];
        memcpy(mac, *device.getAddress().getNative(), 6);
        int rssi = device.getRSSI();

        // Check service data for tracker UUIDs
        if (device.haveServiceData()) {
            BLEUUID sdUUID = device.getServiceDataUUID();
            std::string sd = device.getServiceData();

            // Google FMDN — UUID 0xFEAA, frame type 0x40 or 0x41
            if (sdUUID.equals(UUID_FMDN) && sd.length() >= 1) {
                uint8_t frameType = (uint8_t)sd[0];
                if (frameType == 0x40 || frameType == 0x41) {
                    if (addOrUpdateDevice(mac, rssi, TRACKER_GOOGLE_FMDN, frameType)) {
                        foundNew = true;
                        #if CYD_DEBUG
                        Serial.printf("[LUNATIC] NEW Google FMDN: %s RSSI:%d frame:0x%02X\n",
                                      tdMacToStr(mac).c_str(), rssi, frameType);
                        #endif
                    }
                    continue;
                }
            }

            // Samsung SmartTag — UUID 0xFD5A, byte 0 & 0xF8 == 0x10
            if (sdUUID.equals(UUID_SAMSUNG) && sd.length() >= 1) {
                uint8_t firstByte = (uint8_t)sd[0];
                if ((firstByte & 0xF8) == 0x10) {
                    if (addOrUpdateDevice(mac, rssi, TRACKER_SAMSUNG_TAG, firstByte)) {
                        foundNew = true;
                        #if CYD_DEBUG
                        Serial.printf("[LUNATIC] NEW Samsung SmartTag: %s RSSI:%d status:0x%02X\n",
                                      tdMacToStr(mac).c_str(), rssi, firstByte);
                        #endif
                    }
                    continue;
                }
            }

            // Tile — UUID 0xFEED, first bytes 0x02 0x00
            if (sdUUID.equals(UUID_TILE) && sd.length() >= 2) {
                if ((uint8_t)sd[0] == 0x02 && (uint8_t)sd[1] == 0x00) {
                    if (addOrUpdateDevice(mac, rssi, TRACKER_TILE, (uint8_t)sd[0])) {
                        foundNew = true;
                        #if CYD_DEBUG
                        Serial.printf("[LUNATIC] NEW Tile: %s RSSI:%d\n",
                                      tdMacToStr(mac).c_str(), rssi);
                        #endif
                    }
                    continue;
                }
            }

            // Chipolo — UUID 0xFE33, any service data present
            if (sdUUID.equals(UUID_CHIPOLO)) {
                uint8_t sb = (sd.length() > 0) ? (uint8_t)sd[0] : 0;
                if (addOrUpdateDevice(mac, rssi, TRACKER_CHIPOLO, sb)) {
                    foundNew = true;
                    #if CYD_DEBUG
                    Serial.printf("[LUNATIC] NEW Chipolo: %s RSSI:%d\n",
                                  tdMacToStr(mac).c_str(), rssi);
                    #endif
                }
                continue;
            }
        }

        // Apple AirTag — Manufacturer data 0x004C, type 0x12, len 0x19
        if (device.haveManufacturerData()) {
            std::string mfgData = device.getManufacturerData();
            if (mfgData.length() >= 4) {
                uint8_t compLow  = (uint8_t)mfgData[0];
                uint8_t compHigh = (uint8_t)mfgData[1];
                uint8_t type     = (uint8_t)mfgData[2];
                uint8_t len      = (uint8_t)mfgData[3];

                if (compLow == 0x4C && compHigh == 0x00 && type == 0x12 && len == 0x19) {
                    uint8_t statusByte = (mfgData.length() > 4) ? (uint8_t)mfgData[4] : 0;
                    if (addOrUpdateDevice(mac, rssi, TRACKER_APPLE_AIRTAG, statusByte)) {
                        foundNew = true;
                        #if CYD_DEBUG
                        Serial.printf("[LUNATIC] NEW Apple AirTag: %s RSSI:%d status:0x%02X\n",
                                      tdMacToStr(mac).c_str(), rssi, statusByte);
                        #endif
                    }
                }
            }
        }
    }

    if (foundNew) {
        alertFlash = true;
        alertStart = millis();
    }
}

static void tdRunScan() {
    scanning = true;
    totalScans++;

    BLEScanResults results = pTdScan->start(TD_SCAN_DURATION, false);
    processScanResults(results);
    pTdScan->clearResults();

    scanning = false;
    lastScanTime = millis();
}

// ═══════════════════════════════════════════════════════════════════════════
// SETUP AND LOOP
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    if (initialized) return;

    #if CYD_DEBUG
    Serial.println("[LUNATIC] Initializing multi-tracker detector...");
    #endif

    deviceCount = 0;
    currentIndex = 0;
    listStartIndex = 0;
    totalScans = 0;
    exitRequested = false;
    detailView = false;
    alertFlash = false;

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    tdDrawIconBar();
    tdDrawTitle();

    // Tear down WiFi before BLE init — frees radio + heap if WiFi was active
    WiFi.mode(WIFI_OFF);
    delay(50);

    // Init BLE
    releaseClassicBtMemory();
    BLEDevice::init("");
    delay(150);

    pTdScan = BLEDevice::getScan();
    if (!pTdScan) {
        Serial.println("[LUNATIC] ERROR: getScan() returned NULL");
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setCursor(10, 100);
        tft.print("BLE INIT FAILED");
        exitRequested = true;
        return;
    }
    pTdScan->setActiveScan(true);  // Active scan for full advertisement data
    pTdScan->setInterval(100);
    pTdScan->setWindow(99);

    initialized = true;

    // First scan
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, 100);
    tft.print("[*] Scanning for trackers...");
    tdRunScan();
    drawDeviceList();

    // Consume any lingering touch from menu selection — prevents
    // isBackButtonTapped() in .ino from immediately exiting
    waitForTouchRelease();

    #if CYD_DEBUG
    Serial.println("[LUNATIC] Multi-tracker detector ready");
    #endif
}

void loop() {
    if (!initialized) return;

    touchButtonsUpdate();

    // Icon bar touch
    static unsigned long lastIconTap = 0;
    if (millis() - lastIconTap > 200) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            if (ty >= 20 && ty <= 36) {
                if (tx >= 10 && tx < 26) {
                    if (detailView) {
                        detailView = false;
                        drawDeviceList();
                    } else {
                        exitRequested = true;
                    }
                    lastIconTap = millis();
                    return;
                }
                else if (tx >= 210 && tx < 226) {
                    tdRunScan();
                    if (!detailView) drawDeviceList();
                    lastIconTap = millis();
                    return;
                }
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        if (detailView) {
            detailView = false;
            drawDeviceList();
        } else {
            exitRequested = true;
        }
        return;
    }

    if (detailView) {
        if (buttonPressed(BTN_LEFT)) {
            detailView = false;
            drawDeviceList();
        }
    } else {
        if (buttonPressed(BTN_UP)) {
            if (currentIndex > 0) {
                currentIndex--;
                if (currentIndex < listStartIndex) listStartIndex--;
                drawDeviceList();
            }
        }

        if (buttonPressed(BTN_DOWN)) {
            if (currentIndex < deviceCount - 1) {
                currentIndex++;
                if (currentIndex >= listStartIndex + TD_MAX_VISIBLE) listStartIndex++;
                drawDeviceList();
            }
        }

        if (buttonPressed(BTN_RIGHT) || buttonPressed(BTN_SELECT)) {
            if (deviceCount > 0) {
                detailView = true;
                drawDeviceDetail();
            }
        }

        // Touch to select device
        int touched = getTouchedMenuItem(80, TD_LINE_HEIGHT, min(TD_MAX_VISIBLE, deviceCount - listStartIndex));
        if (touched >= 0) {
            currentIndex = listStartIndex + touched;
            detailView = true;
            drawDeviceDetail();
        }
    }

    // Auto-rescan
    if (!scanning && millis() - lastScanTime >= TD_RESCAN_INTERVAL) {
        tdRunScan();
        if (!detailView) drawDeviceList();
    }

    // Alert flash animation
    tdDrawAlertFlash();
}

bool isExitRequested() { return exitRequested; }

void cleanup() {
    if (pTdScan) pTdScan->stop();
    BLEDevice::deinit(false);
    initialized = false;
    exitRequested = false;
    deviceCount = 0;

    #if CYD_DEBUG
    Serial.println("[LUNATIC] Cleanup complete");
    #endif
}

}  // namespace LunaticFringe
