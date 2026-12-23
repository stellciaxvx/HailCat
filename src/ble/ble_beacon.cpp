// ===========================================================================
// HailCat BleBeacon - split out of bluetooth_attacks.cpp (Stage 3, Part C).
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
// BLE BEACON - iBeacon / Eddystone Beacon Transmitter
// Standards-compliant beacon broadcasting for testing beacon-aware apps,
// geo-fencing systems, and proximity detection.
// Uses same proven ESP-IDF raw advertising API as BleSpoofer.
// Created: 2026-02-14
// ═══════════════════════════════════════════════════════════════════════════

namespace BleBeacon {

// ═══════════════════════════════════════════════════════════════════════════
// BEACON MODES
// ═══════════════════════════════════════════════════════════════════════════

enum BeaconMode {
    BCN_RANDOM_IBEACON = 0,
    BCN_APPLE_STORE,
    BCN_STARBUCKS,
    BCN_EDDYSTONE_URL,
    BCN_EDDYSTONE_UID,
    BCN_GEO_FENCE,
    BCN_MODE_COUNT  // 6
};

static const char* BCN_MODE_NAMES[] = {
    "RANDOM iBEACON",
    "APPLE STORE",
    "STARBUCKS",
    "EDDYSTONE URL",
    "EDDYSTONE UID",
    "GEO-FENCE"
};

// ═══════════════════════════════════════════════════════════════════════════
// iBEACON PRESETS
// iBeacon format: Flags(3) + Mfr(0xFF) + Apple(4C00) + type(0215) +
//                 UUID(16) + Major(2) + Minor(2) + TX Power(1)
// ═══════════════════════════════════════════════════════════════════════════

// Apple Store iBeacon UUID: E2C56DB5-DFFB-48D2-B060-D0F5A71096E0
static const uint8_t UUID_APPLE_STORE[16] = {
    0xE2, 0xC5, 0x6D, 0xB5, 0xDF, 0xFB, 0x48, 0xD2,
    0xB0, 0x60, 0xD0, 0xF5, 0xA7, 0x10, 0x96, 0xE0
};

// Starbucks retail beacon UUID: 2F234454-CF6D-4A0F-ADF2-F4911BA9FFA6
static const uint8_t UUID_STARBUCKS[16] = {
    0x2F, 0x23, 0x44, 0x54, 0xCF, 0x6D, 0x4A, 0x0F,
    0xAD, 0xF2, 0xF4, 0x91, 0x1B, 0xA9, 0xFF, 0xA6
};

// Target retail beacon UUID: AA6062F0-98CA-4211-8EC4-3D0B20EA9616
static const uint8_t UUID_TARGET[16] = {
    0xAA, 0x60, 0x62, 0xF0, 0x98, 0xCA, 0x42, 0x11,
    0x8E, 0xC4, 0x3D, 0x0B, 0x20, 0xEA, 0x96, 0x16
};

// Walmart retail beacon UUID: 74278BDA-B644-4520-8F0C-720EAF059935
static const uint8_t UUID_WALMART[16] = {
    0x74, 0x27, 0x8B, 0xDA, 0xB6, 0x44, 0x45, 0x20,
    0x8F, 0x0C, 0x72, 0x0E, 0xAF, 0x05, 0x99, 0x35
};

// Macy's retail beacon UUID: B9407F30-F5F8-466E-AFF9-25556B57FE6D (Estimote)
static const uint8_t UUID_MACYS[16] = {
    0xB9, 0x40, 0x7F, 0x30, 0xF5, 0xF8, 0x46, 0x6E,
    0xAF, 0xF9, 0x25, 0x55, 0x6B, 0x57, 0xFE, 0x6D
};

// Geo-fence preset table
#define GEO_FENCE_PRESET_COUNT 5
static const uint8_t* GEO_FENCE_UUIDS[GEO_FENCE_PRESET_COUNT] = {
    UUID_APPLE_STORE, UUID_STARBUCKS, UUID_TARGET, UUID_WALMART, UUID_MACYS
};
static const char* GEO_FENCE_NAMES[GEO_FENCE_PRESET_COUNT] = {
    "AppleStore", "Starbucks", "Target", "Walmart", "Macys"
};

// Eddystone URL preset
static const char* EDDYSTONE_URL_PRESET = "google.com";

// ═══════════════════════════════════════════════════════════════════════════
// STATE VARIABLES
// ═══════════════════════════════════════════════════════════════════════════

static bool initialized = false;
static volatile bool beaconing = false;
static bool exitRequested = false;
static volatile int currentMode = BCN_RANDOM_IBEACON;

static volatile uint32_t packetCount = 0;
static volatile uint32_t rateWindowCount = 0;
static volatile uint16_t currentRate = 0;
static volatile int geoFenceStep = 0;

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE TASK MANAGEMENT
// Core 0: BLE broadcast engine (doBroadcast loop)
// Core 1: Display + touch (Arduino main loop)
// ═══════════════════════════════════════════════════════════════════════════

static TaskHandle_t bcnTaskHandle = NULL;
static volatile bool bcnTaskRunning = false;

// ═══════════════════════════════════════════════════════════════════════════
// SCROLLING LOG
// ═══════════════════════════════════════════════════════════════════════════

#define BCN_LOG_MAX_LINES 8
#define BCN_LOG_LINE_HEIGHT 13
#define BCN_LOG_START_Y SCALE_Y(115)
#define BCN_LOG_END_Y (SCREEN_HEIGHT - 90)

static char bcnLogLines[BCN_LOG_MAX_LINES][42];
static uint16_t bcnLogColors[BCN_LOG_MAX_LINES];
static volatile int bcnLogCount = 0;
static volatile bool bcnLogDirty = false;  // Core 0 sets via bcnAddLog, Core 1 reads in bcnDrawLog

static unsigned long lastDisplayUpdate = 0;

// ═══════════════════════════════════════════════════════════════════════════
// RAW ESP-IDF ADVERTISING PARAMS (same proven pattern as BleSpoofer)
// ADV_TYPE_NONCONN_IND = non-connectable undirected (beacon standard)
// BLE_ADDR_TYPE_RANDOM = random MAC per broadcast
// 0xA0 interval = 100ms = standard iBeacon rate
// ═══════════════════════════════════════════════════════════════════════════

static esp_ble_adv_params_t bcnAdvParams = {
    .adv_int_min = 0xA0,
    .adv_int_max = 0xA0,
    .adv_type = ADV_TYPE_NONCONN_IND,
    .own_addr_type = BLE_ADDR_TYPE_RANDOM,
    .channel_map = ADV_CHNL_ALL,
    .adv_filter_policy = ADV_FILTER_ALLOW_SCAN_ANY_CON_ANY,
};

// ═══════════════════════════════════════════════════════════════════════════
// ICON BAR - 4 icons: Back | Toggle | PrevMode | NextMode
// ═══════════════════════════════════════════════════════════════════════════

#define BCN_ICON_SIZE 16
#define BCN_ICON_NUM 4

static const int bcnIconX[BCN_ICON_NUM] = {10, 70, 140, 200};
static const unsigned char* bcnIcons[BCN_ICON_NUM] = {
    bitmap_icon_go_back,           // 0: Back/Exit
    bitmap_icon_start,             // 1: Toggle beacon ON/OFF
    bitmap_icon_LEFT,              // 2: Previous mode
    bitmap_icon_RIGHT              // 3: Next mode
};

// ═══════════════════════════════════════════════════════════════════════════
// LOG FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

static void bcnAddLog(const char* text, uint16_t color) {
    if (bcnLogCount >= BCN_LOG_MAX_LINES) {
        memmove(bcnLogLines[0], bcnLogLines[1], (BCN_LOG_MAX_LINES - 1) * sizeof(bcnLogLines[0]));
        memmove(bcnLogColors, bcnLogColors + 1, (BCN_LOG_MAX_LINES - 1) * sizeof(uint16_t));
        bcnLogCount = BCN_LOG_MAX_LINES - 1;
    }
    strncpy(bcnLogLines[bcnLogCount], text, sizeof(bcnLogLines[0]) - 1);
    bcnLogLines[bcnLogCount][sizeof(bcnLogLines[0]) - 1] = '\0';
    bcnLogColors[bcnLogCount] = color;
    bcnLogCount++;
    bcnLogDirty = true;
}

static void bcnDrawLog() {
    if (!bcnLogDirty) return;
    bcnLogDirty = false;

    tft.fillRect(0, BCN_LOG_START_Y, SCREEN_WIDTH, BCN_LOG_END_Y - BCN_LOG_START_Y, TFT_BLACK);

    tft.setTextSize(1);
    for (int i = 0; i < bcnLogCount; i++) {
        tft.setTextColor(bcnLogColors[i], TFT_BLACK);
        tft.setCursor(3, BCN_LOG_START_Y + i * BCN_LOG_LINE_HEIGHT);
        tft.print(bcnLogLines[i]);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING
// ═══════════════════════════════════════════════════════════════════════════

static void bcnDrawIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < BCN_ICON_NUM; i++) {
        uint16_t color = HALEHOUND_MAGENTA;
        if (i == 1 && beaconing) color = HALEHOUND_HOTPINK;
        tft.drawBitmap(bcnIconX[i], ICON_BAR_Y, bcnIcons[i], BCN_ICON_SIZE, BCN_ICON_SIZE, color);
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

static void bcnDrawHeader() {
    tft.fillRect(0, 40, SCREEN_WIDTH, SCALE_Y(112) - 40, TFT_BLACK);

    // Title — StellaMystica with glitch effect
    drawGlitchText(SCALE_Y(60), "BLE BEACON", fontStatus());

    // Status
    tft.setTextSize(1);
    if (beaconing) {
        tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
        tft.setCursor(78, SCALE_Y(68));
        tft.print(">> BEACONING <<");
    } else {
        tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
        tft.setCursor(95, SCALE_Y(68));
        tft.print("- IDLE -");
    }

    // Mode in framed bar
    tft.drawRoundRect(5, SCALE_Y(82), GRAPH_PADDED_W, 16, 3, HALEHOUND_VIOLET);
    tft.drawRoundRect(6, SCALE_Y(83), GRAPH_PADDED_W - 2, 14, 2, HALEHOUND_GUNMETAL);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(10, SCALE_Y(86));
    tft.printf(" %s", BCN_MODE_NAMES[currentMode]);

    // Packet count on right side
    if (packetCount > 0) {
        char cntBuf[14];
        snprintf(cntBuf, sizeof(cntBuf), "%lu pkt", packetCount);
        tft.setCursor(170, SCALE_Y(86));
        tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
        tft.print(cntBuf);
    }

    tft.drawLine(0, SCALE_Y(100), SCREEN_WIDTH, SCALE_Y(100), HALEHOUND_HOTPINK);

    // Rate display bar
    tft.fillRect(0, SCALE_Y(102), SCREEN_WIDTH, 12, TFT_BLACK);
    tft.setTextColor(beaconing ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setCursor(5, SCALE_Y(103));
    tft.printf("Rate: %d bcn/s", currentRate);

    if (beaconing) {
        // Animated gradient pulse: cyan → hot pink → cyan
        int phase = (millis() / 100) % 16;
        float ratio = (phase < 8) ? (phase / 7.0f) : ((16 - phase) / 8.0f);
        uint8_t r = (uint8_t)(ratio * 255);
        uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
        uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
        tft.drawBitmap(220, SCALE_Y(102), bitmap_icon_signal, 16, 16, tft.color565(r, g, b));
    }
}

// Lightweight rate-only update — no fillRect clear on title/mode areas
// Called in 100ms display loop instead of full bcnDrawHeader()
static void bcnDrawRate() {
    // Rate display bar only (Y=102-114)
    tft.fillRect(0, SCALE_Y(102), 215, 12, TFT_BLACK);
    tft.setTextColor(beaconing ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setCursor(5, SCALE_Y(103));
    tft.printf("Rate: %d bcn/s", currentRate);

    // Packet count in mode bar (right side, Y=86)
    if (packetCount > 0) {
        tft.fillRect(165, SCALE_Y(84), 70, 12, TFT_BLACK);
        char cntBuf[14];
        snprintf(cntBuf, sizeof(cntBuf), "%lu pkt", packetCount);
        tft.setCursor(170, SCALE_Y(86));
        tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
        tft.print(cntBuf);
    }

    // Animated signal icon
    if (beaconing) {
        int phase = (millis() / 100) % 16;
        float ratio = (phase < 8) ? (phase / 7.0f) : ((16 - phase) / 8.0f);
        uint8_t r = (uint8_t)(ratio * 255);
        uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
        uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
        tft.drawBitmap(220, SCALE_Y(102), bitmap_icon_signal, 16, 16, tft.color565(r, g, b));
    }
}

static void bcnDrawCounter() {
    int counterY = SCREEN_HEIGHT - 88;
    tft.fillRect(0, counterY, SCREEN_WIDTH, 20, TFT_BLACK);

    // Gradient bar
    int barX = 10;
    int barY = counterY + 2;
    int barW = SCALE_W(140);
    int barH = 10;

    tft.drawRoundRect(barX - 1, barY - 1, barW + 2, barH + 2, 2, HALEHOUND_MAGENTA);
    tft.fillRoundRect(barX, barY, barW, barH, 1, HALEHOUND_DARK);

    float fillPct = (currentRate > 0) ? (float)currentRate / 12.0f : 0.0f;
    if (fillPct > 1.0f) fillPct = 1.0f;
    int fillW = (int)(fillPct * barW);
    if (fillW > 0) {
        for (int px = 0; px < fillW; px++) {
            float ratio = (float)px / (float)barW;
            // Cyan to hot pink gradient
            uint8_t r = (uint8_t)(ratio * 255);
            uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
            uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
            uint16_t c = tft.color565(r, g, b);
            tft.drawFastVLine(barX + px, barY + 1, barH - 2, c);
        }
    }

    // Count text
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_BRIGHT, TFT_BLACK);
    char cntBuf[12];
    snprintf(cntBuf, sizeof(cntBuf), "%lu", packetCount);
    tft.setCursor(barX + 4, barY + 1);
    tft.print(cntBuf);

    // Rate on right
    tft.setTextColor(beaconing ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setCursor(SCALE_X(160), counterY + 3);
    tft.printf("%d bcn/s", currentRate);
}

// Skull row at bottom (matches BleSpoofer pattern)
static int bcnSkullFrame = 0;
static const unsigned char* bcnSkulls[8] = {
    bitmap_icon_skull_wifi, bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_jammer, bitmap_icon_skull_subghz,
    bitmap_icon_skull_ir, bitmap_icon_skull_tools,
    bitmap_icon_skull_setting, bitmap_icon_skull_about
};

static void bcnDrawSkulls() {
    int skullY = SCREEN_HEIGHT - 48;
    int skullStartX = 10;
    int skullSpacing = (SCREEN_WIDTH - 20) / 8;

    for (int i = 0; i < 8; i++) {
        int x = skullStartX + (i * skullSpacing);
        tft.fillRect(x, skullY, 16, 16, TFT_BLACK);

        uint16_t color;
        if (beaconing) {
            int phase = (bcnSkullFrame + i) % 8;
            if (phase < 4) {
                float ratio = phase / 3.0f;
                uint8_t r = (uint8_t)(ratio * 255);
                uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
                uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
                color = tft.color565(r, g, b);
            } else {
                float ratio = (phase - 4) / 3.0f;
                uint8_t r = 255 - (uint8_t)(ratio * 255);
                uint8_t g = 28 + (uint8_t)(ratio * (207 - 28));
                uint8_t b = 82 + (uint8_t)(ratio * (255 - 82));
                color = tft.color565(r, g, b);
            }
        } else {
            color = HALEHOUND_GUNMETAL;
        }

        tft.drawBitmap(x, skullY, bcnSkulls[i], 16, 16, color);
    }

    // TX/OFF label
    tft.fillRect(skullStartX + (8 * skullSpacing), skullY, 50, 16, TFT_BLACK);
    tft.setTextColor(beaconing ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(skullStartX + (8 * skullSpacing) + 5, skullY + 4);
    tft.print(beaconing ? "TX!" : "OFF");

    bcnSkullFrame++;
}

// ═══════════════════════════════════════════════════════════════════════════
// PACKET BUILDERS
// ═══════════════════════════════════════════════════════════════════════════

// Build standard 30-byte iBeacon advertisement payload
// Returns total packet length (always 30)
static int buildIBeaconPacket(uint8_t* buf, const uint8_t* uuid, uint16_t major, uint16_t minor, int8_t txPower) {
    int i = 0;
    // Flags AD structure
    buf[i++] = 0x02;  // Length
    buf[i++] = 0x01;  // Flags type
    buf[i++] = 0x06;  // General Discoverable + BR/EDR Not Supported
    // Manufacturer Specific Data
    buf[i++] = 0x1A;  // AD Length = 26 bytes follow
    buf[i++] = 0xFF;  // Manufacturer Specific Data type
    buf[i++] = 0x4C;  // Apple Inc (low byte)
    buf[i++] = 0x00;  // Apple Inc (high byte)
    buf[i++] = 0x02;  // iBeacon type
    buf[i++] = 0x15;  // iBeacon data length (21 bytes)
    // UUID (16 bytes)
    memcpy(&buf[i], uuid, 16);
    i += 16;
    // Major (big-endian)
    buf[i++] = (major >> 8) & 0xFF;
    buf[i++] = major & 0xFF;
    // Minor (big-endian)
    buf[i++] = (minor >> 8) & 0xFF;
    buf[i++] = minor & 0xFF;
    // TX Power (calibrated at 1m)
    buf[i++] = (uint8_t)txPower;
    return i;  // 30
}

// Build Eddystone-URL advertisement payload
// Returns total packet length
static int buildEddystoneURL(uint8_t* buf, const char* url) {
    int i = 0;
    // Flags AD structure
    buf[i++] = 0x02;  // Length
    buf[i++] = 0x01;  // Flags type
    buf[i++] = 0x06;  // General Discoverable + BR/EDR Not Supported
    // Complete 16-bit Service UUID (Eddystone 0xFEAA)
    buf[i++] = 0x03;  // Length
    buf[i++] = 0x03;  // Complete 16-bit UUID list type
    buf[i++] = 0xAA;  // 0xFEAA little-endian low
    buf[i++] = 0xFE;  // 0xFEAA little-endian high
    // Service Data start — length filled at end
    int svcLenPos = i;
    buf[i++] = 0x00;  // Placeholder for service data length
    buf[i++] = 0x16;  // Service Data type
    buf[i++] = 0xAA;  // 0xFEAA little-endian low
    buf[i++] = 0xFE;  // 0xFEAA little-endian high
    // Eddystone-URL frame
    buf[i++] = 0x10;  // Frame type: URL
    buf[i++] = 0xF4;  // TX Power at 0m (-12 dBm typical)
    // URL scheme prefix
    buf[i++] = 0x01;  // "https://www."
    // Encode URL (with .com expansion code per Eddystone spec)
    int urlLen = strlen(url);
    if (urlLen > 17) urlLen = 17;  // Max URL bytes in BLE adv
    for (int u = 0; u < urlLen; u++) {
        // Encode .com as 0x00 per Eddystone spec
        if (u + 3 < urlLen && url[u] == '.' && url[u+1] == 'c' && url[u+2] == 'o' && url[u+3] == 'm') {
            buf[i++] = 0x00;  // .com expansion code
            u += 3;  // Skip past ".com"
        } else {
            buf[i++] = (uint8_t)url[u];
        }
    }
    // Fill in service data length (everything after the length byte)
    buf[svcLenPos] = (uint8_t)(i - svcLenPos - 1);
    return i;
}

// Build Eddystone-UID advertisement payload
// Returns total packet length
static int buildEddystoneUID(uint8_t* buf, const uint8_t* ns, const uint8_t* instance) {
    int i = 0;
    // Flags AD structure
    buf[i++] = 0x02;
    buf[i++] = 0x01;
    buf[i++] = 0x06;
    // Complete 16-bit Service UUID (Eddystone 0xFEAA)
    buf[i++] = 0x03;
    buf[i++] = 0x03;
    buf[i++] = 0xAA;
    buf[i++] = 0xFE;
    // Service Data
    buf[i++] = 0x15;  // Length: 21 bytes follow
    buf[i++] = 0x16;  // Service Data type
    buf[i++] = 0xAA;  // 0xFEAA
    buf[i++] = 0xFE;
    // Eddystone-UID frame
    buf[i++] = 0x00;  // Frame type: UID
    buf[i++] = 0xF4;  // TX Power at 0m
    // Namespace (10 bytes)
    memcpy(&buf[i], ns, 10);
    i += 10;
    // Instance (6 bytes)
    memcpy(&buf[i], instance, 6);
    i += 6;
    // Reserved (2 bytes, must be 0x00)
    buf[i++] = 0x00;
    buf[i++] = 0x00;
    return i;  // 25
}

// ═══════════════════════════════════════════════════════════════════════════
// BROADCAST ENGINE
// ═══════════════════════════════════════════════════════════════════════════

static void doBroadcast() {
    // Stop any current advertising
    esp_ble_gap_stop_advertising();

    // Generate random BLE MAC address
    esp_bd_addr_t addr;
    esp_fill_random(addr, 6);
    addr[0] |= 0xC0;  // BLE random static address type

    esp_ble_gap_set_rand_addr(addr);

    // Build packet based on current mode
    uint8_t pkt[31];
    int pktLen = 0;
    char logBuf[42];

    switch (currentMode) {
        case BCN_RANDOM_IBEACON: {
            // Random UUID, Major, Minor each cycle
            uint8_t randUUID[16];
            esp_fill_random(randUUID, 16);
            uint16_t major = (uint16_t)random(0xFFFF);
            uint16_t minor = (uint16_t)random(0xFFFF);
            pktLen = buildIBeaconPacket(pkt, randUUID, major, minor, -59);
            snprintf(logBuf, sizeof(logBuf), "[+] iBeacon %04X:%04X", major, minor);
            break;
        }
        case BCN_APPLE_STORE: {
            uint16_t major = 1 + (uint16_t)random(50);  // Store section
            uint16_t minor = 1 + (uint16_t)random(200);  // Fixture
            pktLen = buildIBeaconPacket(pkt, UUID_APPLE_STORE, major, minor, -59);
            snprintf(logBuf, sizeof(logBuf), "[+] Apple %d:%d", major, minor);
            break;
        }
        case BCN_STARBUCKS: {
            uint16_t major = 100 + (uint16_t)random(900);
            uint16_t minor = 1 + (uint16_t)random(50);
            pktLen = buildIBeaconPacket(pkt, UUID_STARBUCKS, major, minor, -59);
            snprintf(logBuf, sizeof(logBuf), "[+] Starbucks %d:%d", major, minor);
            break;
        }
        case BCN_EDDYSTONE_URL: {
            pktLen = buildEddystoneURL(pkt, EDDYSTONE_URL_PRESET);
            snprintf(logBuf, sizeof(logBuf), "[+] Eddy-URL: %s", EDDYSTONE_URL_PRESET);
            break;
        }
        case BCN_EDDYSTONE_UID: {
            uint8_t ns[10];
            uint8_t instance[6];
            esp_fill_random(ns, 10);
            esp_fill_random(instance, 6);
            pktLen = buildEddystoneUID(pkt, ns, instance);
            snprintf(logBuf, sizeof(logBuf), "[+] Eddy-UID %02X%02X:%02X%02X",
                     ns[0], ns[1], instance[0], instance[1]);
            break;
        }
        case BCN_GEO_FENCE: {
            // Cycle through all retail presets rapidly
            int presetIdx = geoFenceStep % GEO_FENCE_PRESET_COUNT;
            uint16_t major = 1 + (uint16_t)random(500);
            uint16_t minor = 1 + (uint16_t)random(500);
            pktLen = buildIBeaconPacket(pkt, GEO_FENCE_UUIDS[presetIdx], major, minor, -59);
            snprintf(logBuf, sizeof(logBuf), "[+] GeoF %s %d:%d",
                     GEO_FENCE_NAMES[presetIdx], major, minor);
            geoFenceStep++;
            break;
        }
        default:
            return;
    }

    // Set raw advertising data via ESP-IDF
    esp_ble_gap_config_adv_data_raw(pkt, pktLen);
    delay(1);

    // Start advertising
    esp_ble_gap_start_advertising(&bcnAdvParams);
    delay(20);
    esp_ble_gap_stop_advertising();

    // Update counters
    packetCount++;
    rateWindowCount++;

    // Serial debug for first 5 packets
    if (packetCount <= 5) {
        Serial.printf("[BEACON] TX #%lu mode=%d len=%d addr=%02X:%02X:%02X\n",
            packetCount, currentMode, pktLen, addr[0], addr[1], addr[2]);
    }

    bcnAddLog(logBuf, HALEHOUND_VIOLET);
}

// ═══════════════════════════════════════════════════════════════════════════
// CORE 0 BROADCAST TASK — Runs doBroadcast() as fast as BLE allows
// BLE advertising has inherent ~21ms per cycle (delay(1) + delay(20))
// ═══════════════════════════════════════════════════════════════════════════

static void bcnTxTask(void* param) {
    bcnTaskRunning = true;
    unsigned long rateStart = millis();

    while (beaconing) {
        // Heap safety — BLEAdvertisementData allocates std::string on heap
        if (esp_get_free_heap_size() < 8192) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        doBroadcast();  // Increments packetCount and rateWindowCount

        // Update rate counter every second
        unsigned long now = millis();
        if (now - rateStart >= 1000) {
            currentRate = (uint16_t)rateWindowCount;
            rateWindowCount = 0;
            rateStart = now;
        }

        // Yield — delay(20) in doBroadcast already yields, but belt and suspenders
        vTaskDelay(1);
    }

    bcnTaskRunning = false;
    vTaskDelete(NULL);
}

static void startBcnTask() {
    if (bcnTaskHandle != NULL) return;
    xTaskCreatePinnedToCore(bcnTxTask, "bleBeacon", 8192, NULL, 1, &bcnTaskHandle, 0);
}

static void stopBcnTask() {
    beaconing = false;
    if (bcnTaskHandle == NULL) return;

    // Wait for task to finish (500ms timeout)
    unsigned long start = millis();
    while (bcnTaskRunning && (millis() - start < 500)) {
        delay(10);
    }

    // Force kill if task didn't exit cleanly
    if (bcnTaskRunning) {
        vTaskDelete(bcnTaskHandle);
    }

    bcnTaskHandle = NULL;
    bcnTaskRunning = false;

    // Stop any lingering advertising
    esp_ble_gap_stop_advertising();
}

// ═══════════════════════════════════════════════════════════════════════════
// CONTROL FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

static void startBeacon() {
    beaconing = true;
    rateWindowCount = 0;
    bcnAddLog("[!] BEACON STARTED", HALEHOUND_HOTPINK);
    bcnDrawIconBar();
    bcnDrawHeader();
    bcnDrawLog();

    startBcnTask();  // Launch Core 0 broadcast engine

    #if CYD_DEBUG
    Serial.printf("[BEACON] Started - Mode: %s (Core 0)\n", BCN_MODE_NAMES[currentMode]);
    #endif
}

static void stopBeacon() {
    stopBcnTask();  // Stop Core 0 task first
    bcnAddLog("[!] BEACON STOPPED", HALEHOUND_HOTPINK);
    bcnDrawIconBar();
    bcnDrawHeader();

    #if CYD_DEBUG
    Serial.println("[BEACON] Stopped");
    #endif
}

static void toggleBeacon() {
    if (beaconing) stopBeacon(); else startBeacon();
}

static void nextMode() {
    currentMode = (currentMode + 1) % BCN_MODE_COUNT;
    bcnDrawHeader();
    char buf[42];
    snprintf(buf, sizeof(buf), "[*] Mode: %s", BCN_MODE_NAMES[currentMode]);
    bcnAddLog(buf, HALEHOUND_HOTPINK);
}

static void prevMode() {
    currentMode = (currentMode - 1 + BCN_MODE_COUNT) % BCN_MODE_COUNT;
    bcnDrawHeader();
    char buf[42];
    snprintf(buf, sizeof(buf), "[*] Mode: %s", BCN_MODE_NAMES[currentMode]);
    bcnAddLog(buf, HALEHOUND_HOTPINK);
}

// ═══════════════════════════════════════════════════════════════════════════
// PUBLIC FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    if (initialized) return;

    #if CYD_DEBUG
    Serial.println("[BEACON] Initializing BLE Beacon...");
    #endif

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Kill WiFi — shares 2.4GHz radio with BLE
    // MUST use Arduino API to keep _esp_wifi_started flag in sync
    WiFi.mode(WIFI_OFF);
    delay(200);

    // Initialize BLE — wait for controller ready before TX power
    releaseClassicBtMemory();
    BLEDevice::init("HailCat");
    delay(150);  // BLE controller needs time to finish internal init

    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_P9);
    esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_ADV, ESP_PWR_LVL_P9);

    Serial.println("[BEACON] BLE stack initialized, max TX power set");

    // Reset state
    beaconing = false;
    exitRequested = false;
    packetCount = 0;
    currentRate = 0;
    rateWindowCount = 0;
    bcnLogCount = 0;
    bcnSkullFrame = 0;
    geoFenceStep = 0;
    currentMode = BCN_RANDOM_IBEACON;
    bcnTaskHandle = NULL;
    bcnTaskRunning = false;

    // Draw full UI
    bcnDrawIconBar();
    bcnDrawHeader();
    bcnDrawSkulls();
    bcnDrawCounter();

    bcnAddLog("[*] BLE Beacon ready", HALEHOUND_MAGENTA);
    char modeBuf[42];
    snprintf(modeBuf, sizeof(modeBuf), "[*] Mode: %s", BCN_MODE_NAMES[currentMode]);
    bcnAddLog(modeBuf, HALEHOUND_MAGENTA);
    bcnDrawLog();

    lastDisplayUpdate = millis();
    initialized = true;

    #if CYD_DEBUG
    Serial.println("[BEACON] Ready");
    #endif
}

void loop() {
    if (!initialized) return;

    touchButtonsUpdate();

    // ═══════════════════════════════════════════════════════════════════════
    // TOUCH HANDLING
    // Icons: Back=10, Toggle=70, PrevMode=140, NextMode=200
    // ═══════════════════════════════════════════════════════════════════════
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        // Icon bar area (y=20-40)
        if (ty >= 20 && ty <= 40) {
            waitForTouchRelease();

            // Back icon (x=10)
            if (tx >= 5 && tx <= 30) {
                if (beaconing) stopBeacon();
                exitRequested = true;
                return;
            }
            // Toggle icon (x=70)
            else if (tx >= 60 && tx <= 90) {
                toggleBeacon();
                return;
            }
            // Prev mode icon (x=140)
            else if (tx >= 130 && tx <= 160) {
                prevMode();
                return;
            }
            // Next mode icon (x=200)
            else if (tx >= 190 && tx <= 220) {
                nextMode();
                return;
            }
        }
    }

    // Hardware button fallback
    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        if (beaconing) stopBeacon();
        exitRequested = true;
        return;
    }

    // Button navigation
    if (buttonPressed(BTN_LEFT)) prevMode();
    if (buttonPressed(BTN_RIGHT)) nextMode();
    if (buttonPressed(BTN_SELECT)) toggleBeacon();

    // Broadcast engine runs on Core 0 (bcnTxTask)
    // Rate calculation also runs on Core 0

    // Feed the watchdog
    yield();

    // ═══════════════════════════════════════════════════════════════════════
    // DISPLAY UPDATE (~10fps)
    // ═══════════════════════════════════════════════════════════════════════
    if (millis() - lastDisplayUpdate >= 100) {
        bcnDrawSkulls();
        bcnDrawCounter();
        bcnDrawLog();
        bcnDrawRate();  // Lightweight — only rate + pkt count, no full header clear
        lastDisplayUpdate = millis();
    }
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    stopBcnTask();  // Stop Core 0 task before BLE teardown

    BLEDevice::deinit(false);  // false = library bug: deinit(true) never resets initialized flag

    initialized = false;
    exitRequested = false;
    bcnLogDirty = false;
    bcnLogCount = 0;

    #if CYD_DEBUG
    Serial.println("[BEACON] Cleanup complete");
    #endif
}

}  // namespace BleBeacon
