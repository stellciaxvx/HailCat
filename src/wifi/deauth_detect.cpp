// ===========================================================================
// HailCat DeauthDetect - split out of wifi_attacks.cpp (Stage 4).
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
// DEAUTH DETECT IMPLEMENTATION
// ═══════════════════════════════════════════════════════════════════════════

namespace DeauthDetect {
// ═══════════════════════════════════════════════════════════════════════════
// PROBE REQUEST SNIFFER - Captures devices looking for networks
// Shows what SSIDs devices are probing for (recon gold!)
// ═══════════════════════════════════════════════════════════════════════════
//
// HailCat v0.1.0 UPGRADE
// - Tap to Spawn Evil Twin (tap SSID → launch Captive Portal with that name)
// - Filter View (ALL/SSID/NEW toggle)
// - Save Targets (Preferences-based)
// ═══════════════════════════════════════════════════════════════════════════

#define MAX_DEVICES 30
#define MAX_SSIDS 50
#define MAX_PROBES 100
#define MAX_LINES 16
#define LINE_HEIGHT SCALE_H(16)
#define LIST_START_Y SCALE_Y(60)  // Below stats, +2 padding

// Filter modes for probe display
enum FilterMode {
    FILTER_ALL,    // Show all probes (default)
    FILTER_SSID,   // Show unique SSIDs only
    FILTER_NEW     // Show only new devices (pink)
};

// Probe entry structure (stores both MAC and SSID separately for tapping)
struct ProbeEntry {
    char mac[18];      // MAC string "XX:XX:XX"
    char ssid[33];     // Full SSID
    uint16_t color;    // Display color (pink=new, cyan=repeat)
    bool isNew;        // Was this a new device?
};

// State variables
static bool initialized = false;
static bool exitRequested = false;
static bool sniffing = false;
static int currentChannel = 1;
static FilterMode currentFilter = FILTER_ALL;

// Evil Twin handoff - selected SSID to pass to CaptivePortal
static char selectedSSID[33] = "";
static bool evilTwinRequested = false;

// Popup state
static bool popupActive = false;
static int popupIndex = -1;

// Tracked devices (unique MACs - full 6 bytes)
static uint8_t deviceMACs[MAX_DEVICES][6];
static int deviceCount = 0;

// Tracked SSIDs (unique probe targets)
static String probedSSIDs[MAX_SSIDS];
static int ssidCount = 0;

// Probe log with full data (for tapping)
static ProbeEntry probeEntries[MAX_LINES];
static int probeLogIndex = 0;
static int totalProbes = 0;

// Saved targets (Preferences-based persistence)
static Preferences targetPrefs;
#define MAX_SAVED_TARGETS 10

// For thread-safe probe capture
static volatile bool newProbeReady = false;
static char lastProbeMAC[18];
static char lastProbeSSID[33];
static uint8_t lastFullMAC[6];  // Store full MAC for proper tracking

// Check if device MAC already tracked (compares full 6-byte MAC)
static bool isDeviceKnown(uint8_t* mac) {
    for (int i = 0; i < deviceCount; i++) {
        if (memcmp(mac, deviceMACs[i], 6) == 0) return true;
    }
    return false;
}

// Add device to tracked list
static void addDevice(uint8_t* mac) {
    if (deviceCount < MAX_DEVICES && !isDeviceKnown(mac)) {
        memcpy(deviceMACs[deviceCount], mac, 6);
        deviceCount++;
    }
}

// Check if SSID already tracked
static bool isSSIDKnown(const char* ssid) {
    for (int i = 0; i < ssidCount; i++) {
        if (probedSSIDs[i] == ssid) return true;
    }
    return false;
}

// Add SSID to tracked list
static void addSSID(const char* ssid) {
    if (ssidCount < MAX_SSIDS && !isSSIDKnown(ssid) && strlen(ssid) > 0) {
        probedSSIDs[ssidCount] = String(ssid);
        ssidCount++;
    }
}

// Add probe to display log (stores full data for tap-to-spawn)
static void addProbeToLog(const char* mac, const char* ssid, bool newDevice) {
    // Scroll if full
    if (probeLogIndex >= MAX_LINES) {
        for (int i = 0; i < MAX_LINES - 1; i++) {
            probeEntries[i] = probeEntries[i + 1];
        }
        probeLogIndex = MAX_LINES - 1;
    }

    // Store full data in struct
    strncpy(probeEntries[probeLogIndex].mac, mac, 17);
    probeEntries[probeLogIndex].mac[17] = '\0';
    strncpy(probeEntries[probeLogIndex].ssid, ssid, 32);
    probeEntries[probeLogIndex].ssid[32] = '\0';
    probeEntries[probeLogIndex].color = newDevice ? HALEHOUND_HOTPINK : HALEHOUND_CYAN_BRIGHT;
    probeEntries[probeLogIndex].isNew = newDevice;
    probeLogIndex++;
}

// ═══════════════════════════════════════════════════════════════════════════
// SAVED TARGETS (Preferences-based persistence)
// ═══════════════════════════════════════════════════════════════════════════

static void saveTarget(const char* mac, const char* ssid) {
    targetPrefs.begin("hc_targets", false);
    int count = targetPrefs.getUInt("count", 0);
    if (count >= MAX_SAVED_TARGETS) {
        targetPrefs.end();
        return;  // Full
    }
    // Format: "MAC|SSID"
    char key[12];
    char value[52];
    snprintf(key, sizeof(key), "t%d", count);
    snprintf(value, sizeof(value), "%s|%s", mac, ssid);
    targetPrefs.putString(key, value);
    targetPrefs.putUInt("count", count + 1);
    targetPrefs.end();
}

static int getSavedTargetCount() {
    targetPrefs.begin("hc_targets", true);
    int count = targetPrefs.getUInt("count", 0);
    targetPrefs.end();
    return count;
}

// ═══════════════════════════════════════════════════════════════════════════
// FORWARD DECLARATIONS (needed for popup functions)
// ═══════════════════════════════════════════════════════════════════════════
static void drawProbeUI();
static void drawHeader();
static void drawStats();
static void drawProbeLog();

// ═══════════════════════════════════════════════════════════════════════════
// EVIL TWIN POPUP
// ═══════════════════════════════════════════════════════════════════════════

static void showEvilTwinPopup(int index) {
    if (index < 0 || index >= probeLogIndex) return;

    // Don't show popup for broadcast or system messages
    if (strcmp(probeEntries[index].ssid, "[BROADCAST]") == 0) return;
    if (strcmp(probeEntries[index].mac, "---") == 0) return;

    popupActive = true;
    popupIndex = index;
    sniffing = false;  // Pause sniffing while popup is active

    // Draw popup overlay
    int popupX = 10;
    int popupY = SCALE_Y(80);
    int popupW = SCREEN_WIDTH - 20;
    int popupH = SCALE_H(120);

    // Background with border
    tft.fillRect(popupX, popupY, popupW, popupH, HALEHOUND_BLACK);
    tft.drawRect(popupX, popupY, popupW, popupH, HALEHOUND_HOTPINK);
    tft.drawRect(popupX + 1, popupY + 1, popupW - 2, popupH - 2, HALEHOUND_MAGENTA);

    // Title
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setTextSize(1);
    tft.setCursor(popupX + 10, popupY + 10);
    tft.print("SPAWN EVIL TWIN?");

    // SSID name (truncate if needed)
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setCursor(popupX + 10, popupY + 30);
    char displaySSID[16];
    strncpy(displaySSID, probeEntries[index].ssid, 15);
    displaySSID[15] = '\0';
    tft.print(displaySSID);

    // Buttons
    int btnY = popupY + 75;
    int btnW = 70;
    int btnH = 30;

    // YES button (left)
    tft.fillRoundRect(popupX + 15, btnY, btnW, btnH, 5, HALEHOUND_DARK);
    tft.drawRoundRect(popupX + 15, btnY, btnW, btnH, 5, HALEHOUND_GREEN_OK);  // Green
    tft.setTextColor(HALEHOUND_GREEN_OK);
    tft.setTextSize(2);
    tft.setCursor(popupX + 30, btnY + 8);
    tft.print("YES");

    // NO button (right)
    tft.fillRoundRect(popupX + popupW - 85, btnY, btnW, btnH, 5, HALEHOUND_DARK);
    tft.drawRoundRect(popupX + popupW - 85, btnY, btnW, btnH, 5, HALEHOUND_RED);  // Red
    tft.setTextColor(HALEHOUND_RED);
    tft.setCursor(popupX + popupW - 65, btnY + 8);
    tft.print("NO");

    tft.setTextSize(1);
}

static bool handlePopupTouch(uint16_t tx, uint16_t ty) {
    if (!popupActive) return false;

    int popupX = 10;
    int popupY = SCALE_Y(80);
    int popupW = SCREEN_WIDTH - 20;
    int btnY = popupY + SCALE_H(75);
    int btnW = 70;
    int btnH = 30;

    // YES button
    if (tx >= popupX + 15 && tx <= popupX + 15 + btnW &&
        ty >= btnY && ty <= btnY + btnH) {
        // Store selected SSID for handoff
        strncpy(selectedSSID, probeEntries[popupIndex].ssid, 32);
        selectedSSID[32] = '\0';
        evilTwinRequested = true;
        popupActive = false;
        exitRequested = true;
        return true;
    }

    // NO button
    if (tx >= popupX + popupW - 85 && tx <= popupX + popupW - 85 + btnW &&
        ty >= btnY && ty <= btnY + btnH) {
        popupActive = false;
        popupIndex = -1;
        sniffing = true;  // Resume sniffing
        // Redraw screen
        tft.fillScreen(HALEHOUND_BLACK);
        drawStatusBar();
        drawProbeUI();
        drawHeader();
        drawStats();
        drawProbeLog();
        return true;
    }

    return false;
}

// Promiscuous callback - capture probe requests
static void IRAM_ATTR snifferCallback(void* buf, wifi_promiscuous_pkt_type_t type) {
    if (!sniffing || exitRequested) return;
    if (newProbeReady) return;  // Still processing last one

    wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
    uint8_t* payload = pkt->payload;

    // Only want management frames
    if (type != WIFI_PKT_MGMT) return;

    // Check frame type - 0x40 = Probe Request
    uint8_t frameType = payload[0] & 0xFC;
    if (frameType != 0x40) return;

    // Extract source MAC (offset 10) - store FULL MAC for proper tracking
    memcpy(lastFullMAC, payload + 10, 6);

    // Format MAC for display (last 3 octets to save space)
    snprintf(lastProbeMAC, sizeof(lastProbeMAC), "%02X:%02X:%02X",
             lastFullMAC[3], lastFullMAC[4], lastFullMAC[5]);

    // Extract SSID from tagged parameters (offset 24+)
    // Tag 0 = SSID, next byte = length
    int pos = 24;
    int frameLen = pkt->rx_ctrl.sig_len;

    lastProbeSSID[0] = '\0';  // Default empty

    while (pos < frameLen - 2) {
        uint8_t tagNum = payload[pos];
        uint8_t tagLen = payload[pos + 1];

        if (tagNum == 0) {  // SSID tag
            if (tagLen > 0 && tagLen < 32) {
                memcpy(lastProbeSSID, payload + pos + 2, tagLen);
                lastProbeSSID[tagLen] = '\0';
            } else {
                strcpy(lastProbeSSID, "[BROADCAST]");
            }
            break;
        }
        pos += 2 + tagLen;
    }

    if (lastProbeSSID[0] == '\0') {
        strcpy(lastProbeSSID, "[BROADCAST]");
    }

    newProbeReady = true;
    totalProbes++;
}

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING
// ═══════════════════════════════════════════════════════════════════════════

static void drawProbeUI() {
#define PR_ICON_SIZE 16
    int iconY = 0;

    // Icon bar background — starts at top (no status bar)
    tft.fillRect(0, 0, SCREEN_WIDTH, 16, HALEHOUND_DARK);

    // Back icon - cyan
    tft.drawBitmap(10, iconY, bitmap_icon_go_back, PR_ICON_SIZE, PR_ICON_SIZE, HALEHOUND_CYAN_BRIGHT);

    // Status text - shows "PROBE" when sniffing, "PAUSED" when not
    tft.setTextSize(1);
    tft.setCursor(35, iconY + 4);
    if (sniffing) {
        tft.setTextColor(HALEHOUND_CYAN_BRIGHT, HALEHOUND_DARK);  // Cyan when active
        tft.print("PRB");
        tft.print(currentChannel);
    } else {
        tft.setTextColor(HALEHOUND_HOTPINK, HALEHOUND_DARK);  // Pink when paused
        tft.print("PAUSE");
    }

    // Filter button - shows current filter mode
    tft.setCursor(SCALE_X(90), iconY + 4);
    switch (currentFilter) {
        case FILTER_ALL:
            tft.setTextColor(HALEHOUND_CYAN_BRIGHT, HALEHOUND_DARK);
            tft.print("ALL");
            break;
        case FILTER_SSID:
            tft.setTextColor(HALEHOUND_YELLOW, HALEHOUND_DARK);  // Yellow
            tft.print("SSID");
            break;
        case FILTER_NEW:
            tft.setTextColor(HALEHOUND_HOTPINK, HALEHOUND_DARK);  // Pink
            tft.print("NEW");
            break;
    }

    // STAR icon for saved targets count
    tft.setCursor(SCALE_X(130), iconY + 4);
    tft.setTextColor(HALEHOUND_YELLOW, HALEHOUND_DARK);  // Yellow
    tft.print("*");
    tft.print(getSavedTargetCount());

    // CLR button
    tft.setCursor(SCALE_X(160), iconY + 4);
    tft.setTextColor(HALEHOUND_CYAN_BRIGHT, HALEHOUND_DARK);
    tft.print("CLR");

    // Power icon - pink=stopped, cyan=running
    uint16_t powerColor = sniffing ? HALEHOUND_CYAN_BRIGHT : HALEHOUND_HOTPINK;
    tft.drawBitmap(SCALE_X(210), iconY, bitmap_icon_power, PR_ICON_SIZE, PR_ICON_SIZE, powerColor);

    // Separator line - hot pink
    tft.drawLine(0, 16, SCREEN_WIDTH, 16, HALEHOUND_HOTPINK);
}

// Glitch title — below icon bar (separator at y=16)
static void drawHeader() {
    drawGlitchText(SCALE_Y(35), "PROBE SNIFF", fontStatus());
}

static void drawStats() {
    // Stats line below glitch title
    const int statsY = SCALE_Y(44);
    tft.fillRect(0, statsY, SCREEN_WIDTH, 12, HALEHOUND_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(5, statsY + 2);
    tft.print("D:");
    tft.print(deviceCount);
    tft.setCursor(SCALE_X(50), statsY + 2);
    tft.print("S:");
    tft.print(ssidCount);
    tft.setCursor(SCALE_X(95), statsY + 2);
    tft.print("P:");
    tft.print(totalProbes);
}

static void drawProbeLog() {
    // Clear log area
    tft.fillRect(0, LIST_START_Y, SCREEN_WIDTH, SCREEN_HEIGHT - LIST_START_Y, HALEHOUND_BLACK);

    // Draw log entries based on filter mode
    int y = LIST_START_Y + 2;
    int displayed = 0;

    for (int i = 0; i < probeLogIndex && displayed < MAX_LINES; i++) {
        // Apply filter
        if (currentFilter == FILTER_NEW && !probeEntries[i].isNew) continue;
        if (currentFilter == FILTER_SSID) {
            // Skip if this SSID was already displayed
            bool duplicate = false;
            for (int j = 0; j < i; j++) {
                if (strcmp(probeEntries[i].ssid, probeEntries[j].ssid) == 0) {
                    duplicate = true;
                    break;
                }
            }
            if (duplicate) continue;
        }

        // Format entry: "XX:XX:XX->SSID"
        char entry[40];
        char truncSSID[20];
        strncpy(truncSSID, probeEntries[i].ssid, 19);
        truncSSID[19] = '\0';
        snprintf(entry, sizeof(entry), "%s->%s", probeEntries[i].mac, truncSSID);

        tft.setTextColor(probeEntries[i].color);
        tft.setCursor(5, y);
        tft.print(entry);
        y += LINE_HEIGHT;
        displayed++;
    }

    // Show hint if no entries
    if (displayed == 0 && probeLogIndex == 0) {
        tft.setTextColor(HALEHOUND_MAGENTA);
        tft.setCursor(5, y);
        tft.print("Tap entry to spawn Evil Twin");
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// MAIN FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    #if CYD_DEBUG
    Serial.println("[PROBE] Initializing Probe Sniffer v2.0...");
    #endif

    // Always redraw screen on entry
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Reset state
    deviceCount = 0;
    ssidCount = 0;
    probeLogIndex = 0;
    totalProbes = 0;
    newProbeReady = false;
    sniffing = true;
    exitRequested = false;
    currentChannel = 1;
    currentFilter = FILTER_ALL;
    popupActive = false;
    popupIndex = -1;
    evilTwinRequested = false;
    selectedSSID[0] = '\0';

    // Clear arrays
    memset(deviceMACs, 0, sizeof(deviceMACs));
    memset(lastFullMAC, 0, sizeof(lastFullMAC));
    memset(probeEntries, 0, sizeof(probeEntries));
    for (int i = 0; i < MAX_SSIDS; i++) probedSSIDs[i] = "";

    // Draw UI
    drawProbeUI();
    drawHeader();
    drawStats();

    // Initial messages
    addProbeToLog("---", "Probe Sniffer v2.0", false);
    addProbeToLog("---", "Tap entry for Evil Twin", false);
    drawProbeLog();

    // ALWAYS set up promiscuous mode (other modules may have disabled it)
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    esp_wifi_set_promiscuous(true);
    esp_wifi_set_promiscuous_rx_cb(snifferCallback);
    esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);

    initialized = true;

    #if CYD_DEBUG
    Serial.println("[PROBE] Ready - sniffing probes");
    #endif
}

void loop() {
    if (!initialized) return;

    touchButtonsUpdate();

    // ═══════════════════════════════════════════════════════════════════════
    // TOUCH HANDLING
    // ═══════════════════════════════════════════════════════════════════════
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        // Handle popup first if active
        if (popupActive) {
            waitForTouchRelease();
            handlePopupTouch(tx, ty);
            return;
        }

        // Icon bar area (y=0-18) — icons drawn at y=0, separator at y=16
        if (ty >= 0 && ty <= 18) {
            waitForTouchRelease();  // Wait for release

            // Back icon at x=5-35
            if (tx >= 5 && tx <= 35) {
                if (sniffing) {
                    sniffing = false;
                    addProbeToLog("---", "PAUSED - tap back to exit", false);
                    drawProbeUI();
                    drawProbeLog();
                } else {
                    exitRequested = true;
                }
                return;
            }
            // Filter button
            else if (tx >= SCALE_X(85) && tx <= SCALE_X(120)) {
                // Cycle filter mode
                if (currentFilter == FILTER_ALL) {
                    currentFilter = FILTER_SSID;
                } else if (currentFilter == FILTER_SSID) {
                    currentFilter = FILTER_NEW;
                } else {
                    currentFilter = FILTER_ALL;
                }
                drawProbeUI();
                drawProbeLog();
                return;
            }
            // CLR button area
            else if (tx >= SCALE_X(155) && tx <= SCALE_X(185)) {
                deviceCount = 0;
                ssidCount = 0;
                probeLogIndex = 0;
                totalProbes = 0;
                memset(deviceMACs, 0, sizeof(deviceMACs));
                for (int i = 0; i < MAX_SSIDS; i++) probedSSIDs[i] = "";
                memset(probeEntries, 0, sizeof(probeEntries));
                addProbeToLog("---", "Cleared", false);
                drawStats();
                drawProbeLog();
                return;
            }
            // Power/Stop icon at right edge
            else if (tx >= (tft.width() - 35) && tx <= tft.width()) {
                sniffing = !sniffing;
                if (sniffing) {
                    addProbeToLog("---", "RESUMED", false);
                } else {
                    addProbeToLog("---", "STOPPED", false);
                }
                drawProbeUI();
                drawProbeLog();
                return;
            }
        }

        // ═══════════════════════════════════════════════════════════════════
        // PROBE LOG TAP DETECTION (y > LIST_START_Y)
        // ═══════════════════════════════════════════════════════════════════
        if (ty > LIST_START_Y && ty < SCREEN_HEIGHT) {
            // Calculate which entry was tapped
            int tappedIndex = (ty - LIST_START_Y - 2) / LINE_HEIGHT;

            // Adjust for filter - need to find actual index
            int displayedIndex = 0;
            int actualIndex = -1;
            for (int i = 0; i < probeLogIndex; i++) {
                if (currentFilter == FILTER_NEW && !probeEntries[i].isNew) continue;
                if (currentFilter == FILTER_SSID) {
                    bool duplicate = false;
                    for (int j = 0; j < i; j++) {
                        if (strcmp(probeEntries[i].ssid, probeEntries[j].ssid) == 0) {
                            duplicate = true;
                            break;
                        }
                    }
                    if (duplicate) continue;
                }
                if (displayedIndex == tappedIndex) {
                    actualIndex = i;
                    break;
                }
                displayedIndex++;
            }

            if (actualIndex >= 0 && actualIndex < probeLogIndex) {
                // Check for long press (save target)
                unsigned long pressStart = millis();
                while (isTouched() && (millis() - pressStart) < 800) {
                    delay(10);
                }

                if (millis() - pressStart >= 800) {
                    // Long press - save target
                    saveTarget(probeEntries[actualIndex].mac, probeEntries[actualIndex].ssid);
                    // Flash confirmation
                    tft.fillRect(0, SCREEN_HEIGHT - 20, SCREEN_WIDTH, 20, HALEHOUND_GREEN_OK);
                    tft.setTextColor(HALEHOUND_BLACK);
                    tft.setCursor(10, SCREEN_HEIGHT - 15);
                    tft.print("TARGET SAVED!");
                    delay(500);
                    drawProbeUI();  // Refresh star count
                    drawProbeLog();
                } else {
                    // Short tap - show Evil Twin popup
                    waitForTouchRelease();
                    showEvilTwinPopup(actualIndex);
                }
                return;
            }
        }
    }

    // ═══════════════════════════════════════════════════════════════════════
    // PROCESS CAPTURED PROBES
    // ═══════════════════════════════════════════════════════════════════════
    if (newProbeReady && !popupActive) {
        // Check if this is a new device (using full MAC now)
        bool isNew = !isDeviceKnown(lastFullMAC);
        if (isNew) {
            addDevice(lastFullMAC);
        }

        // Track SSID if not broadcast
        if (strcmp(lastProbeSSID, "[BROADCAST]") != 0) {
            addSSID(lastProbeSSID);
        }

        // Add to display log
        addProbeToLog(lastProbeMAC, lastProbeSSID, isNew);

        // Update display
        drawStats();
        drawProbeLog();

        newProbeReady = false;

        #if CYD_DEBUG
        Serial.printf("[PROBE] %s -> %s %s\n", lastProbeMAC, lastProbeSSID, isNew ? "(NEW)" : "");
        #endif
    }

    // ═══════════════════════════════════════════════════════════════════════
    // CHANNEL HOPPING - Every 300ms for good coverage
    // ═══════════════════════════════════════════════════════════════════════
    static uint32_t lastChannelHop = 0;
    if (sniffing && millis() - lastChannelHop > 300) {
        currentChannel = (currentChannel % 13) + 1;
        esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
        lastChannelHop = millis();

        // Update channel display in icon bar
        drawProbeUI();
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// PUBLIC FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

void startScanning() { sniffing = true; }
void stopScanning() { sniffing = false; }
bool isScanning() { return sniffing; }
int getDeviceCount() { return deviceCount; }
int getSSIDCount() { return ssidCount; }
int getProbeCount() { return totalProbes; }
bool isExitRequested() { return exitRequested; }

// Evil Twin handoff functions
const char* getSelectedSSID() { return selectedSSID; }
bool isEvilTwinRequested() { return evilTwinRequested; }
void clearEvilTwinRequest() {
    evilTwinRequested = false;
    selectedSSID[0] = '\0';
}

void cleanup() {
    esp_wifi_set_promiscuous(false);
    WiFi.disconnect();
    WiFi.mode(WIFI_OFF);
    sniffing = false;
    initialized = false;
    exitRequested = false;
    evilTwinRequested = false;
    selectedSSID[0] = '\0';
    popupActive = false;

    #if CYD_DEBUG
    Serial.println("[PROBE] Cleanup complete");
    #endif
}

}  // namespace DeauthDetect
