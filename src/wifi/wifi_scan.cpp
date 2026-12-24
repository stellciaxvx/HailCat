// ===========================================================================
// HailCat WifiScan - split out of wifi_attacks.cpp (Stage 4).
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
// WIFI SCAN IMPLEMENTATION
// ═══════════════════════════════════════════════════════════════════════════

namespace WifiScan {
// ═══════════════════════════════════════════════════════════════════════════
// WIFI SCANNER v2.0 - HailCat Edition
// Tap-to-Attack, Sort, Filter, Signal Bars
// ═══════════════════════════════════════════════════════════════════════════

#define MAX_VISIBLE_ITEMS ((SCREEN_HEIGHT - SCALE_Y(74)) / SCALE_H(17))
#define LIST_ITEM_HEIGHT SCALE_H(17)
#define MAX_NETWORKS 50

// Sort modes
enum SortMode {
    SORT_RSSI,     // Strongest signal first
    SORT_CHANNEL,  // By channel number
    SORT_ENC,      // By encryption (Open first)
    SORT_ALPHA     // Alphabetical
};

// Filter modes
enum FilterMode {
    FILT_ALL,      // Show all networks
    FILT_OPEN,     // Open networks only
    FILT_WEP,      // WEP only
    FILT_WPA       // WPA/WPA2 only
};

// State variables
static bool initialized = false;
static bool exitRequested = false;
static bool isScanning = false;
static bool detailView = false;
static bool wardrivingEnabled = false;

static int currentIndex = 0;
static int listStartIndex = 0;
static int networkCount = 0;

// Sort and filter state
static SortMode currentSort = SORT_RSSI;
static FilterMode currentFilter = FILT_ALL;
static int sortedIndices[MAX_NETWORKS];
static int filteredCount = 0;

// Attack popup state
static bool attackPopupActive = false;
static int attackPopupIndex = -1;

// Attack handoff - for Deauther or CaptivePortal
static char selectedSSID[33] = "";
static char selectedBSSID[18] = "";
static int selectedChannel = 0;
static bool deauthRequested = false;
static bool cloneRequested = false;

// Forward declarations
static void drawList();
static void drawWifiScanUI();

// ═══════════════════════════════════════════════════════════════════════════
// SORTING AND FILTERING
// ═══════════════════════════════════════════════════════════════════════════

static void sortAndFilterNetworks() {
    filteredCount = 0;

    // First pass: apply filter and collect indices
    for (int i = 0; i < networkCount && filteredCount < MAX_NETWORKS; i++) {
        int enc = WiFi.encryptionType(i);
        bool include = true;

        switch (currentFilter) {
            case FILT_OPEN:
                include = (enc == WIFI_AUTH_OPEN);
                break;
            case FILT_WEP:
                include = (enc == WIFI_AUTH_WEP);
                break;
            case FILT_WPA:
                include = (enc == WIFI_AUTH_WPA_PSK || enc == WIFI_AUTH_WPA2_PSK ||
                          enc == WIFI_AUTH_WPA_WPA2_PSK || enc == WIFI_AUTH_WPA2_ENTERPRISE);
                break;
            default:
                include = true;
        }

        if (include) {
            sortedIndices[filteredCount++] = i;
        }
    }

    // Second pass: sort the filtered indices
    for (int i = 0; i < filteredCount - 1; i++) {
        for (int j = i + 1; j < filteredCount; j++) {
            bool swap = false;
            int a = sortedIndices[i];
            int b = sortedIndices[j];

            switch (currentSort) {
                case SORT_RSSI:
                    swap = WiFi.RSSI(b) > WiFi.RSSI(a);
                    break;
                case SORT_CHANNEL:
                    swap = WiFi.channel(a) > WiFi.channel(b);
                    break;
                case SORT_ENC:
                    swap = WiFi.encryptionType(a) > WiFi.encryptionType(b);
                    break;
                case SORT_ALPHA:
                    swap = WiFi.SSID(a) > WiFi.SSID(b);
                    break;
            }

            if (swap) {
                int tmp = sortedIndices[i];
                sortedIndices[i] = sortedIndices[j];
                sortedIndices[j] = tmp;
            }
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SIGNAL BARS - Color coded strength indicator
// ═══════════════════════════════════════════════════════════════════════════

static void drawSignalBars(int x, int y, int rssi) {
    // Convert RSSI to 0-4 bars
    int bars = 0;
    if (rssi >= -50) bars = 4;
    else if (rssi >= -60) bars = 3;
    else if (rssi >= -70) bars = 2;
    else if (rssi >= -80) bars = 1;

    // Color: green=strong, yellow=medium, red=weak
    uint16_t color;
    if (bars >= 3) color = HALEHOUND_GREEN_OK;      // Green
    else if (bars >= 2) color = HALEHOUND_YELLOW; // Yellow
    else color = HALEHOUND_RED;                 // Red

    // Draw bars (each bar is 3px wide, heights: 3,5,7,9)
    int barX = x;
    for (int i = 0; i < 4; i++) {
        int barH = 3 + (i * 2);
        int barY = y + (9 - barH);
        if (i < bars) {
            tft.fillRect(barX, barY, 3, barH, color);
        } else {
            tft.fillRect(barX, barY, 3, barH, HALEHOUND_PANEL);
        }
        barX += 4;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// ATTACK POPUP - DEAUTH / CLONE / CANCEL
// ═══════════════════════════════════════════════════════════════════════════

static void showAttackPopup(int index) {
    if (index < 0 || index >= filteredCount) return;

    int realIdx = sortedIndices[index];
    String ssid = WiFi.SSID(realIdx);
    if (ssid.length() == 0) ssid = "(Hidden)";

    attackPopupActive = true;
    attackPopupIndex = index;

    // Popup dimensions
    int popupX = 10;
    int popupY = SCALE_Y(70);
    int popupW = SCREEN_WIDTH - 20;
    int popupH = SCALE_H(150);

    // Background with double border (HailCat style)
    tft.fillRect(popupX, popupY, popupW, popupH, HALEHOUND_BLACK);
    tft.drawRect(popupX, popupY, popupW, popupH, HALEHOUND_HOTPINK);
    tft.drawRect(popupX + 2, popupY + 2, popupW - 4, popupH - 4, HALEHOUND_MAGENTA);

    // Skull icon at top center
    tft.drawBitmap(popupX + (popupW/2) - 8, popupY + SCALE_H(8), bitmap_icon_skull_tools, 16, 16, HALEHOUND_HOTPINK);

    // Title
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setTextSize(1);
    tft.setCursor(popupX + 10, popupY + SCALE_H(30));
    tft.print("SELECT ATTACK");

    // SSID (truncated)
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(popupX + 10, popupY + SCALE_H(45));
    tft.print("Target: ");
    tft.print(ssid.substring(0, 14));
    if (ssid.length() > 14) tft.print("..");

    // Channel info
    tft.setCursor(popupX + 10, popupY + SCALE_H(58));
    tft.print("Ch: ");
    tft.print(WiFi.channel(realIdx));
    tft.print("  ");
    tft.print(WiFi.RSSI(realIdx));
    tft.print("dBm");

    // Buttons — MUST match handleAttackPopupTouch() coordinates exactly
    int btnY = popupY + SCALE_H(80);
    int btnW = SCALE_W(60);
    int btnH = 28;
    int btnSpacing = 10;
    int totalBtnW = (btnW * 3) + (btnSpacing * 2);
    int btnStartX = popupX + (popupW - totalBtnW) / 2;

    // DEAUTH button (skull icon + red)
    tft.fillRoundRect(btnStartX, btnY, btnW, btnH, 4, HALEHOUND_DARK);
    tft.drawRoundRect(btnStartX, btnY, btnW, btnH, 4, HALEHOUND_RED);
    tft.drawBitmap(btnStartX + 5, btnY + 6, bitmap_icon_skull, 16, 16, HALEHOUND_RED);
    tft.setTextColor(HALEHOUND_RED);
    tft.setTextSize(1);
    tft.setCursor(btnStartX + 24, btnY + 10);
    tft.print("DEA");

    // CLONE button (cyan)
    int cloneX = btnStartX + btnW + btnSpacing;
    tft.fillRoundRect(cloneX, btnY, btnW, btnH, 4, HALEHOUND_DARK);
    tft.drawRoundRect(cloneX, btnY, btnW, btnH, 4, HALEHOUND_MAGENTA);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(cloneX + 10, btnY + 10);
    tft.print("CLONE");

    // CANCEL button (gray)
    int cancelX = cloneX + btnW + btnSpacing;
    tft.fillRoundRect(cancelX, btnY, btnW, btnH, 4, HALEHOUND_DARK);
    tft.drawRoundRect(cancelX, btnY, btnW, btnH, 4, HALEHOUND_PANEL);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(cancelX + 12, btnY + 10);
    tft.print("BACK");

    // Info hint
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setCursor(popupX + 10, popupY + SCALE_H(120));
    tft.print("DEA=Deauth  CLONE=Evil Twin");
}

static bool handleAttackPopupTouch(uint16_t tx, uint16_t ty) {
    if (!attackPopupActive) return false;

    int popupX = 10;
    int popupY = SCALE_Y(70);
    int popupW = SCREEN_WIDTH - 20;
    int btnY = popupY + SCALE_H(80);
    int btnW = SCALE_W(60);
    int btnH = 28;
    int btnSpacing = 10;
    int totalBtnW = (btnW * 3) + (btnSpacing * 2);
    int btnStartX = popupX + (popupW - totalBtnW) / 2;

    // Check Y range for buttons
    if (ty < btnY || ty > btnY + btnH) return false;

    int realIdx = sortedIndices[attackPopupIndex];

    // DEAUTH button
    if (tx >= btnStartX && tx <= btnStartX + btnW) {
        // Store target info
        strncpy(selectedSSID, WiFi.SSID(realIdx).c_str(), 32);
        selectedSSID[32] = '\0';
        strncpy(selectedBSSID, WiFi.BSSIDstr(realIdx).c_str(), 17);
        selectedBSSID[17] = '\0';
        selectedChannel = WiFi.channel(realIdx);
        deauthRequested = true;
        attackPopupActive = false;
        exitRequested = true;
        return true;
    }

    // CLONE button
    int cloneX = btnStartX + btnW + btnSpacing;
    if (tx >= cloneX && tx <= cloneX + btnW) {
        strncpy(selectedSSID, WiFi.SSID(realIdx).c_str(), 32);
        selectedSSID[32] = '\0';
        strncpy(selectedBSSID, WiFi.BSSIDstr(realIdx).c_str(), 17);
        selectedBSSID[17] = '\0';
        selectedChannel = WiFi.channel(realIdx);
        cloneRequested = true;
        attackPopupActive = false;
        exitRequested = true;
        return true;
    }

    // CANCEL button
    int cancelX = cloneX + btnW + btnSpacing;
    if (tx >= cancelX && tx <= cancelX + btnW) {
        attackPopupActive = false;
        attackPopupIndex = -1;
        drawList();
        return true;
    }

    return false;
}

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING
// ═══════════════════════════════════════════════════════════════════════════

static void drawWifiScanUI() {
#define WS_ICON_SIZE 16
    int iconY = ICON_BAR_Y;

    // Icon bar background
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_DARK);

    // Back icon
    tft.drawBitmap(10, iconY, bitmap_icon_go_back, WS_ICON_SIZE, WS_ICON_SIZE, HALEHOUND_MAGENTA);

    // Sort button - show current sort mode
    tft.setTextSize(1);
    tft.setCursor(SCALE_X(40), iconY + 4);
    switch (currentSort) {
        case SORT_RSSI:
            tft.setTextColor(HALEHOUND_GREEN_OK, HALEHOUND_DARK);  // Green
            tft.print("SIG");
            break;
        case SORT_CHANNEL:
            tft.setTextColor(HALEHOUND_YELLOW, HALEHOUND_DARK);  // Yellow
            tft.print("CH");
            break;
        case SORT_ENC:
            tft.setTextColor(HALEHOUND_HOTPINK, HALEHOUND_DARK);
            tft.print("ENC");
            break;
        case SORT_ALPHA:
            tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_DARK);
            tft.print("A-Z");
            break;
    }

    // Filter button - show current filter
    tft.setCursor(SCALE_X(80), iconY + 4);
    switch (currentFilter) {
        case FILT_ALL:
            tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_DARK);
            tft.print("ALL");
            break;
        case FILT_OPEN:
            tft.setTextColor(HALEHOUND_GREEN_OK, HALEHOUND_DARK);  // Green = OPEN (danger!)
            tft.print("OPN");
            break;
        case FILT_WEP:
            tft.setTextColor(HALEHOUND_ORANGE, HALEHOUND_DARK);  // Orange
            tft.print("WEP");
            break;
        case FILT_WPA:
            tft.setTextColor(HALEHOUND_HOTPINK, HALEHOUND_DARK);
            tft.print("WPA");
            break;
    }

    // Network count
    tft.setCursor(SCALE_X(120), iconY + 4);
    tft.setTextColor(HALEHOUND_BRIGHT, HALEHOUND_DARK);
    tft.print(filteredCount);
    tft.print("/");
    tft.print(networkCount);

    // Wardriving toggle
    uint16_t wdColor = wardrivingEnabled ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL;
    tft.drawBitmap(SCALE_X(170), iconY, bitmap_icon_antenna, WS_ICON_SIZE, WS_ICON_SIZE, wdColor);

    // Rescan icon - skull_tools for style!
    tft.drawBitmap(SCALE_X(200), iconY, bitmap_icon_skull_tools, WS_ICON_SIZE, WS_ICON_SIZE, HALEHOUND_MAGENTA);

    // Separator line
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

// Glitch title
static void drawHeader() {
    drawGlitchText(SCALE_Y(55), "WIFI SCAN", fontStatus());
}

// Draw network list with signal bars and encryption badges
static void drawList() {
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCREEN_HEIGHT - CONTENT_Y_START, HALEHOUND_BLACK);
    drawWifiScanUI();
    drawHeader();

    networkCount = WiFi.scanComplete();

    if (networkCount <= 0) {
        tft.setTextColor(HALEHOUND_MAGENTA);
        tft.setCursor(10, SCALE_Y(78));
        tft.print("No networks found");
        tft.setCursor(10, SCALE_Y(98));
        tft.print("Tap skull to scan");
        return;
    }

    // Apply sort and filter
    sortAndFilterNetworks();

    if (filteredCount == 0) {
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setCursor(10, SCALE_Y(78));
        tft.print("No matches for filter");
        tft.setCursor(10, SCALE_Y(98));
        tft.setTextColor(HALEHOUND_MAGENTA);
        tft.print("Tap filter to change");
        return;
    }

    // Wardriving status line
    int headerY = SCALE_Y(64);
    if (wardrivingEnabled) {
        WardrivingStats wdStats = wardrivingGetStats();
        tft.setCursor(5, headerY);
        if (wdStats.gpsReady) {
            tft.setTextColor(HALEHOUND_HOTPINK);
            tft.print("WD ACTIVE ");
        } else {
            tft.setTextColor(HALEHOUND_GUNMETAL);
            tft.print("WD NO GPS ");
        }
        tft.print(wdStats.newNetworks);
        tft.print(" new");
    } else {
        tft.setTextColor(HALEHOUND_VIOLET);
        tft.setCursor(5, headerY);
        tft.print("Tap network to attack");
    }

    // Clamp indices
    if (currentIndex >= filteredCount) currentIndex = filteredCount - 1;
    if (currentIndex < 0) currentIndex = 0;
    if (listStartIndex > currentIndex) listStartIndex = currentIndex;
    if (listStartIndex + MAX_VISIBLE_ITEMS <= currentIndex) {
        listStartIndex = currentIndex - MAX_VISIBLE_ITEMS + 1;
    }

    int y = SCALE_Y(74);
    for (int i = 0; i < MAX_VISIBLE_ITEMS && i + listStartIndex < filteredCount; i++) {
        int dispIdx = i + listStartIndex;
        int realIdx = sortedIndices[dispIdx];

        String ssid = WiFi.SSID(realIdx);
        if (ssid.length() == 0) ssid = "(Hidden)";
        int rssi = WiFi.RSSI(realIdx);
        int enc = WiFi.encryptionType(realIdx);
        int ch = WiFi.channel(realIdx);

        // Selection highlight
        if (dispIdx == currentIndex) {
            tft.fillRect(0, y - 1, SCREEN_WIDTH, LIST_ITEM_HEIGHT, HALEHOUND_DARK);
            tft.setTextColor(HALEHOUND_HOTPINK);
        } else {
            tft.setTextColor(HALEHOUND_MAGENTA);
        }

        // Encryption badge (2 chars)
        tft.setCursor(3, y + 2);
        if (enc == WIFI_AUTH_OPEN) {
            tft.setTextColor(HALEHOUND_GREEN_OK);  // Green = OPEN
            tft.print("OP");
        } else if (enc == WIFI_AUTH_WEP) {
            tft.setTextColor(HALEHOUND_ORANGE);  // Orange = WEP
            tft.print("WE");
        } else {
            tft.setTextColor(dispIdx == currentIndex ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA);
            tft.print("WP");
        }

        // SSID (truncated)
        tft.setCursor(22, y + 2);
        tft.setTextColor(dispIdx == currentIndex ? HALEHOUND_HOTPINK : HALEHOUND_BRIGHT);
        int maxSSID = (SCREEN_WIDTH > 240) ? 16 : 11;
        String dispSSID = ssid.substring(0, maxSSID);
        tft.print(dispSSID);
        if ((int)ssid.length() > maxSSID) tft.print("..");

        // Channel
        tft.setCursor(SCALE_X(150), y + 2);
        tft.setTextColor(dispIdx == currentIndex ? HALEHOUND_HOTPINK : HALEHOUND_VIOLET);
        if (ch < 10) tft.print(" ");
        tft.print(ch);

        // Signal bars
        drawSignalBars(SCREEN_WIDTH - 22, y + 2, rssi);

        y += LIST_ITEM_HEIGHT;
    }

    // PREV/NEXT buttons at bottom if more networks than visible
    if (filteredCount > MAX_VISIBLE_ITEMS) {
        int btnY = SCREEN_HEIGHT - 22;
        int btnW = 50;
        int btnH = 18;

        // Page indicator
        int currentPage = (listStartIndex / MAX_VISIBLE_ITEMS) + 1;
        int totalPages = ((filteredCount - 1) / MAX_VISIBLE_ITEMS) + 1;
        tft.setTextColor(HALEHOUND_BRIGHT);
        tft.setCursor(SCREEN_WIDTH/2 - 20, btnY + 5);
        tft.print(currentPage);
        tft.print("/");
        tft.print(totalPages);

        // PREV button (left side)
        if (listStartIndex > 0) {
            tft.fillRoundRect(10, btnY, btnW, btnH, 3, HALEHOUND_DARK);
            tft.drawRoundRect(10, btnY, btnW, btnH, 3, HALEHOUND_MAGENTA);
            tft.setTextColor(HALEHOUND_MAGENTA);
            tft.setCursor(18, btnY + 5);
            tft.print("PREV");
        }

        // NEXT button (right side)
        if (listStartIndex + MAX_VISIBLE_ITEMS < filteredCount) {
            tft.fillRoundRect(SCREEN_WIDTH - btnW - 10, btnY, btnW, btnH, 3, HALEHOUND_DARK);
            tft.drawRoundRect(SCREEN_WIDTH - btnW - 10, btnY, btnW, btnH, 3, HALEHOUND_HOTPINK);
            tft.setTextColor(HALEHOUND_HOTPINK);
            tft.setCursor(SCREEN_WIDTH - btnW + 2, btnY + 5);
            tft.print("NEXT");
        }
    }
}

// Draw detail view for selected network
static void drawDetails() {
    tft.fillRect(0, STATUS_BAR_HEIGHT + 16, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_HEIGHT - 16, HALEHOUND_BLACK);
    drawWifiScanUI();
    drawHeader();

    String ssid = WiFi.SSID(currentIndex);
    String bssid = WiFi.BSSIDstr(currentIndex);
    int rssi = WiFi.RSSI(currentIndex);
    int channel = WiFi.channel(currentIndex);
    int enc = WiFi.encryptionType(currentIndex);

    float signalQuality = constrain(2 * (rssi + 100), 0, 100);
    float distance = pow(10.0, (-69.0 - rssi) / (10.0 * 2.0));

    String encType;
    switch (enc) {
        case WIFI_AUTH_OPEN: encType = "Open"; break;
        case WIFI_AUTH_WEP: encType = "WEP"; break;
        case WIFI_AUTH_WPA_PSK: encType = "WPA"; break;
        case WIFI_AUTH_WPA2_PSK: encType = "WPA2"; break;
        case WIFI_AUTH_WPA_WPA2_PSK: encType = "WPA/WPA2"; break;
        case WIFI_AUTH_WPA2_ENTERPRISE: encType = "WPA2-Ent"; break;
        default: encType = "Unknown"; break;
    }

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(5, SCALE_Y(64));
    tft.print("Network Details");

    tft.setTextColor(HALEHOUND_BRIGHT);
    int y = SCALE_Y(78);
    int lineStep = SCALE_H(18);

    tft.setCursor(10, y); tft.print("SSID: "); tft.print(ssid.length() ? ssid : "(Hidden)");
    y += lineStep;
    tft.setCursor(10, y); tft.print("BSSID: "); tft.print(bssid);
    y += lineStep;
    tft.setCursor(10, y); tft.print("RSSI: "); tft.print(rssi); tft.print(" dBm");
    y += lineStep;
    tft.setCursor(10, y); tft.print("Signal: "); tft.print(signalQuality, 0); tft.print("%");
    y += lineStep;
    tft.setCursor(10, y); tft.print("Channel: "); tft.print(channel);
    y += lineStep;
    tft.setCursor(10, y); tft.print("Encrypt: "); tft.print(encType);
    y += lineStep;
    tft.setCursor(10, y); tft.print("Distance: ~"); tft.print(distance, 1); tft.print("m");

    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setCursor(5, SCREEN_HEIGHT - 12);
    tft.print("BACK=Return to list");
}

// Start scan animation
static void showScanning() {
    tft.fillRect(0, STATUS_BAR_HEIGHT + 16, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_HEIGHT - 16, HALEHOUND_BLACK);
    drawWifiScanUI();
    drawHeader();
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, 78);
    tft.print("[*] Scanning...");
}

void startScan() {
    showScanning();
    isScanning = true;

    // Force clean WiFi state — previous module may have used raw esp_wifi_stop()
    // which desyncs Arduino's _esp_wifi_started flag. WiFi.mode(WIFI_OFF) resets it.
    WiFi.mode(WIFI_OFF);
    delay(50);

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    int n = WiFi.scanNetworks(false, true);
    networkCount = n;
    currentIndex = 0;
    listStartIndex = 0;

    // Apply sort and filter
    sortAndFilterNetworks();

    // Log to wardriving if enabled
    if (wardrivingEnabled && networkCount > 0) {
        gpsUpdate();  // Get fresh GPS data
        for (int i = 0; i < networkCount; i++) {
            wardrivingLogNetwork(
                WiFi.BSSID(i),
                WiFi.SSID(i).c_str(),
                WiFi.RSSI(i),
                WiFi.channel(i),
                WiFi.encryptionType(i)
            );
        }
    }

    isScanning = false;
    drawList();
}

void setup() {
    #if CYD_DEBUG
    Serial.println("[WIFISCAN] Setup v2.0...");
    #endif

    // Always redraw screen on entry
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Reset state
    detailView = false;
    exitRequested = false;
    attackPopupActive = false;
    attackPopupIndex = -1;
    deauthRequested = false;
    cloneRequested = false;
    selectedSSID[0] = '\0';
    selectedBSSID[0] = '\0';
    selectedChannel = 0;

    // Keep sort/filter settings between scans (user preference)
    // currentSort and currentFilter persist

    // Always scan on entry
    startScan();

    if (initialized) return;
    initialized = true;

    #if CYD_DEBUG
    Serial.println("[WIFISCAN] Initialized");
    #endif
}

void loop() {
    if (!initialized) return;

    // ═══════════════════════════════════════════════════════════════════════
    // ATTACK POPUP HANDLING
    // ═══════════════════════════════════════════════════════════════════════
    if (attackPopupActive) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            waitForTouchRelease();
            handleAttackPopupTouch(tx, ty);
        }
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ICON BAR TOUCH HANDLING
    // Layout: [BACK x=10] [SORT x=40] [FILT x=80] [WD x=170] [SCAN x=200]
    // ═══════════════════════════════════════════════════════════════════════
    static unsigned long lastIconTap = 0;
    if (millis() - lastIconTap > 200) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            // Icon bar area
            if (ty >= (ICON_BAR_Y - 2) && ty <= (ICON_BAR_BOTTOM + 4)) {
                waitForTouchRelease();
                lastIconTap = millis();

                // Back icon (x=5-30)
                if (tx >= 5 && tx <= 30) {
                    if (detailView) {
                        detailView = false;
                        drawList();
                    } else {
                        exitRequested = true;
                    }
                    return;
                }
                // Sort button
                else if (tx >= SCALE_X(35) && tx <= SCALE_X(70)) {
                    currentSort = (SortMode)((currentSort + 1) % 4);
                    sortAndFilterNetworks();
                    currentIndex = 0;
                    listStartIndex = 0;
                    drawList();
                    return;
                }
                // Filter button
                else if (tx >= SCALE_X(75) && tx <= SCALE_X(115)) {
                    currentFilter = (FilterMode)((currentFilter + 1) % 4);
                    sortAndFilterNetworks();
                    currentIndex = 0;
                    listStartIndex = 0;
                    drawList();
                    return;
                }
                // Wardriving toggle
                else if (tx >= SCALE_X(165) && tx <= SCALE_X(190)) {
                    wardrivingEnabled = !wardrivingEnabled;
                    if (wardrivingEnabled && !wardrivingIsActive()) {
                        gpsSetup();
                        if (!wardrivingStart()) {
                            wardrivingEnabled = false;
                            tft.fillRect(SCALE_X(30), SCALE_Y(100), SCALE_W(180), SCALE_H(50), HALEHOUND_DARK);
                            tft.drawRect(SCALE_X(30), SCALE_Y(100), SCALE_W(180), SCALE_H(50), HALEHOUND_HOTPINK);
                            tft.setTextColor(HALEHOUND_HOTPINK);
                            tft.setCursor(SCALE_X(50), SCALE_Y(115));
                            tft.print("SD CARD ERROR!");
                            tft.setCursor(SCALE_X(40), SCALE_Y(130));
                            tft.setTextColor(HALEHOUND_MAGENTA);
                            tft.print("Check SD and retry");
                            delay(2000);
                        }
                    } else if (!wardrivingEnabled && wardrivingIsActive()) {
                        wardrivingStop();
                    }
                    drawList();
                    return;
                }
                // Rescan skull icon
                else if (tx >= SCALE_X(195) && tx <= SCALE_X(220)) {
                    if (!detailView) {
                        startScan();
                    }
                    return;
                }
            }
        }
    }

    touchButtonsUpdate();

    // ═══════════════════════════════════════════════════════════════════════
    // DETAIL VIEW HANDLING
    // ═══════════════════════════════════════════════════════════════════════
    if (detailView) {
        if (buttonPressed(BTN_BACK) || buttonPressed(BTN_LEFT)) {
            detailView = false;
            drawList();
        }
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // LIST VIEW HANDLING
    // ═══════════════════════════════════════════════════════════════════════

    // Hardware buttons
    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        exitRequested = true;
        return;
    }

    if (buttonPressed(BTN_UP) && currentIndex > 0) {
        currentIndex--;
        if (currentIndex < listStartIndex) listStartIndex--;
        drawList();
    }

    if (buttonPressed(BTN_DOWN) && currentIndex < filteredCount - 1) {
        currentIndex++;
        if (currentIndex >= listStartIndex + MAX_VISIBLE_ITEMS) listStartIndex++;
        drawList();
    }

    if (buttonPressed(BTN_SELECT) || buttonPressed(BTN_RIGHT)) {
        if (filteredCount > 0) {
            showAttackPopup(currentIndex);
        }
    }

    if (buttonPressed(BTN_LEFT)) {
        startScan();
    }

    // ═══════════════════════════════════════════════════════════════════════
    // TOUCH HANDLING
    // ═══════════════════════════════════════════════════════════════════════
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        // Wait for touch release to avoid double-tap
        waitForTouchRelease();

        // PREV/NEXT buttons at bottom (only if pagination active)
        if (filteredCount > MAX_VISIBLE_ITEMS && ty >= SCREEN_HEIGHT - 22) {
            int btnW = 50;

            // PREV button (left side, x=10 to 60)
            if (tx >= 10 && tx <= 10 + btnW && listStartIndex > 0) {
                listStartIndex -= MAX_VISIBLE_ITEMS;
                if (listStartIndex < 0) listStartIndex = 0;
                currentIndex = listStartIndex;
                drawList();
                return;
            }

            // NEXT button (right side, x=180 to 230)
            if (tx >= SCREEN_WIDTH - btnW - 10 && tx <= SCREEN_WIDTH - 10) {
                if (listStartIndex + MAX_VISIBLE_ITEMS < filteredCount) {
                    listStartIndex += MAX_VISIBLE_ITEMS;
                    currentIndex = listStartIndex;
                    drawList();
                    return;
                }
            }
        }

        // Network list area
        int listBottom = (filteredCount > MAX_VISIBLE_ITEMS) ? SCREEN_HEIGHT - 24 : SCREEN_HEIGHT - 10;
        if (ty >= SCALE_Y(74) && ty < listBottom) {
            int tappedIdx = (ty - SCALE_Y(74)) / LIST_ITEM_HEIGHT;
            if (tappedIdx >= 0 && tappedIdx < MAX_VISIBLE_ITEMS) {
                int actualIdx = listStartIndex + tappedIdx;
                if (actualIdx < filteredCount) {
                    currentIndex = actualIdx;
                    showAttackPopup(actualIdx);
                }
            }
        }
    }
}

