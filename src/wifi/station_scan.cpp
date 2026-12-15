// ===========================================================================
// HailCat StationScan - split out of wifi_attacks.cpp (Stage 4).
// Body is verbatim, including the namespace wrapper.
#include "wifi/wifi_common.h"
#include "wifi_attacks.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include "skull_bg.h"
#include "nuke_icon.h"
#include "wardriving.h"
#include "gps_module.h"
#include "spi_manager.h"
#include "portal_pages.h"
#include <SD.h>
#include <Preferences.h>
#include <arduinoFFT.h>
#include "esp_bt.h"

// ===========================================================================

// ═══════════════════════════════════════════════════════════════════════════
// STATION SCANNER IMPLEMENTATION
// Discovers WiFi clients/stations via Probe Request sniffing
// HaleHound station discovery implementation
// ═══════════════════════════════════════════════════════════════════════════

namespace StationScan {

// ═══════════════════════════════════════════════════════════════════════════
// CONFIGURATION
// ═══════════════════════════════════════════════════════════════════════════

#define MAX_STATIONS 50
#define MAX_VISIBLE ((SCREEN_HEIGHT - SCALE_Y(96)) / SCALE_H(22))
#define ITEM_HEIGHT SCALE_H(22)
#define STATION_TIMEOUT 60000   // 60s stale timeout
#define CHANNEL_HOP_MS 300      // 300ms per channel
#define MAX_CHANNEL 13

// Forward declarations
static void drawFullUI();
static void drawHeader();

// ═══════════════════════════════════════════════════════════════════════════
// DATA STRUCTURES
// ═══════════════════════════════════════════════════════════════════════════

struct Station {
    uint8_t mac[6];           // Full MAC address
    int8_t rssi;              // Signal strength
    char vendor[8];           // OUI vendor prefix
    uint32_t lastSeen;        // millis() timestamp
    uint16_t frameCount;      // Activity indicator
    bool selected;            // For deauth targeting
    // AP association info (from Data frame sniffing)
    uint8_t apBssid[6];       // Associated AP BSSID
    uint8_t apChannel;        // Channel AP is on
    bool associated;          // True if we've seen this client in Data frames
};

// ═══════════════════════════════════════════════════════════════════════════
// STATE VARIABLES
// ═══════════════════════════════════════════════════════════════════════════

static Station stations[MAX_STATIONS];
static int stationCount = 0;
static int currentIndex = 0;      // Selected row for highlight
static int listStartIndex = 0;    // Pagination offset

static bool scanning = false;
static bool initialized = false;
static bool exitRequested = false;

static int currentChannel = 1;
static uint32_t lastChannelHop = 0;

// Deauth handoff state
static bool deauthRequested = false;
static uint8_t selectedMACs[MAX_STATIONS][6];
static uint8_t selectedAPMACs[MAX_STATIONS][6];  // AP BSSID for each selected client
static uint8_t selectedChannels[MAX_STATIONS];   // Channel for each selected client
static int selectedCount = 0;

// Thread-safe capture queue (handles both Probe and Data frames)
static volatile bool newStationReady = false;
static uint8_t pendingMAC[6];
static int8_t pendingRSSI = 0;
static uint8_t pendingAPMAC[6];      // AP BSSID from Data frame
static uint8_t pendingAPChannel = 0;  // Channel from Data frame
static volatile bool pendingHasAP = false;  // True if this is from Data frame

// ═══════════════════════════════════════════════════════════════════════════
// OUI VENDOR LOOKUP (Top manufacturers - PROGMEM optimized)
// ═══════════════════════════════════════════════════════════════════════════

static const char* lookupVendor(uint8_t* mac) {
    // Check for randomized MAC first (locally administered bit set)
    // Modern iOS/Android use random MACs when probing
    if (mac[0] & 0x02) return "Random";

    // Apple
    if (mac[0] == 0x00 && mac[1] == 0x1C && mac[2] == 0xB3) return "Apple";
    if (mac[0] == 0xF0 && mac[1] == 0x18 && mac[2] == 0x98) return "Apple";
    if (mac[0] == 0x3C && mac[1] == 0x06 && mac[2] == 0x30) return "Apple";
    if (mac[0] == 0xA4 && mac[1] == 0x83 && mac[2] == 0xE7) return "Apple";
    if (mac[0] == 0x14 && mac[1] == 0x98 && mac[2] == 0x77) return "Apple";
    if (mac[0] == 0x80 && mac[1] == 0xE6 && mac[2] == 0x50) return "Apple";
    // Samsung
    if (mac[0] == 0x00 && mac[1] == 0x26 && mac[2] == 0x37) return "Samsung";
    if (mac[0] == 0xE4 && mac[1] == 0x7C && mac[2] == 0xF9) return "Samsung";
    if (mac[0] == 0x94 && mac[1] == 0x35 && mac[2] == 0x0A) return "Samsung";
    if (mac[0] == 0x8C && mac[1] == 0x71 && mac[2] == 0xF8) return "Samsung";
    // Google/Pixel
    if (mac[0] == 0x94 && mac[1] == 0xEB && mac[2] == 0x2C) return "Google";
    if (mac[0] == 0x3C && mac[1] == 0x28 && mac[2] == 0x6D) return "Google";
    if (mac[0] == 0xF4 && mac[1] == 0xF5 && mac[2] == 0xE8) return "Google";
    // Intel
    if (mac[0] == 0x00 && mac[1] == 0x1E && mac[2] == 0x64) return "Intel";
    if (mac[0] == 0x8C && mac[1] == 0x8D && mac[2] == 0x28) return "Intel";
    if (mac[0] == 0x48 && mac[1] == 0x51 && mac[2] == 0xB7) return "Intel";
    // Espressif (ESP32/ESP8266)
    if (mac[0] == 0x24 && mac[1] == 0x6F && mac[2] == 0x28) return "Esprsf";
    if (mac[0] == 0xA4 && mac[1] == 0xCF && mac[2] == 0x12) return "Esprsf";
    if (mac[0] == 0x30 && mac[1] == 0xAE && mac[2] == 0xA4) return "Esprsf";
    if (mac[0] == 0xAC && mac[1] == 0x67 && mac[2] == 0xB2) return "Esprsf";
    if (mac[0] == 0xA4 && mac[1] == 0xE5 && mac[2] == 0x7C) return "Esprsf";
    // Raspberry Pi
    if (mac[0] == 0xB8 && mac[1] == 0x27 && mac[2] == 0xEB) return "RasPi";
    if (mac[0] == 0xDC && mac[1] == 0xA6 && mac[2] == 0x32) return "RasPi";
    if (mac[0] == 0xE4 && mac[1] == 0x5F && mac[2] == 0x01) return "RasPi";
    // Amazon
    if (mac[0] == 0x74 && mac[1] == 0xC2 && mac[2] == 0x46) return "Amazon";
    if (mac[0] == 0xF0 && mac[1] == 0x27 && mac[2] == 0x2D) return "Amazon";
    if (mac[0] == 0x44 && mac[1] == 0x65 && mac[2] == 0x0D) return "Amazon";
    // Huawei
    if (mac[0] == 0x48 && mac[1] == 0x46 && mac[2] == 0xFB) return "Huawei";
    if (mac[0] == 0x00 && mac[1] == 0x9A && mac[2] == 0xCD) return "Huawei";
    // OnePlus
    if (mac[0] == 0x94 && mac[1] == 0x65 && mac[2] == 0x2D) return "OnePlus";
    if (mac[0] == 0xC0 && mac[1] == 0xEE && mac[2] == 0xFB) return "OnePlus";
    // Xiaomi
    if (mac[0] == 0x64 && mac[1] == 0xCC && mac[2] == 0x2E) return "Xiaomi";
    if (mac[0] == 0x78 && mac[1] == 0x02 && mac[2] == 0xF8) return "Xiaomi";
    // TP-Link
    if (mac[0] == 0x50 && mac[1] == 0xC7 && mac[2] == 0xBF) return "TP-Link";
    if (mac[0] == 0xEC && mac[1] == 0x08 && mac[2] == 0x6B) return "TP-Link";
    // Realtek (many wifi adapters)
    if (mac[0] == 0x00 && mac[1] == 0xE0 && mac[2] == 0x4C) return "Realtek";
    if (mac[0] == 0x48 && mac[1] == 0x5D && mac[2] == 0x60) return "Realtek";
    // Microsoft (Surface, Xbox)
    if (mac[0] == 0x28 && mac[1] == 0x18 && mac[2] == 0x78) return "Msft";
    if (mac[0] == 0x7C && mac[1] == 0x1E && mac[2] == 0x52) return "Msft";
    // Sony (PlayStation)
    if (mac[0] == 0x00 && mac[1] == 0x04 && mac[2] == 0x1F) return "Sony";
    if (mac[0] == 0xFC && mac[1] == 0x0F && mac[2] == 0xE6) return "Sony";
    // Default - unknown real MAC
    return "???";
}

// ═══════════════════════════════════════════════════════════════════════════
// STATION TRACKING
// ═══════════════════════════════════════════════════════════════════════════

static int findStation(uint8_t* mac) {
    for (int i = 0; i < stationCount; i++) {
        if (memcmp(stations[i].mac, mac, 6) == 0) {
            return i;
        }
    }
    return -1;
}

static void addOrUpdateStation(uint8_t* mac, int8_t rssi, uint8_t* apMac, uint8_t apChan, bool hasAP) {
    int idx = findStation(mac);

    if (idx >= 0) {
        // Update existing station
        stations[idx].rssi = rssi;
        stations[idx].lastSeen = millis();
        stations[idx].frameCount++;
        // Update AP info if we have it (Data frame)
        if (hasAP) {
            memcpy(stations[idx].apBssid, apMac, 6);
            stations[idx].apChannel = apChan;
            stations[idx].associated = true;
        }
    } else if (stationCount < MAX_STATIONS) {
        // Add new station
        memcpy(stations[stationCount].mac, mac, 6);
        stations[stationCount].rssi = rssi;
        strncpy(stations[stationCount].vendor, lookupVendor(mac), 7);
        stations[stationCount].vendor[7] = '\0';
        stations[stationCount].lastSeen = millis();
        stations[stationCount].frameCount = 1;
        stations[stationCount].selected = false;
        // Initialize AP info
        if (hasAP) {
            memcpy(stations[stationCount].apBssid, apMac, 6);
            stations[stationCount].apChannel = apChan;
            stations[stationCount].associated = true;
        } else {
            memset(stations[stationCount].apBssid, 0, 6);
            stations[stationCount].apChannel = 0;
            stations[stationCount].associated = false;
        }
        stationCount++;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// PROMISCUOUS MODE CALLBACK
// ═══════════════════════════════════════════════════════════════════════════

static void IRAM_ATTR snifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (!scanning) return;
    if (newStationReady) return;  // Queue full, skip

    wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
    uint8_t* payload = pkt->payload;
    int8_t rssi = pkt->rx_ctrl.rssi;
    uint8_t frameControl = payload[0];
    uint8_t frameType = frameControl & 0x0C;      // Type field (bits 2-3)
    uint8_t frameSubtype = frameControl >> 4;     // Subtype field (bits 4-7)

    // ═══════════════════════════════════════════════════════════════════════
    // MANAGEMENT FRAMES - Probe Requests (client searching)
    // ═══════════════════════════════════════════════════════════════════════
    if (type == WIFI_PKT_MGMT && frameType == 0x00 && frameSubtype == 0x04) {
        // Probe Request: Source MAC at offset 10, no AP info
        uint8_t* srcMac = payload + 10;

        // Skip broadcast/multicast MACs
        if (srcMac[0] & 0x01) return;

        memcpy(pendingMAC, srcMac, 6);
        pendingRSSI = rssi;
        pendingHasAP = false;
        newStationReady = true;
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // DATA FRAMES - Client talking to AP (has BSSID!)
    // ═══════════════════════════════════════════════════════════════════════
    if (type == WIFI_PKT_DATA && frameType == 0x08) {
        // Check ToDS/FromDS bits in Frame Control byte 1
        uint8_t flags = payload[1];
        bool toDS = flags & 0x01;
        bool fromDS = flags & 0x02;

        uint8_t* clientMac = NULL;
        uint8_t* bssid = NULL;

        if (toDS && !fromDS) {
            // Client -> AP: BSSID at offset 4, Source (client) at offset 10
            bssid = payload + 4;
            clientMac = payload + 10;
        } else if (!toDS && fromDS) {
            // AP -> Client: Destination (client) at offset 4, BSSID at offset 10
            clientMac = payload + 4;
            bssid = payload + 10;
        } else {
            // WDS or IBSS - skip
            return;
        }

        // Skip broadcast/multicast client MACs
        if (clientMac[0] & 0x01) return;

        memcpy(pendingMAC, clientMac, 6);
        memcpy(pendingAPMAC, bssid, 6);
        pendingAPChannel = pkt->rx_ctrl.channel;
        pendingRSSI = rssi;
        pendingHasAP = true;
        newStationReady = true;
        return;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// CHANNEL HOPPING
// ═══════════════════════════════════════════════════════════════════════════

static void channelHopIfNeeded() {
    if (millis() - lastChannelHop >= CHANNEL_HOP_MS) {
        currentChannel = (currentChannel % MAX_CHANNEL) + 1;
        esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
        lastChannelHop = millis();
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING
// ═══════════════════════════════════════════════════════════════════════════

static void drawIconBar() {
    // Icon bar background - HALEHOUND DARK
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_DARK);

    // Back icon at x=10
    tft.drawBitmap(10, ICON_BAR_Y, bitmap_icon_go_back, 16, 16, HALEHOUND_MAGENTA);

    // Title and count
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(SCALE_X(35), ICON_BAR_Y + 4);
    tft.print("STATIONS (");
    tft.print(stationCount);
    tft.print(")");

    // Channel indicator
    tft.setCursor(SCALE_X(150), ICON_BAR_Y + 4);
    tft.print("CH:");
    tft.print(currentChannel);

    // Scan indicator (power icon)
    uint16_t pwrColor = scanning ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL;
    tft.drawBitmap(SCALE_X(220), ICON_BAR_Y, bitmap_icon_led, 16, 16, pwrColor);

    // Separator
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

// Glitch title
static void drawHeader() {
    drawGlitchText(SCALE_Y(55), "STATIONS", &Nosifer_Regular10pt7b);
}

static void drawHeaders() {
    int hdrY = SCALE_Y(60);
    tft.fillRect(0, hdrY, SCREEN_WIDTH, SCALE_H(14), HALEHOUND_DARK);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(5, hdrY + 2);
    tft.print("SEL");
    tft.setCursor(SCALE_X(30), hdrY + 2);
    tft.print("CLIENT");
    tft.setCursor(SCALE_X(90), hdrY + 2);
    tft.print("dB");
    tft.setCursor(SCALE_X(115), hdrY + 2);
    tft.print("AP/VENDOR");
}

static void drawStationList() {
    // Clear list area
    int listY = SCALE_Y(74);
    int listH = SCALE_H(206);
    tft.fillRect(0, listY, SCREEN_WIDTH, listH, HALEHOUND_BLACK);

    if (stationCount == 0) {
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setCursor(SCALE_X(40), SCALE_Y(140));
        tft.print("Scanning for stations...");
        return;
    }

    uint32_t now = millis();
    int y = listY;
    int listEnd = SCALE_Y(275);
    int endIdx = min(listStartIndex + MAX_VISIBLE, stationCount);

    for (int i = listStartIndex; i < endIdx && y < listEnd; i++) {
        Station* s = &stations[i];
        uint32_t age = now - s->lastSeen;

        // Color based on state
        uint16_t rowColor;
        if (s->selected) {
            rowColor = HALEHOUND_HOTPINK;
        } else if (s->associated) {
            rowColor = HALEHOUND_BRIGHT;  // Has AP - most useful!
        } else if (age < 5000) {
            rowColor = HALEHOUND_MAGENTA;    // Recently active probe
        } else if (age > 30000) {
            rowColor = HALEHOUND_GUNMETAL;  // Stale
        } else {
            rowColor = HALEHOUND_MAGENTA;
        }

        // Highlight current selection row
        if (i == currentIndex) {
            tft.fillRect(0, y, SCREEN_WIDTH, ITEM_HEIGHT - 2, HALEHOUND_DARK);
        }

        tft.setTextColor(rowColor);
        tft.setTextSize(1);

        // Selection checkbox
        tft.setCursor(5, y + 4);
        tft.print(s->selected ? "[*]" : "[ ]");

        // Client MAC (shortened XX:XX:XX)
        char macStr[10];
        snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X",
                 s->mac[3], s->mac[4], s->mac[5]);
        tft.setCursor(SCALE_X(30), y + 4);
        tft.print(macStr);

        // RSSI
        tft.setCursor(SCALE_X(90), y + 4);
        tft.print(s->rssi);

        // AP BSSID or Vendor
        tft.setCursor(SCALE_X(115), y + 4);
        if (s->associated) {
            // Show AP BSSID (last 3 octets) + channel
            char apStr[12];
            snprintf(apStr, sizeof(apStr), "%02X:%02X:%02X",
                     s->apBssid[3], s->apBssid[4], s->apBssid[5]);
            tft.print(apStr);
        } else {
            // Show vendor (probe only)
            tft.print(s->vendor);
        }

        y += ITEM_HEIGHT;
    }
}

// Show info popup for a station
static void showStationInfo(int idx) {
    if (idx < 0 || idx >= stationCount) return;
    Station* s = &stations[idx];

    // Draw popup overlay
    int popY = SCALE_Y(60);
    int popH = SCALE_H(180);
    int popW = SCREEN_WIDTH - 20;
    tft.fillRect(10, popY, popW, popH, HALEHOUND_DARK);
    tft.drawRect(10, popY, popW, popH, HALEHOUND_HOTPINK);

    int lineStep = SCALE_H(15);
    int infoX = 20;

    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setTextSize(1);
    tft.setCursor(infoX, popY + SCALE_H(10));
    tft.print("== STATION INFO ==");

    tft.setTextColor(HALEHOUND_MAGENTA);

    // Full MAC
    tft.setCursor(infoX, popY + SCALE_H(30));
    tft.print("MAC: ");
    char macStr[20];
    snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
             s->mac[0], s->mac[1], s->mac[2], s->mac[3], s->mac[4], s->mac[5]);
    tft.print(macStr);

    // Vendor
    tft.setCursor(infoX, popY + SCALE_H(45));
    tft.print("Vendor: ");
    tft.print(s->vendor);

    // RSSI
    tft.setCursor(infoX, popY + SCALE_H(60));
    tft.print("RSSI: ");
    tft.print(s->rssi);
    tft.print(" dBm");

    // Frame count
    tft.setCursor(infoX, popY + SCALE_H(75));
    tft.print("Frames: ");
    tft.print(s->frameCount);

    // Association status
    tft.setCursor(infoX, popY + SCALE_H(95));
    if (s->associated) {
        tft.setTextColor(HALEHOUND_BRIGHT);
        tft.print("AP: ");
        char apStr[20];
        snprintf(apStr, sizeof(apStr), "%02X:%02X:%02X:%02X:%02X:%02X",
                 s->apBssid[0], s->apBssid[1], s->apBssid[2],
                 s->apBssid[3], s->apBssid[4], s->apBssid[5]);
        tft.print(apStr);
        tft.setCursor(infoX, popY + SCALE_H(110));
        tft.print("Channel: ");
        tft.print(s->apChannel);
    } else {
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.print("Not associated (probe only)");
        tft.setCursor(infoX, popY + SCALE_H(110));
        tft.print("Cannot target for deauth");
    }

    // Last seen
    uint32_t age = (millis() - s->lastSeen) / 1000;
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(infoX, popY + SCALE_H(130));
    tft.print("Last seen: ");
    tft.print(age);
    tft.print("s ago");

    // Close button
    int closeBtnX = (SCREEN_WIDTH - SCALE_W(70)) / 2;
    int closeBtnY = popY + popH - SCALE_H(30);
    tft.fillRect(closeBtnX, closeBtnY, SCALE_W(70), SCALE_H(20), HALEHOUND_DARK);
    tft.drawRect(closeBtnX, closeBtnY, SCALE_W(70), SCALE_H(20), HALEHOUND_MAGENTA);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(closeBtnX + SCALE_W(15), closeBtnY + SCALE_H(5));
    tft.print("CLOSE");

    // Wait for tap on close or anywhere
    delay(100);
    while (true) {
        touchButtonsUpdate();
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            delay(150);  // Debounce
            break;
        }
        delay(20);
    }

    // Redraw full UI
    drawFullUI();
}

static void drawButtonBar() {
    // Calculate selection stats
    int selCount = 0;
    int selAssociated = 0;
    for (int i = 0; i < stationCount; i++) {
        if (stations[i].selected) {
            selCount++;
            if (stations[i].associated) selAssociated++;
        }
    }

    // Selection status line
    int selStatusY = SCALE_Y(272);
    tft.fillRect(0, selStatusY, SCREEN_WIDTH, SCALE_H(10), HALEHOUND_BLACK);
    tft.setTextSize(1);
    if (selCount > 0) {
        tft.setCursor(5, selStatusY + 1);
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.print("Sel:");
        tft.print(selCount);
        if (selAssociated > 0) {
            tft.setTextColor(HALEHOUND_BRIGHT);
            tft.print(" (");
            tft.print(selAssociated);
            tft.print(" w/AP)");
        } else {
            tft.setTextColor(HALEHOUND_GUNMETAL);
            tft.print(" (no AP link)");
        }
    } else if (stationCount > 0) {
        tft.setCursor(5, selStatusY + 1);
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.print("Tap rows to select targets");
    }

    // Button bar
    int barY = SCALE_Y(283);
    tft.fillRect(0, barY, SCREEN_WIDTH, SCALE_H(37), HALEHOUND_GUNMETAL);

    // Calculate pagination
    int totalPages = (stationCount + MAX_VISIBLE - 1) / MAX_VISIBLE;
    if (totalPages < 1) totalPages = 1;
    int currentPage = listStartIndex / MAX_VISIBLE + 1;
    bool canPrev = listStartIndex > 0;
    bool canNext = listStartIndex + MAX_VISIBLE < stationCount;

    int btnRowY = SCALE_Y(288);
    int btnH = SCALE_H(25);

    // BACK button
    int backW = SCALE_W(37);
    tft.fillRect(5, btnRowY, backW, btnH, HALEHOUND_DARK);
    tft.drawRect(5, btnRowY, backW, btnH, HALEHOUND_MAGENTA);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(8, btnRowY + btnH / 3);
    tft.print("BACK");

    // INFO button
    int infoX = SCALE_X(47);
    int infoW = SCALE_W(35);
    uint16_t infoColor = (currentIndex >= 0 && currentIndex < stationCount) ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL;
    tft.fillRect(infoX, btnRowY, infoW, btnH, HALEHOUND_DARK);
    tft.drawRect(infoX, btnRowY, infoW, btnH, infoColor);
    tft.setTextColor(infoColor);
    tft.setCursor(infoX + 5, btnRowY + btnH / 3);
    tft.print("INFO");

    // PREV button
    int prevX = SCALE_X(87);
    int navW = SCALE_W(25);
    uint16_t prevColor = canPrev ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL;
    tft.fillRect(prevX, btnRowY, navW, btnH, HALEHOUND_DARK);
    tft.drawRect(prevX, btnRowY, navW, btnH, prevColor);
    tft.setTextColor(prevColor);
    tft.setCursor(prevX + navW / 3, btnRowY + btnH / 3);
    tft.print("<");

    // Page indicator
    int pageX = SCALE_X(117);
    int pageW = SCALE_W(40);
    tft.fillRect(pageX, btnRowY, pageW, btnH, HALEHOUND_DARK);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(pageX + 5, btnRowY + btnH / 3);
    tft.print(currentPage);
    tft.print("/");
    tft.print(totalPages);

    // NEXT button
    int nextX = SCALE_X(162);
    uint16_t nextColor = canNext ? HALEHOUND_MAGENTA : HALEHOUND_GUNMETAL;
    tft.fillRect(nextX, btnRowY, navW, btnH, HALEHOUND_DARK);
    tft.drawRect(nextX, btnRowY, navW, btnH, nextColor);
    tft.setTextColor(nextColor);
    tft.setCursor(nextX + navW / 3, btnRowY + btnH / 3);
    tft.print(">");

    // ATK button
    int atkX = SCALE_X(192);
    int atkW = SCALE_W(43);
    uint16_t atkColor = (selCount > 0 && selAssociated > 0) ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL;
    tft.fillRect(atkX, btnRowY, atkW, btnH, HALEHOUND_DARK);
    tft.drawRect(atkX, btnRowY, atkW, btnH, atkColor);
    tft.setTextColor(atkColor);
    tft.setCursor(atkX + SCALE_W(10), btnRowY + btnH / 3);
    tft.print("ATK");
}

static void drawFullUI() {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawIconBar();
    drawHeader();
    drawHeaders();
    drawStationList();
    drawButtonBar();
}

// ═══════════════════════════════════════════════════════════════════════════
// TOUCH HANDLING
// ═══════════════════════════════════════════════════════════════════════════

static void handleTouch() {
    static unsigned long lastTouch = 0;
    if (millis() - lastTouch < 150) return;

    uint16_t tx, ty;
    if (!getTouchPoint(&tx, &ty)) return;

    lastTouch = millis();

    // Icon bar
    if (ty >= ICON_BAR_Y && ty <= ICON_BAR_BOTTOM) {
        // Back icon at x=10-26
        if (tx >= 10 && tx <= 26) {
            exitRequested = true;
            return;
        }
        // Power toggle
        if (tx >= SCALE_X(220) && tx <= SCALE_X(236)) {
            if (scanning) {
                stopScanning();
            } else {
                startScanning();
            }
            drawIconBar();
            return;
        }
    }

    // Station list area
    int listTouchY = SCALE_Y(74);
    int listTouchEnd = SCALE_Y(275);
    if (ty >= listTouchY && ty <= listTouchEnd && stationCount > 0) {
        int tappedRow = (ty - listTouchY) / ITEM_HEIGHT;
        int tappedIdx = listStartIndex + tappedRow;

        if (tappedIdx >= 0 && tappedIdx < stationCount) {
            // Toggle selection
            stations[tappedIdx].selected = !stations[tappedIdx].selected;
            currentIndex = tappedIdx;
            drawStationList();
            drawButtonBar();
        }
        return;
    }

    // Button bar
    if (ty >= SCALE_Y(283)) {
        // BACK button
        if (tx >= 5 && tx <= (5 + SCALE_W(37))) {
            exitRequested = true;
            return;
        }
        // INFO button
        if (tx >= SCALE_X(47) && tx <= (SCALE_X(47) + SCALE_W(35))) {
            if (currentIndex >= 0 && currentIndex < stationCount) {
                showStationInfo(currentIndex);
            }
            return;
        }
        // PREV button
        if (tx >= SCALE_X(87) && tx <= (SCALE_X(87) + SCALE_W(25))) {
            if (listStartIndex > 0) {
                listStartIndex -= MAX_VISIBLE;
                if (listStartIndex < 0) listStartIndex = 0;
                drawStationList();
                drawButtonBar();
            }
            return;
        }
        // NEXT button
        if (tx >= SCALE_X(162) && tx <= (SCALE_X(162) + SCALE_W(25))) {
            if (listStartIndex + MAX_VISIBLE < stationCount) {
                listStartIndex += MAX_VISIBLE;
                drawStationList();
                drawButtonBar();
            }
            return;
        }
        // ATK button
        if (tx >= SCALE_X(192) && tx <= (SCALE_X(192) + SCALE_W(43))) {
            // Build selected MACs + AP info for targeted deauth
            selectedCount = 0;
            for (int i = 0; i < stationCount && selectedCount < MAX_STATIONS; i++) {
                if (stations[i].selected && stations[i].associated) {
                    memcpy(selectedMACs[selectedCount], stations[i].mac, 6);
                    memcpy(selectedAPMACs[selectedCount], stations[i].apBssid, 6);
                    selectedChannels[selectedCount] = stations[i].apChannel;
                    selectedCount++;
                }
            }
            if (selectedCount > 0) {
                deauthRequested = true;
                exitRequested = true;
            }
            return;
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// PUBLIC API
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    #if CYD_DEBUG
    Serial.println("[STATION] Initializing Station Scanner...");
    #endif

    // Reset state
    exitRequested = false;
    deauthRequested = false;
    stationCount = 0;
    currentIndex = 0;
    listStartIndex = 0;
    currentChannel = 1;
    lastChannelHop = millis();
    newStationReady = false;

    // Draw initial UI
    drawFullUI();

    if (!initialized) {
        // Full teardown + fresh init with retry (no ESP_ERROR_CHECK crash bombs)
        wifiCleanup();
        nvs_flash_init();
        esp_err_t err;
        for (int attempt = 0; attempt < 3; attempt++) {
            wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
            err = esp_wifi_init(&cfg);
            if (err != ESP_OK) {
                #if CYD_DEBUG
                Serial.printf("[STATION] esp_wifi_init failed (0x%x), retry %d\n", err, attempt);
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
        if (err != ESP_OK) Serial.println("[STATION] FATAL: WiFi init failed after 3 attempts");
        #endif

        initialized = true;
    }

    // Start scanning immediately
    startScanning();

    #if CYD_DEBUG
    Serial.println("[STATION] Ready");
    #endif
}

void loop() {
    if (!initialized) return;

    // Process pending station from ISR
    if (newStationReady) {
        addOrUpdateStation(pendingMAC, pendingRSSI, pendingAPMAC, pendingAPChannel, pendingHasAP);
        newStationReady = false;
        pendingHasAP = false;

        // Update display periodically (not every packet)
        static uint32_t lastListUpdate = 0;
        if (millis() - lastListUpdate > 500) {
            drawStationList();
            drawButtonBar();
            drawIconBar();
            lastListUpdate = millis();
        }
    }

    // Channel hopping
    if (scanning) {
        channelHopIfNeeded();
    }

    // Touch handling
    touchButtonsUpdate();
    handleTouch();

    // Hardware back button
    if (isBackButtonTapped()) {
        exitRequested = true;
    }

    // Status bar update
    static uint32_t lastStatusUpdate = 0;
    if (millis() - lastStatusUpdate > 1000) {
        drawStatusBar();
        lastStatusUpdate = millis();
    }
}

void startScanning() {
    if (scanning) return;

    // Set promiscuous filter to capture MGMT and DATA frames
    wifi_promiscuous_filter_t filter = {
        .filter_mask = WIFI_PROMIS_FILTER_MASK_MGMT | WIFI_PROMIS_FILTER_MASK_DATA
    };
    esp_wifi_set_promiscuous_filter(&filter);

    esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous_rx_cb(&snifferCallback);
    esp_wifi_set_promiscuous(true);
    scanning = true;
    lastChannelHop = millis();

    #if CYD_DEBUG
    Serial.println("[STATION] Scanning started (MGMT+DATA)");
    #endif
}

void stopScanning() {
    if (!scanning) return;

    esp_wifi_set_promiscuous(false);
    scanning = false;

    #if CYD_DEBUG
    Serial.println("[STATION] Scanning stopped");
    #endif
}

bool isScanning() {
    return scanning;
}

int getStationCount() {
    return stationCount;
}

int getSelectedCount() {
    return selectedCount;
}

bool isExitRequested() {
    return exitRequested;
}

bool isDeauthRequested() {
    return deauthRequested;
}

uint8_t* getSelectedMAC(int index) {
    if (index >= 0 && index < selectedCount) {
        return selectedMACs[index];
    }
    return nullptr;
}

void clearDeauthRequest() {
    deauthRequested = false;
    selectedCount = 0;
}

void cleanup() {
    stopScanning();
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(NULL);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(50);
    initialized = false;
    exitRequested = false;
    deauthRequested = false;
    stationCount = 0;
    selectedCount = 0;

    #if CYD_DEBUG
    Serial.println("[STATION] Cleanup complete");
    #endif
}

}  // namespace StationScan
