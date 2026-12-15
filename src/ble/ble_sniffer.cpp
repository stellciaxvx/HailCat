// ===========================================================================
// HailCat BleSniffer - split out of bluetooth_attacks.cpp (Stage 3, Part C).
// Body is verbatim, including the namespace wrapper.
#include "bluetooth_attacks.h"
#include "ble/ble_common.h"
#include "ble_database.h"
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
// BLE SNIFFER IMPLEMENTATION - Continuous BLE Advertisement Monitor
// Passive scanning, live device tracking, vendor ID, type classification
// ═══════════════════════════════════════════════════════════════════════════

namespace BleSniffer {

// ── State ────────────────────────────────────────────────────────────────
static bool initialized = false;
static bool exitRequested = false;
static bool scanning = false;
static bool detailView = false;
static BLEScan* pBleScan = nullptr;

// ── Device storage ───────────────────────────────────────────────────────
struct BleDevice {
    uint8_t  mac[6];
    int8_t   rssi;
    int8_t   rssiMin;
    int8_t   rssiMax;
    char     name[17];       // 16 chars + null
    char     vendor[8];      // 7 chars + null
    uint16_t companyId;      // BT SIG company ID from manufacturer data (0xFFFF = none)
    uint32_t firstSeen;
    uint32_t lastSeen;
    uint16_t frameCount;
    uint8_t  mfgData[8];    // First 8 bytes of manufacturer data
    uint8_t  mfgDataLen;
    bool     hasName;
    bool     randomMAC;
};

#define BSNIFF_MAX_DEVICES 62
#define BSNIFF_MAX_VISIBLE 10
#define BSNIFF_ITEM_HEIGHT 20

static BleDevice devices[BSNIFF_MAX_DEVICES];
static int deviceCount = 0;
static int currentIndex = 0;
static int listStartIndex = 0;
static uint32_t scanStartTime = 0;
static unsigned long lastDisplayUpdate = 0;

// ── Filter modes ─────────────────────────────────────────────────────────
enum SniffFilter : uint8_t {
    FILT_ALL = 0,
    FILT_NAMED,
    FILT_APPLE,
    FILT_STRONG,
    FILT_COUNT
};
static SniffFilter currentFilter = FILT_ALL;
static const char* filterNames[] = {"ALL", "NAMED", "APPLE", "STRONG"};

// ── Volatile queue (callback → loop) ─────────────────────────────────────
static volatile bool pendingReady = false;
static uint8_t  pendingMAC[6];
static int8_t   pendingRSSI = 0;
static char     pendingName[17];
static bool     pendingHasName = false;
static uint8_t  pendingMfgData[8];
static uint8_t  pendingMfgLen = 0;

// ── Icon bar ─────────────────────────────────────────────────────────────
#define BSNIFF_ICON_SIZE 16
#define BSNIFF_ICON_NUM 6
static int bsniffIconX[BSNIFF_ICON_NUM] = {10, 55, 100, 135, 175, 215};
static const unsigned char* bsniffIcons[BSNIFF_ICON_NUM] = {
    bitmap_icon_go_back,     // 0: back
    bitmap_icon_start,       // 1: scan toggle
    bitmap_icon_LEFT,        // 2: filter left
    bitmap_icon_RIGHT,       // 3: filter right
    bitmap_icon_eye2,        // 4: detail view
    bitmap_icon_ble          // 5: BLE pulse indicator
};

// ── Forward declarations ─────────────────────────────────────────────────
static void drawIconBar();
static void drawHeader();
static void drawColumnHeaders();
static void drawDeviceList();
static void drawStatsLine();
static void drawButtonBar();
static void drawFullUI();
static void showDeviceDetail(int idx);
static void handleTouch();
static int  countFiltered();

// ═══════════════════════════════════════════════════════════════════════════
// OUI VENDOR LOOKUP (own copy — same entries as StationScan)
// ═══════════════════════════════════════════════════════════════════════════

static const char* lookupVendor(uint8_t* mac) {
    if (mac[0] & 0x02) return "Random";

    // Apple OUIs
    if (mac[0] == 0x00 && mac[1] == 0x1C && mac[2] == 0xB3) return "Apple";
    if (mac[0] == 0xF0 && mac[1] == 0x18 && mac[2] == 0x98) return "Apple";
    if (mac[0] == 0xAC && mac[1] == 0xDE && mac[2] == 0x48) return "Apple";
    if (mac[0] == 0xA4 && mac[1] == 0x83 && mac[2] == 0xE7) return "Apple";
    if (mac[0] == 0x3C && mac[1] == 0x06 && mac[2] == 0x30) return "Apple";
    if (mac[0] == 0x14 && mac[1] == 0x98 && mac[2] == 0x77) return "Apple";
    if (mac[0] == 0xDC && mac[1] == 0xA4 && mac[2] == 0xCA) return "Apple";
    if (mac[0] == 0x78 && mac[1] == 0x7B && mac[2] == 0x8A) return "Apple";
    if (mac[0] == 0x38 && mac[1] == 0xC9 && mac[2] == 0x86) return "Apple";
    if (mac[0] == 0xBC && mac[1] == 0x6C && mac[2] == 0x21) return "Apple";
    if (mac[0] == 0x40 && mac[1] == 0xB3 && mac[2] == 0x95) return "Apple";
    if (mac[0] == 0x6C && mac[1] == 0x94 && mac[2] == 0xF8) return "Apple";

    // Samsung
    if (mac[0] == 0x00 && mac[1] == 0x07 && mac[2] == 0xAB) return "Samsng";
    if (mac[0] == 0x00 && mac[1] == 0x16 && mac[2] == 0x6C) return "Samsng";
    if (mac[0] == 0x00 && mac[1] == 0x1A && mac[2] == 0x8A) return "Samsng";
    if (mac[0] == 0x00 && mac[1] == 0x26 && mac[2] == 0x37) return "Samsng";
    if (mac[0] == 0xE8 && mac[1] == 0x50 && mac[2] == 0x8B) return "Samsng";
    if (mac[0] == 0x8C && mac[1] == 0x77 && mac[2] == 0x12) return "Samsng";
    if (mac[0] == 0xCC && mac[1] == 0x07 && mac[2] == 0xAB) return "Samsng";

    // Google
    if (mac[0] == 0x3C && mac[1] == 0x5A && mac[2] == 0xB4) return "Google";
    if (mac[0] == 0xF4 && mac[1] == 0xF5 && mac[2] == 0xD8) return "Google";
    if (mac[0] == 0x54 && mac[1] == 0x60 && mac[2] == 0x09) return "Google";

    // Intel
    if (mac[0] == 0x00 && mac[1] == 0x1B && mac[2] == 0x21) return "Intel";
    if (mac[0] == 0x00 && mac[1] == 0x1E && mac[2] == 0x64) return "Intel";
    if (mac[0] == 0x68 && mac[1] == 0x05 && mac[2] == 0xCA) return "Intel";
    if (mac[0] == 0x3C && mac[1] == 0x6A && mac[2] == 0xA7) return "Intel";
    if (mac[0] == 0x80 && mac[1] == 0x86 && mac[2] == 0xF2) return "Intel";

    // Espressif
    if (mac[0] == 0x24 && mac[1] == 0x0A && mac[2] == 0xC4) return "ESP";
    if (mac[0] == 0xA4 && mac[1] == 0xCF && mac[2] == 0x12) return "ESP";
    if (mac[0] == 0x30 && mac[1] == 0xAE && mac[2] == 0xA4) return "ESP";
    if (mac[0] == 0xEC && mac[1] == 0xFA && mac[2] == 0xBC) return "ESP";
    if (mac[0] == 0x08 && mac[1] == 0x3A && mac[2] == 0xF2) return "ESP";
    if (mac[0] == 0x88 && mac[1] == 0x57 && mac[2] == 0x21) return "ESP";

    // Microsoft
    if (mac[0] == 0x00 && mac[1] == 0x50 && mac[2] == 0xF2) return "Msft";
    if (mac[0] == 0x28 && mac[1] == 0x18 && mac[2] == 0x78) return "Msft";
    if (mac[0] == 0x7C && mac[1] == 0x1E && mac[2] == 0x52) return "Msft";

    // Qualcomm
    if (mac[0] == 0x00 && mac[1] == 0x03 && mac[2] == 0x7A) return "Qcomm";

    // Broadcom
    if (mac[0] == 0x00 && mac[1] == 0x10 && mac[2] == 0x18) return "Brcm";

    // Realtek
    if (mac[0] == 0x00 && mac[1] == 0xE0 && mac[2] == 0x4C) return "Rtk";

    // Huawei
    if (mac[0] == 0x00 && mac[1] == 0x9A && mac[2] == 0xCD) return "Huawei";
    if (mac[0] == 0x00 && mac[1] == 0x46 && mac[2] == 0x4B) return "Huawei";
    if (mac[0] == 0x48 && mac[1] == 0x46 && mac[2] == 0xC1) return "Huawei";

    return "???";
}

// ═══════════════════════════════════════════════════════════════════════════
// DEVICE LABEL (from ble_database.h company ID lookup)
// ═══════════════════════════════════════════════════════════════════════════

// Extract company ID from manufacturer data (first 2 bytes, little-endian)
static uint16_t extractCompanyId(uint8_t* mfgData, uint8_t len) {
    if (len < 2) return 0xFFFF;
    return mfgData[0] | (mfgData[1] << 8);
}

// Get display label for device — uses ble_database.h for 94 companies
static const char* devDisplayLabel(uint16_t companyId, bool hasName) {
    if (companyId != 0xFFFF) {
        const char* name = lookupCompanyName(companyId);
        if (name) return name;
    }
    return hasName ? "Named" : "---";
}

// ═══════════════════════════════════════════════════════════════════════════
// DEVICE MANAGEMENT
// ═══════════════════════════════════════════════════════════════════════════

static int findDevice(uint8_t* mac) {
    for (int i = 0; i < deviceCount; i++) {
        if (memcmp(devices[i].mac, mac, 6) == 0) return i;
    }
    return -1;
}

static void addOrUpdateDevice(uint8_t* mac, int8_t rssi, const char* name,
                               bool hasName, uint8_t* mfgData, uint8_t mfgLen) {
    uint32_t now = millis();
    int idx = findDevice(mac);

    if (idx >= 0) {
        // Update existing device
        BleDevice* d = &devices[idx];
        d->rssi = rssi;
        if (rssi < d->rssiMin) d->rssiMin = rssi;
        if (rssi > d->rssiMax) d->rssiMax = rssi;
        d->lastSeen = now;
        d->frameCount++;
        if (hasName && !d->hasName) {
            strncpy(d->name, name, 16);
            d->name[16] = '\0';
            d->hasName = true;
        }
        if (mfgLen > 0 && d->mfgDataLen == 0) {
            uint8_t copyLen = mfgLen > 8 ? 8 : mfgLen;
            memcpy(d->mfgData, mfgData, copyLen);
            d->mfgDataLen = copyLen;
            uint16_t cid = extractCompanyId(mfgData, mfgLen);
            if (cid != 0xFFFF) d->companyId = cid;
        }
        return;
    }

    // Add new device
    if (deviceCount >= BSNIFF_MAX_DEVICES) return;

    BleDevice* d = &devices[deviceCount];
    memcpy(d->mac, mac, 6);
    d->rssi = rssi;
    d->rssiMin = rssi;
    d->rssiMax = rssi;
    d->firstSeen = now;
    d->lastSeen = now;
    d->frameCount = 1;
    d->randomMAC = (mac[0] & 0x02) != 0;

    if (hasName) {
        strncpy(d->name, name, 16);
        d->name[16] = '\0';
        d->hasName = true;
    } else {
        d->name[0] = '\0';
        d->hasName = false;
    }

    strncpy(d->vendor, lookupVendor(mac), 7);
    d->vendor[7] = '\0';

    if (mfgLen > 0) {
        uint8_t copyLen = mfgLen > 8 ? 8 : mfgLen;
        memcpy(d->mfgData, mfgData, copyLen);
        d->mfgDataLen = copyLen;
        d->companyId = extractCompanyId(mfgData, mfgLen);
    } else {
        d->mfgDataLen = 0;
        d->companyId = 0xFFFF;
    }

    deviceCount++;

    #if CYD_DEBUG
    Serial.printf("[BSNIFF] +DEV #%d %02X:%02X:%02X:%02X:%02X:%02X %ddBm %s %s\n",
                  deviceCount, mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
                  rssi, d->vendor, devDisplayLabel(d->companyId, d->hasName));
    #endif
}

// ── Filter check ─────────────────────────────────────────────────────────
static bool passesFilter(BleDevice* d) {
    switch (currentFilter) {
        case FILT_NAMED:  return d->hasName;
        case FILT_APPLE:  return d->companyId == 0x004C;  // Apple BT SIG company ID
        case FILT_STRONG: return d->rssi > -60;
        default:          return true;
    }
}

static int countFiltered() {
    if (currentFilter == FILT_ALL) return deviceCount;
    int count = 0;
    for (int i = 0; i < deviceCount; i++) {
        if (passesFilter(&devices[i])) count++;
    }
    return count;
}

// ═══════════════════════════════════════════════════════════════════════════
// BLE SCAN CALLBACKS
// ═══════════════════════════════════════════════════════════════════════════

class SnifferCallbacks : public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice advertisedDevice) override {
        if (pendingReady) return;  // Queue full, skip this frame