int getNetworkCount() { return networkCount; }
int getFilteredCount() { return filteredCount; }
String getSSID(int index) { return WiFi.SSID(index); }
String getBSSID(int index) { return WiFi.BSSIDstr(index); }
int getRSSI(int index) { return WiFi.RSSI(index); }
int getChannel(int index) { return WiFi.channel(index); }
int getEncryption(int index) { return WiFi.encryptionType(index); }

String getEncryptionString(int index) {
    switch (WiFi.encryptionType(index)) {
        case WIFI_AUTH_OPEN: return "Open";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA";
        case WIFI_AUTH_WPA2_PSK: return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-Ent";
        default: return "Unknown";
    }
}

float getEstimatedDistance(int index) {
    int rssi = WiFi.RSSI(index);
    return pow(10.0, (-69.0 - rssi) / (10.0 * 2.0));
}

float getSignalQuality(int index) {
    int rssi = WiFi.RSSI(index);
    return constrain(2 * (rssi + 100), 0, 100);
}

bool isExitRequested() { return exitRequested; }

// ═══════════════════════════════════════════════════════════════════════════
// ATTACK HANDOFF FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

const char* getSelectedSSID() { return selectedSSID; }
const char* getSelectedBSSID() { return selectedBSSID; }
int getSelectedChannel() { return selectedChannel; }
bool isDeauthRequested() { return deauthRequested; }
bool isCloneRequested() { return cloneRequested; }

void clearAttackRequest() {
    deauthRequested = false;
    cloneRequested = false;
    selectedSSID[0] = '\0';
    selectedBSSID[0] = '\0';
    selectedChannel = 0;
}

void cleanup() {
    WiFi.scanDelete();
    WiFi.disconnect();
    WiFi.mode(WIFI_OFF);
    initialized = false;
    exitRequested = false;
    attackPopupActive = false;
    // Don't clear attack request here - needed for handoff

    #if CYD_DEBUG
    Serial.println("[WIFISCAN] Cleanup complete");
    #endif
}

}  // namespace WifiScan