        // Copy MAC
        const uint8_t* addr = *advertisedDevice.getAddress().getNative();
        memcpy(pendingMAC, addr, 6);
        pendingRSSI = advertisedDevice.getRSSI();

        // Copy name
        if (advertisedDevice.haveName() && advertisedDevice.getName().length() > 0) {
            strncpy(pendingName, advertisedDevice.getName().c_str(), 16);
            pendingName[16] = '\0';
            pendingHasName = true;
        } else {
            pendingName[0] = '\0';
            pendingHasName = false;
        }

        // Copy manufacturer data
        if (advertisedDevice.haveManufacturerData()) {
            std::string mfg = advertisedDevice.getManufacturerData();
            pendingMfgLen = mfg.length() > 8 ? 8 : mfg.length();
            memcpy(pendingMfgData, mfg.data(), pendingMfgLen);
        } else {
            pendingMfgLen = 0;
        }

        pendingReady = true;
    }
};

static SnifferCallbacks snifferCB;

// Scan completion callback — restart for continuous scanning
static void scanCompleteCallback(BLEScanResults results) {
    if (scanning && pBleScan) {
        // is_continue = false → clears BLE library's internal device map to prevent heap exhaustion
        pBleScan->start(5, scanCompleteCallback, false);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING
// ═══════════════════════════════════════════════════════════════════════════

static void drawIconBar() {
    tft.drawLine(0, 19, SCREEN_WIDTH, 19, HALEHOUND_MAGENTA);
    tft.fillRect(0, 20, SCREEN_WIDTH, 16, HALEHOUND_GUNMETAL);
    for (int i = 0; i < BSNIFF_ICON_NUM; i++) {
        uint16_t color = HALEHOUND_MAGENTA;
        // Use HALEHOUND_MAGENTA (Electric Blue 0x041F) for active — CYAN and HOTPINK are same color (0xF81F)
        if (i == 1 && scanning) color = HALEHOUND_MAGENTA;    // Scan toggle ELECTRIC BLUE when active
        if (i == 1 && !scanning) color = HALEHOUND_GUNMETAL;  // Scan toggle dim when stopped
        if (i == 5 && scanning) color = HALEHOUND_MAGENTA;    // BLE pulse ELECTRIC BLUE when active
        if (i == 5 && !scanning) color = HALEHOUND_GUNMETAL;  // BLE pulse dim when stopped
        tft.drawBitmap(bsniffIconX[i], 20, bsniffIcons[i], BSNIFF_ICON_SIZE, BSNIFF_ICON_SIZE, color);
    }
    tft.drawLine(0, 36, SCREEN_WIDTH, 36, HALEHOUND_HOTPINK);

    // Scan status text next to play icon
    tft.setTextSize(1);
    tft.fillRect(35, 22, 18, 10, HALEHOUND_GUNMETAL);
    if (scanning) {
        tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_GUNMETAL);
        tft.setCursor(35, 23);
        tft.print("ON");
    } else {
        tft.setTextColor(HALEHOUND_GUNMETAL, HALEHOUND_GUNMETAL);
    }
}

static void drawHeader() {
    tft.fillRect(0, 38, SCREEN_WIDTH, 20, HALEHOUND_BLACK);
    drawGlitchText(55, "BLE SNIFF", &Nosifer_Regular10pt7b);

    // Device count + filter name on right side
    tft.setFreeFont(NULL);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_BLACK);
    tft.setCursor(5, 42);
    int filtered = countFiltered();
    tft.printf("%d/%d", filtered, deviceCount);
    tft.setTextColor(HALEHOUND_VIOLET, HALEHOUND_BLACK);
    tft.setCursor(195, 42);
    tft.print(filterNames[currentFilter]);
}

static void drawColumnHeaders() {
    tft.fillRect(0, 58, SCREEN_WIDTH, 14, HALEHOUND_DARK);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(5, 60);
    tft.print("MAC");
    tft.setCursor(80, 60);
    tft.print("dB");
    tft.setCursor(115, 60);
    tft.print("TYPE");
    tft.setCursor(170, 60);
    tft.print("VENDOR");
}

static void drawDeviceList() {
    tft.fillRect(0, 74, SCREEN_WIDTH, 199, HALEHOUND_BLACK);

    if (deviceCount == 0) {
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setTextSize(1);
        tft.setCursor(40, 140);
        tft.print("Scanning for devices...");
        return;
    }

    uint32_t now = millis();
    int y = 74;
    int visibleIdx = 0;
    int drawn = 0;
    int skipped = 0;

    for (int i = 0; i < deviceCount && drawn < BSNIFF_MAX_VISIBLE; i++) {
        BleDevice* d = &devices[i];
        if (!passesFilter(d)) continue;

        // Pagination: skip items before listStartIndex
        if (skipped < listStartIndex) {
            skipped++;
            continue;
        }

        uint32_t age = now - d->lastSeen;

        // Color coding
        uint16_t rowColor;
        if (visibleIdx + listStartIndex == currentIndex) {
            rowColor = HALEHOUND_BRIGHT;           // Highlighted/selected
        } else if (age < 5000 && d->hasName) {
            rowColor = TFT_WHITE;                  // Recent + named
        } else if (age < 5000) {
            rowColor = HALEHOUND_MAGENTA;             // Recent
        } else if (d->companyId != 0xFFFF && lookupCompanyName(d->companyId) != nullptr) {
            rowColor = HALEHOUND_VIOLET;           // Known manufacturer type
        } else if (age > 30000) {
            rowColor = HALEHOUND_GUNMETAL;         // Stale
        } else {
            rowColor = HALEHOUND_MAGENTA;
        }

        // Highlight selected row background
        if (visibleIdx + listStartIndex == currentIndex) {
            tft.fillRect(0, y, SCREEN_WIDTH, BSNIFF_ITEM_HEIGHT - 2, HALEHOUND_DARK);
        }

        tft.setTextColor(rowColor);
        tft.setTextSize(1);

        // MAC (last 3 octets)
        char macStr[10];
        snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X",
                 d->mac[3], d->mac[4], d->mac[5]);
        tft.setCursor(5, y + 4);
        tft.print(macStr);

        // RSSI
        tft.setCursor(80, y + 4);
        tft.printf("%d", d->rssi);

        // Type (company name from ble_database.h)
        tft.setCursor(115, y + 4);
        tft.print(devDisplayLabel(d->companyId, d->hasName));

        // Vendor
        tft.setCursor(170, y + 4);
        tft.print(d->vendor);

        // Frame count indicator (small dot for active devices)
        if (d->frameCount > 5 && age < 10000) {
            tft.fillCircle(SCREEN_WIDTH - 5, y + 8, 2, HALEHOUND_HOTPINK);
        }

        y += BSNIFF_ITEM_HEIGHT;
        drawn++;
        visibleIdx++;
    }
}

static void drawStatsLine() {
    tft.fillRect(0, 273, SCREEN_WIDTH, 10, HALEHOUND_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_BLACK);

    int filtered = countFiltered();
    uint32_t elapsed = (millis() - scanStartTime) / 1000;
    uint32_t mins = elapsed / 60;
    uint32_t secs = elapsed % 60;

    tft.setCursor(5, 274);
    tft.printf("T:%d F:%d", deviceCount, filtered);

    tft.setTextColor(HALEHOUND_VIOLET, HALEHOUND_BLACK);
    tft.setCursor(160, 274);
    tft.printf("%02d:%02d", mins, secs);

    tft.fillRect(200, 274, 40, 8, HALEHOUND_BLACK);
    if (scanning) {
        tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_BLACK);
        tft.setCursor(210, 274);
        tft.print("LIVE");
    } else {
        tft.setTextColor(HALEHOUND_GUNMETAL, HALEHOUND_BLACK);
        tft.setCursor(200, 274);
        tft.print("PAUSE");
    }
}

static void drawButtonBar() {
    tft.fillRect(0, 283, SCREEN_WIDTH, 37, HALEHOUND_GUNMETAL);

    // BACK button (x=5-42)
    tft.fillRect(5, 288, 37, 25, HALEHOUND_DARK);
    tft.drawRect(5, 288, 37, 25, HALEHOUND_MAGENTA);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(8, 296);
    tft.print("BACK");

    // INFO button (x=47-82)
    uint16_t infoColor = (deviceCount > 0) ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL;
    tft.fillRect(47, 288, 35, 25, HALEHOUND_DARK);
    tft.drawRect(47, 288, 35, 25, infoColor);
    tft.setTextColor(infoColor);
    tft.setCursor(52, 296);
    tft.print("INFO");

    // PREV button (x=87-117)
    uint16_t prevColor = (listStartIndex > 0) ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL;
    tft.fillRect(87, 288, 30, 25, HALEHOUND_DARK);
    tft.drawRect(87, 288, 30, 25, prevColor);
    tft.setTextColor(prevColor);
    tft.setCursor(92, 296);
    tft.print("PRV");

    // Page indicator (x=120-160)
    int filtered = countFiltered();
    int totalPages = (filtered + BSNIFF_MAX_VISIBLE - 1) / BSNIFF_MAX_VISIBLE;
    if (totalPages < 1) totalPages = 1;
    int curPage = (listStartIndex / BSNIFF_MAX_VISIBLE) + 1;
    tft.fillRect(120, 288, 40, 25, HALEHOUND_DARK);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(127, 296);
    tft.printf("%d/%d", curPage, totalPages);

    // NEXT button (x=163-193)
    uint16_t nextColor = (listStartIndex + BSNIFF_MAX_VISIBLE < filtered) ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL;
    tft.fillRect(163, 288, 30, 25, HALEHOUND_DARK);
    tft.drawRect(163, 288, 30, 25, nextColor);
    tft.setTextColor(nextColor);
    tft.setCursor(168, 296);
    tft.print("NXT");

    // CLR button (x=198-233)
    tft.fillRect(198, 288, 35, 25, HALEHOUND_DARK);
    tft.drawRect(198, 288, 35, 25, HALEHOUND_HOTPINK);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(205, 296);
    tft.print("CLR");
}

static void drawFullUI() {
    drawIconBar();
    drawHeader();
    drawColumnHeaders();
    drawDeviceList();
    drawStatsLine();
    drawButtonBar();
}

// ═══════════════════════════════════════════════════════════════════════════
// DETAIL VIEW (popup overlay)
// ═══════════════════════════════════════════════════════════════════════════

static void showDeviceDetail(int idx) {
    // Find the actual device index through the filter
    int filtIdx = 0;
    int realIdx = -1;
    for (int i = 0; i < deviceCount; i++) {
        if (!passesFilter(&devices[i])) continue;
        if (filtIdx == idx) { realIdx = i; break; }
        filtIdx++;
    }
    if (realIdx < 0 || realIdx >= deviceCount) return;

    BleDevice* d = &devices[realIdx];
    detailView = true;

    // Draw overlay
    tft.fillRect(10, 40, tft.width() - 20, tft.height() - 80, HALEHOUND_BLACK);
    tft.drawRect(10, 40, tft.width() - 20, tft.height() - 80, HALEHOUND_HOTPINK);
    tft.drawRect(11, 41, tft.width() - 22, tft.height() - 82, HALEHOUND_VIOLET);

    int y = 52;
    tft.setTextSize(1);

    // Name
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("Name: ");
    tft.setTextColor(TFT_WHITE);
    tft.print(d->hasName ? d->name : "(none)");
    y += 16;

    // Full MAC
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("MAC: ");
    tft.setTextColor(HALEHOUND_MAGENTA);
    char fullMac[18];
    snprintf(fullMac, sizeof(fullMac), "%02X:%02X:%02X:%02X:%02X:%02X",
             d->mac[0], d->mac[1], d->mac[2], d->mac[3], d->mac[4], d->mac[5]);
    tft.print(fullMac);
    y += 16;

    // Random MAC flag
    if (d->randomMAC) {
        tft.setTextColor(HALEHOUND_VIOLET);
        tft.setCursor(18, y);
        tft.print("(Locally Administered / Random)");
        y += 14;
    }

    // Type
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("Type: ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print(devDisplayLabel(d->companyId, d->hasName));
    y += 16;

    // Vendor
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("Vendor: ");
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.print(d->vendor);
    y += 16;

    // RSSI current / min / max
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("RSSI: ");
    tft.setTextColor(TFT_WHITE);
    tft.printf("%d dBm", d->rssi);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.printf(" (%d/%d)", d->rssiMin, d->rssiMax);
    y += 16;

    // Frame count
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("Frames: ");
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.print(d->frameCount);
    y += 16;

    // First/Last seen
    uint32_t now = millis();
    uint32_t firstAge = (now - d->firstSeen) / 1000;
    uint32_t lastAge = (now - d->lastSeen) / 1000;

    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(18, y);
    tft.print("First: ");
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.printf("%ds ago", firstAge);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.print(" Last: ");
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.printf("%ds", lastAge);
    y += 16;

    // Manufacturer data hex dump
    if (d->mfgDataLen > 0) {
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setCursor(18, y);
        tft.print("MfgData: ");
        tft.setTextColor(HALEHOUND_VIOLET);
        for (int i = 0; i < d->mfgDataLen; i++) {
            tft.printf("%02X ", d->mfgData[i]);
        }
        y += 16;
    }

    // Close button
    y = 260;
    tft.fillRect(85, y, 70, 18, HALEHOUND_DARK);
    tft.drawRect(85, y, 70, 18, HALEHOUND_MAGENTA);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(100, y + 4);
    tft.print("CLOSE");
}

// ═══════════════════════════════════════════════════════════════════════════
// TOUCH HANDLING
// ═══════════════════════════════════════════════════════════════════════════

// Touch-release tracking — prevents held finger from firing multiple actions
static bool waitForRelease = false;

static void handleTouch() {
    static unsigned long lastTap = 0;

    uint16_t tx, ty;
    bool touching = getTouchPoint(&tx, &ty);

    // Wait for finger to lift after any view-changing action
    if (waitForRelease) {
        if (!touching) waitForRelease = false;
        return;
    }

    if (!touching) return;
    if (millis() - lastTap < 400) return;  // 400ms debounce — CYD touch needs firm timing
    lastTap = millis();

    // ── Detail view: ONLY close via CLOSE button or back icon ────────────
    if (detailView) {
        // CLOSE button (x=85-155, y=255-280)
        if (ty >= 255 && ty <= 280 && tx >= 80 && tx <= 160) {
            detailView = false;
            waitForRelease = true;
            drawFullUI();
            return;
        }
        // Back icon in icon bar (x=10-26, y=20-36)
        if (ty >= 20 && ty <= 36 && tx >= 10 && tx < 30) {
            detailView = false;
            waitForRelease = true;
            drawFullUI();
            return;
        }
        // All other touches in detail view are ignored
        return;
    }

    // ── Icon bar (y=20-36) ───────────────────────────────────────────────
    if (ty >= 20 && ty <= 36) {
        for (int i = 0; i < BSNIFF_ICON_NUM; i++) {
            if (tx >= bsniffIconX[i] && tx < bsniffIconX[i] + BSNIFF_ICON_SIZE + 10) {
                switch (i) {
                    case 0:  // Back
                        exitRequested = true;
                        waitForRelease = true;
                        return;
                    case 1:  // Scan toggle
                        if (scanning) {
                            scanning = false;
                            if (pBleScan) pBleScan->stop();
                        } else {
                            scanning = true;
                            if (pBleScan) pBleScan->start(5, scanCompleteCallback, false);
                        }
                        waitForRelease = true;
                        drawIconBar();
                        drawStatsLine();
                        return;
                    case 2:  // Filter left
                        currentFilter = (SniffFilter)((currentFilter + FILT_COUNT - 1) % FILT_COUNT);
                        listStartIndex = 0;
                        currentIndex = 0;
                        waitForRelease = true;
                        drawHeader();
                        drawDeviceList();
                        drawStatsLine();
                        drawButtonBar();
                        return;
                    case 3:  // Filter right
                        currentFilter = (SniffFilter)((currentFilter + 1) % FILT_COUNT);
                        listStartIndex = 0;
                        currentIndex = 0;
                        waitForRelease = true;
                        drawHeader();
                        drawDeviceList();
                        drawStatsLine();
                        drawButtonBar();
                        return;
                    case 4:  // Eye/detail
                        if (deviceCount > 0) {
                            showDeviceDetail(currentIndex);
                            waitForRelease = true;
                        }
                        return;
                    case 5:  // BLE pulse (indicator only — no action)
                        return;
                }
            }
        }
        return;
    }

    // ── Device list area (y=74-272): tap to select ───────────────────────
    if (ty >= 74 && ty < 273 && deviceCount > 0) {
        int tappedRow = (ty - 74) / BSNIFF_ITEM_HEIGHT;
        int newIdx = listStartIndex + tappedRow;
        int filtered = countFiltered();
        if (newIdx < filtered) {
            currentIndex = newIdx;
            waitForRelease = true;
            drawDeviceList();
        }
        return;
    }

    // ── Button bar (y=283-318) ───────────────────────────────────────────
    if (ty >= 283) {
        waitForRelease = true;
        if (tx >= 5 && tx < 42) {
            // BACK
            exitRequested = true;
        } else if (tx >= 47 && tx < 82) {
            // INFO
            if (deviceCount > 0) showDeviceDetail(currentIndex);
        } else if (tx >= 87 && tx < 117) {
            // PREV
            if (listStartIndex >= BSNIFF_MAX_VISIBLE) {
                listStartIndex -= BSNIFF_MAX_VISIBLE;
                currentIndex = listStartIndex;
                drawDeviceList();
                drawButtonBar();
            }
        } else if (tx >= 163 && tx < 193) {
            // NEXT
            int filtered = countFiltered();
            if (listStartIndex + BSNIFF_MAX_VISIBLE < filtered) {
                listStartIndex += BSNIFF_MAX_VISIBLE;
                currentIndex = listStartIndex;
                drawDeviceList();
                drawButtonBar();
            }
        } else if (tx >= 198 && tx < 233) {
            // CLR
            deviceCount = 0;
            currentIndex = 0;
            listStartIndex = 0;
            scanStartTime = millis();
            drawHeader();
            drawDeviceList();
            drawStatsLine();
            drawButtonBar();
            #if CYD_DEBUG
            Serial.println("[BSNIFF] Device list cleared");
            #endif
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SETUP / LOOP / CLEANUP
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    if (initialized) return;

    #if CYD_DEBUG
    Serial.println("[BSNIFF] Initializing BLE Sniffer...");
    #endif

    // Reset state
    deviceCount = 0;
    currentIndex = 0;
    listStartIndex = 0;
    currentFilter = FILT_ALL;
    exitRequested = false;
    detailView = false;
    waitForRelease = false;
    pendingReady = false;
    scanStartTime = millis();
    lastDisplayUpdate = 0;

    // Draw initial UI
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Tear down WiFi before BLE init — frees ~50KB heap
    WiFi.mode(WIFI_OFF);
    delay(50);

    // BLE init
    releaseClassicBtMemory();
    BLEDevice::init("");
    delay(150);  // Race condition fix — BLE controller needs time

    pBleScan = BLEDevice::getScan();
    if (!pBleScan) {
        #if CYD_DEBUG
        Serial.println("[BSNIFF] ERROR: getScan() returned NULL");
        #endif
        exitRequested = true;
        return;
    }

    pBleScan->setActiveScan(false);  // PASSIVE — no SCAN_REQ sent, stealth mode
    pBleScan->setInterval(100);      // Scan timing (wardriving pattern)
    pBleScan->setWindow(99);         // Near-continuous listening
    pBleScan->setAdvertisedDeviceCallbacks(&snifferCB, true);  // wantDuplicates = true

    scanning = true;
    initialized = true;

    drawFullUI();

    // Start continuous non-blocking scan
    pBleScan->start(5, scanCompleteCallback, false);

    #if CYD_DEBUG
    Serial.println("[BSNIFF] Passive scanning started");
    #endif
}

void loop() {
    if (!initialized) return;

    // Process pending device from BLE callback
    if (pendingReady) {
        addOrUpdateDevice(pendingMAC, pendingRSSI, pendingName,
                          pendingHasName, pendingMfgData, pendingMfgLen);
        pendingReady = false;
    }

    // Throttled display update (500ms)
    unsigned long now = millis();
    if (now - lastDisplayUpdate > 500 && !detailView) {
        drawHeader();
        drawDeviceList();
        drawStatsLine();
        drawButtonBar();
        lastDisplayUpdate = now;
    }

    // Touch handling — ALL navigation goes through handleTouch()
    // DO NOT use buttonPressed() — CYD touch zones (BTN_BACK=x160-240 y0-60,
    // BTN_UP=x0-80 y0-60, BTN_SELECT=x80-160 y130-190) overlap our icon bar
    // and device list, causing phantom exits and misfires
    handleTouch();

    // Physical BOOT button — uses IS_BOOT_PRESSED() macro (returns false on E32R28T
    // where GPIO0 is permanently LOW due to CC1101 E07 PA module)
    static unsigned long lastBootPress = 0;
    if (IS_BOOT_PRESSED() && millis() - lastBootPress > 500) {
        lastBootPress = millis();
        if (detailView) {
            detailView = false;
            waitForRelease = true;
            drawFullUI();
        } else {
            exitRequested = true;
        }
    }
}

bool isExitRequested() { return exitRequested; }

void cleanup() {
    if (pBleScan) {
        if (scanning) pBleScan->stop();
        pBleScan->setAdvertisedDeviceCallbacks(nullptr, false);  // Deregister callback so BleScan gets clean scan object
    }
    scanning = false;
    BLEDevice::deinit(false);  // MUST be false — deinit(true) bug never resets initialized flag
    pBleScan = nullptr;
    initialized = false;
    exitRequested = false;
    detailView = false;
    waitForRelease = false;
    pendingReady = false;

    // Restore WiFi for other modules
    WiFi.mode(WIFI_STA);

    #if CYD_DEBUG
    Serial.println("[BSNIFF] Cleanup complete — deinit(false)");
    #endif
}

}  // namespace BleSniffer
