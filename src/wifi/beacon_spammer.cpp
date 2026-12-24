// ===========================================================================
// HailCat BeaconSpammer - split out of wifi_attacks.cpp (Stage 4).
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
// BEACON SPAMMER IMPLEMENTATION
// ═══════════════════════════════════════════════════════════════════════════

namespace BeaconSpammer {

// SSID list for spam
static const char* ssidList[] = {
    "404_SSID_Not_Found", "Free_WiFi_Promise", "PrettyFlyForAWiFi", "Wi-Fight_The_Power",
    "Tell_My_WiFi_LoveHer", "Wu-Tang_LAN", "LAN_of_the_Free", "No_More_Data",
    "Panic!_At_the_WiFi", "HideYoKidsHideYoWiFi", "Definitely_Not_A_Spy", "Click_and_Die",
    "DropItLikeItsHotspot", "Loading...", "I_AM_Watching_You", "Why_Tho?",
    "Get_Your_Own_WiFi", "NSA_Surveillance_Van", "WiFi_Fairy", "Undercover_Potato",
    "TheLANBeforeTime", "ItHurtsWhen_IP", "IPFreely", "NoInternetHere",
    "LookMaNoCables", "Router?IHardlyKnewHer", "ShutUpAndConnect", "Mom_UseThisOne",
    "Not_for_You", "OopsAllSSID", "ItsOver9000", "Bob's_Wifi_Burgers",
    "Overclocked_Toaster", "Pikachu_Used_WiFi", "Cheese_Bandit", "Quantum_Tunnel",
    "Meme_LANd", "HailCat_Was_Here", "Fenrir_Network", "DRAUGR_AP"
};
static const int ssidCount = sizeof(ssidList) / sizeof(ssidList[0]);

// ═══════════════════════════════════════════════════════════════════════════
// MATRIX RAIN EFFECT - SSIDs falling like The Matrix
// ═══════════════════════════════════════════════════════════════════════════
#define RAIN_COLUMNS 20
#define RAIN_AREA_TOP SCALE_Y(76)
#define RAIN_AREA_BOTTOM (SCREEN_HEIGHT - SCALE_H(10))
#define CHAR_HEIGHT 10
#define TRAIL_LENGTH 12

// Rain drop structure
struct RainDrop {
    int x;              // X position
    int y;              // Y position of head
    int speed;          // Fall speed (pixels per frame)
    int ssidIdx;        // Which SSID
    int charIdx;        // Current char in SSID
    char trail[TRAIL_LENGTH + 1];  // Trail of characters
};

static RainDrop rainDrops[RAIN_COLUMNS];
static volatile uint32_t beaconCount = 0;
static unsigned long lastRainUpdate = 0;

// Color palette for trail fade - BLOOD RAIN (pure red gradient)
static const uint16_t trailColors[] = {
    HALEHOUND_RED,           // 0: Bright red (head)
    0xE000,           // 1:
    0xC800,           // 2:
    0xB000,           // 3:
    0x9800,           // 4:
    0x8000,           // 5:
    0x6800,           // 6:
    HALEHOUND_RED_DARK,           // 7:
    0x3800,           // 8:
    0x2000,           // 9:
    0x1000,           // 10:
    0x0000            // 11: Black (erase)
};

// Initialize a single rain drop
static void initRainDrop(int idx) {
    rainDrops[idx].x = 3 + (idx * (SCREEN_WIDTH / RAIN_COLUMNS));  // Spread across screen
    rainDrops[idx].y = RAIN_AREA_TOP - random(50, 150);  // Start above screen
    rainDrops[idx].speed = random(2, 5);
    rainDrops[idx].ssidIdx = random(ssidCount);
    rainDrops[idx].charIdx = 0;
    memset(rainDrops[idx].trail, 0, sizeof(rainDrops[idx].trail));
}

// Initialize all rain drops
static void initMatrixRain() {
    for (int i = 0; i < RAIN_COLUMNS; i++) {
        initRainDrop(i);
        rainDrops[i].y = RAIN_AREA_TOP + random(0, RAIN_AREA_BOTTOM - RAIN_AREA_TOP);  // Stagger start
    }
}

// Update and draw a single rain drop
static void updateRainDrop(int idx) {
    RainDrop* drop = &rainDrops[idx];
    const char* ssid = ssidList[drop->ssidIdx];
    int ssidLen = strlen(ssid);

    // Move trail down (shift characters)
    for (int i = TRAIL_LENGTH - 1; i > 0; i--) {
        drop->trail[i] = drop->trail[i - 1];
    }

    // Add new character at head
    drop->trail[0] = ssid[drop->charIdx];
    drop->charIdx = (drop->charIdx + 1) % ssidLen;

    // Move drop down
    drop->y += drop->speed;

    // Draw trail (only in visible area)
    tft.setTextSize(1);
    for (int i = 0; i < TRAIL_LENGTH; i++) {
        int charY = drop->y - (i * CHAR_HEIGHT);

        // Only draw if in visible rain area
        if (charY >= RAIN_AREA_TOP && charY < RAIN_AREA_BOTTOM && drop->trail[i] != 0) {
            // Erase previous character position
            tft.fillRect(drop->x, charY, 6, CHAR_HEIGHT, HALEHOUND_BLACK);

            // Draw character with trail color
            tft.setTextColor(trailColors[i]);
            tft.setCursor(drop->x, charY);
            tft.print(drop->trail[i]);
        }
    }

    // Erase character that fell off the trail
    int eraseY = drop->y - (TRAIL_LENGTH * CHAR_HEIGHT);
    if (eraseY >= RAIN_AREA_TOP && eraseY < RAIN_AREA_BOTTOM) {
        tft.fillRect(drop->x, eraseY, 6, CHAR_HEIGHT, HALEHOUND_BLACK);
    }

    // Reset if head is below screen
    if (drop->y > RAIN_AREA_BOTTOM + (TRAIL_LENGTH * CHAR_HEIGHT)) {
        initRainDrop(idx);
        drop->y = RAIN_AREA_TOP - random(20, 80);
    }
}

// Update all matrix rain
static void updateMatrixRain() {
    for (int i = 0; i < RAIN_COLUMNS; i++) {
        updateRainDrop(i);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE ENGINE — Core 0 does WiFi TX, Core 1 does display + touch
// Same proven architecture as BLE Jammer / WLAN Jammer / ProtoKill
// WiFi API (esp_wifi_80211_tx) is thread-safe — no SPI reinit needed
// ═══════════════════════════════════════════════════════════════════════════

// Core 0 TX task handle and state
static TaskHandle_t bsTxTaskHandle = NULL;
static volatile bool bsTxTaskRunning = false;
static volatile bool bsTxTaskDone = false;

// Shared state — Core 0 writes beaconCount, Core 1 reads for display
// Core 1 writes currentChannel on touch, Core 0 reads for TX
// Volatile: race conditions on display values are harmless (1-2 frame lag)
static volatile int bsChannel = 1;

// Beacon frame template — ONLY used by Core 0 task (no contention)
static uint8_t packet[128] = {
    0x80, 0x00, 0x00, 0x00,                         // Frame control + duration
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff,             // Destination (broadcast)
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06,             // Source (random)
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06,             // BSSID (random)
    0xc0, 0x6c,                                     // Sequence/fragment
    0x83, 0x51, 0xf7, 0x8f, 0x0f, 0x00, 0x00, 0x00, // Timestamp
    0x64, 0x00,                                     // Beacon interval
    0x01, 0x04,                                     // Capability info
    0x00, 0x06, 0x72, 0x72, 0x72, 0x72, 0x72, 0x72, // SSID element
    0x01, 0x08, 0x82, 0x84, 0x8b, 0x96, 0x24, 0x30, 0x48, 0x6c, // Supported rates
    0x03, 0x01, 0x04                                // DS Parameter set (channel)
};

// Nuke mode Core 0 task handle and state (separate from normal TX)
static TaskHandle_t nukeTxTaskHandle = NULL;
static volatile bool nukeTxTaskRunning = false;
static volatile bool nukeTxTaskDone = false;
static volatile uint32_t nukeCount = 0;

// Nuke uses its OWN packet buffer — never touches normal mode's packet[]
static uint8_t nukePacket[128] = {
    0x80, 0x00, 0x00, 0x00,
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06,
    0xc0, 0x6c,
    0x83, 0x51, 0xf7, 0x8f, 0x0f, 0x00, 0x00, 0x00,
    0x64, 0x00,
    0x01, 0x04,
    0x00, 0x06, 0x72, 0x72, 0x72, 0x72, 0x72, 0x72,
    0x01, 0x08, 0x82, 0x84, 0x8b, 0x96, 0x24, 0x30, 0x48, 0x6c,
    0x03, 0x01, 0x04
};

// ───────────────────────────────────────────────────────────────────────────
// Core 0 TX Task — Normal Mode (named SSID spam from ssidList)
// Tight loop: build packet → TX 3x → repeat. No display, no touch.
// ───────────────────────────────────────────────────────────────────────────
static void bsTxTask(void* param) {
    #if CYD_DEBUG
    Serial.println("[BEACON] Core 0: TX task started");
    #endif

    int yieldCounter = 0;

    while (bsTxTaskRunning) {
        // Read volatile channel — Core 1 may change it via touch
        int ch = bsChannel;
        esp_wifi_set_channel(ch, WIFI_SECOND_CHAN_NONE);

        // Randomize MAC addresses (source and BSSID)
        for (int i = 10; i <= 21; i++) {
            packet[i] = random(256);
        }

        // Select random SSID from list
        int idx = random(ssidCount);
        const char* ssid = ssidList[idx];
        int ssidLength = strlen(ssid);
        if (ssidLength > 32) ssidLength = 32;

        // Update SSID in packet
        packet[37] = ssidLength;
        for (int i = 0; i < ssidLength; i++) {
            packet[38 + i] = ssid[i];
        }

        // Update supported rates position (right after SSID)
        int ratesOffset = 38 + ssidLength;
        packet[ratesOffset] = 0x01;
        packet[ratesOffset + 1] = 0x08;
        packet[ratesOffset + 2] = 0x82;
        packet[ratesOffset + 3] = 0x84;
        packet[ratesOffset + 4] = 0x8b;
        packet[ratesOffset + 5] = 0x96;
        packet[ratesOffset + 6] = 0x24;
        packet[ratesOffset + 7] = 0x30;
        packet[ratesOffset + 8] = 0x48;
        packet[ratesOffset + 9] = 0x6c;

        // Update DS Parameter Set (channel)
        int dsOffset = ratesOffset + 10;
        packet[dsOffset] = 0x03;
        packet[dsOffset + 1] = 0x01;
        packet[dsOffset + 2] = ch;

        int packetSize = dsOffset + 3;

        // Send 3x for reliability
        esp_wifi_80211_tx(WIFI_IF_AP, packet, packetSize, false);
        esp_wifi_80211_tx(WIFI_IF_AP, packet, packetSize, false);
        esp_wifi_80211_tx(WIFI_IF_AP, packet, packetSize, false);
        beaconCount++;

        // Feed watchdog — yield every 50 iterations (~1ms pause)
        yieldCounter++;
        if (yieldCounter >= 50) {
            yieldCounter = 0;
            vTaskDelay(1);
        }
    }

    #if CYD_DEBUG
    Serial.println("[BEACON] Core 0: TX task exiting");
    #endif

    bsTxTaskDone = true;
    vTaskDelete(NULL);
}

// ───────────────────────────────────────────────────────────────────────────
// Core 0 TX Task — Nuke Mode (random SSIDs, random channels, CHAOS)
// Uses separate nukePacket[] buffer — zero contention with normal mode
// ───────────────────────────────────────────────────────────────────────────
static void nukeTxTask(void* param) {
    #if CYD_DEBUG
    Serial.println("[BEACON] Core 0: NUKE TX task started — MAXIMUM CHAOS");
    #endif

    // Random character pool for SSID generation
    static const char charPool[] = "1234567890qwertyuiopasdfghjklzxcvbnmQWERTYUIOPASDFGHJKLZXCVBNM_";
    static const int charPoolLen = sizeof(charPool) - 1;

    int yieldCounter = 0;

    while (nukeTxTaskRunning) {
        // Random channel — hop every packet for maximum chaos
        byte channel = random(1, 13);
        esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE);

        // Randomize all MAC bytes
        for (int i = 10; i <= 21; i++) {
            nukePacket[i] = random(256);
        }

        // Generate random 6-char SSID
        for (int i = 38; i <= 43; i++) {
            nukePacket[i] = charPool[random(charPoolLen)];
        }
        nukePacket[37] = 6;   // SSID length
        nukePacket[56] = channel;

        // Send 3x for reliability
        esp_wifi_80211_tx(WIFI_IF_AP, nukePacket, 57, false);
        esp_wifi_80211_tx(WIFI_IF_AP, nukePacket, 57, false);
        esp_wifi_80211_tx(WIFI_IF_AP, nukePacket, 57, false);
        nukeCount += 3;

        // Feed watchdog — yield every 50 iterations
        yieldCounter++;
        if (yieldCounter >= 50) {
            yieldCounter = 0;
            vTaskDelay(1);
        }
    }

    #if CYD_DEBUG
    Serial.println("[BEACON] Core 0: NUKE TX task exiting");
    #endif

    nukeTxTaskDone = true;
    vTaskDelete(NULL);
}

// ───────────────────────────────────────────────────────────────────────────
// Start/Stop TX task — same proven pattern as BLE Jammer
// ───────────────────────────────────────────────────────────────────────────
static void startTxTask() {
    bsTxTaskDone = false;
    bsTxTaskRunning = true;
    xTaskCreatePinnedToCore(bsTxTask, "BeaconTX", 8192, NULL, 1, &bsTxTaskHandle, 0);

    #if CYD_DEBUG
    Serial.printf("[BEACON] DUAL-CORE Started — CH: %d, Core 0 TX task launched\n", (int)bsChannel);
    #endif
}

static void stopTxTask() {
    bsTxTaskRunning = false;

    if (bsTxTaskHandle) {
        unsigned long waitStart = millis();
        while (!bsTxTaskDone && (millis() - waitStart < 500)) {
            vTaskDelay(10 / portTICK_PERIOD_MS);
        }
        bsTxTaskHandle = NULL;
    }

    #if CYD_DEBUG
    Serial.println("[BEACON] Core 0 TX task stopped");
    #endif
}

static void startNukeTxTask() {
    nukeCount = 0;
    nukeTxTaskDone = false;
    nukeTxTaskRunning = true;
    xTaskCreatePinnedToCore(nukeTxTask, "NukeTX", 8192, NULL, 1, &nukeTxTaskHandle, 0);

    #if CYD_DEBUG
    Serial.println("[BEACON] DUAL-CORE NUKE Started — Core 0 TX task launched");
    #endif
}

static void stopNukeTxTask() {
    nukeTxTaskRunning = false;

    if (nukeTxTaskHandle) {
        unsigned long waitStart = millis();
        while (!nukeTxTaskDone && (millis() - waitStart < 500)) {
            vTaskDelay(10 / portTICK_PERIOD_MS);
        }
        nukeTxTaskHandle = NULL;
    }

    #if CYD_DEBUG
    Serial.println("[BEACON] Core 0 NUKE TX task stopped");
    #endif
}

// State variables
static bool initialized = false;
static bool spamming = false;
static bool exitRequested = false;

// Glitch title
static void drawHeader() {
    drawGlitchText(SCALE_Y(55), "BEACON SPAM", fontStatus());
}

// Draw status header area (below glitch title)
static void drawStatusHeader() {
    const int statusY = SCALE_Y(64);
    // Clear status area
    tft.fillRect(0, statusY, SCREEN_WIDTH, 10, HALEHOUND_BLACK);

    // Channel display
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(5, statusY + 2);
    tft.print("CH:");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print((int)bsChannel);

    // Status
    tft.setCursor(SCALE_X(60), statusY + 2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.print("STATUS:");
    if (spamming) {
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.print("ACTIVE");
    } else {
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.print("IDLE");
    }

    // Beacon counter
    tft.setCursor(SCALE_X(160), statusY + 2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.print("TX:");
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.print((uint32_t)beaconCount);

    // Separator line
    tft.drawLine(0, statusY + 10, SCREEN_WIDTH, statusY + 10, HALEHOUND_VIOLET);
}

// Draw UI - HailCat Matrix Edition
static void drawUI() {
#define BS_ICON_SIZE 16
#define BS_ICON_NUM 5
    static int iconX[BS_ICON_NUM] = {SCALE_X(130), SCALE_X(160), SCALE_X(190), SCALE_X(220), 10};
    static int iconY = ICON_BAR_Y;

    // Icon bar background
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_DARK);

    // Draw bitmap icons
    tft.drawBitmap(iconX[4], iconY, bitmap_icon_go_back, BS_ICON_SIZE, BS_ICON_SIZE, HALEHOUND_MAGENTA);          // Back
    tft.drawBitmap(iconX[0], iconY, bitmap_icon_sort_down_minus, BS_ICON_SIZE, BS_ICON_SIZE, HALEHOUND_MAGENTA);  // CH-
    tft.drawBitmap(iconX[1], iconY, bitmap_icon_sort_up_plus, BS_ICON_SIZE, BS_ICON_SIZE, HALEHOUND_MAGENTA);     // CH+
    tft.drawBitmap(iconX[2], iconY, bitmap_icon_start, BS_ICON_SIZE, BS_ICON_SIZE,
                   spamming ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA);  // Start (highlight when active)
    tft.drawBitmap(iconX[3], iconY, bitmap_icon_nuke, BS_ICON_SIZE, BS_ICON_SIZE, HALEHOUND_MAGENTA);             // Nuke

    // Separator line
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);

    // Glitch title + status header
    drawHeader();
    drawStatusHeader();
}

void setup() {
    #if CYD_DEBUG
    Serial.println("[BEACON] Initializing Beacon Spammer...");
    #endif

    // Always redraw screen on entry
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawUI();
    spamming = false;
    exitRequested = false;
    beaconCount = 0;

    // Initialize Matrix rain
    initMatrixRain();

    // Skip hardware init if already done
    if (initialized) return;

    // Full teardown first — handles ANY prior WiFi state
    wifiCleanup();

    // Initialize WiFi in AP mode for TX with retry
    esp_err_t err;
    for (int attempt = 0; attempt < 3; attempt++) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            #if CYD_DEBUG
            Serial.printf("[BEACON] esp_wifi_init failed (0x%x), retry %d\n", err, attempt);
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
        break;
    }

    if (err != ESP_OK) {
        #if CYD_DEBUG
        Serial.println("[BEACON] FATAL: WiFi init failed after 3 attempts");
        #endif
        return;
    }

    esp_wifi_set_max_tx_power(82);       // Max TX power: 20.5 dBm
    esp_wifi_set_ps(WIFI_PS_NONE);       // Disable power saving for max throughput
    esp_wifi_set_promiscuous(true);

    esp_wifi_set_channel(bsChannel, WIFI_SECOND_CHAN_NONE);

    initialized = true;

    #if CYD_DEBUG
    Serial.println("[BEACON] Ready on channel " + String((int)bsChannel));
    #endif
}

void loop() {
    if (!initialized) return;

    // Update touch buttons
    touchButtonsUpdate();

    // ═══════════════════════════════════════════════════════════════════════
    // ICON BAR TOUCH HANDLING - With proper release detection
    // Icons at: CH- x=130, CH+ x=160, Start x=190, Nuke x=220, Back x=10
    // ═══════════════════════════════════════════════════════════════════════
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        // Icon bar area
        if (ty >= ICON_BAR_Y && ty <= ICON_BAR_BOTTOM + 4) {
            // Wait for touch release to prevent repeated triggers
            waitForTouchRelease();

            // Back icon at x=10
            if (tx >= 5 && tx <= 30) {
                exitRequested = true;
                return;
            }
            // CH- icon
            else if (tx >= SCALE_X(125) && tx <= SCALE_X(150)) {
                bsChannel = (bsChannel == 1) ? 14 : bsChannel - 1;
                // Channel change picked up by Core 0 task on next iteration
                if (!spamming) esp_wifi_set_channel(bsChannel, WIFI_SECOND_CHAN_NONE);
                drawStatusHeader();
            }
            // CH+ icon
            else if (tx >= SCALE_X(155) && tx <= SCALE_X(180)) {
                bsChannel = (bsChannel == 14) ? 1 : bsChannel + 1;
                // Channel change picked up by Core 0 task on next iteration
                if (!spamming) esp_wifi_set_channel(bsChannel, WIFI_SECOND_CHAN_NONE);
                drawStatusHeader();
            }
            // Start icon
            else if (tx >= SCALE_X(185) && tx <= SCALE_X(210)) {
                toggle();
                if (spamming) {
                    // Clear rain area and reinit
                    tft.fillRect(0, RAIN_AREA_TOP, SCREEN_WIDTH, RAIN_AREA_BOTTOM - RAIN_AREA_TOP, HALEHOUND_BLACK);
                    initMatrixRain();
                }
                drawUI();
            }
            // Nuke icon at right edge
            else if (tx >= (tft.width() - 25) && tx <= tft.width()) {
                // Stop normal TX task if running before entering nuke
                if (spamming) {
                    stopTxTask();
                    spamming = false;
                }
                nukeMode();
                // Restore screen after nuke
                tft.fillScreen(HALEHOUND_BLACK);
                drawStatusBar();
                drawUI();
                initMatrixRain();
            }
        }
    }

    // Also handle hardware BOOT button for back
    if (buttonPressed(BTN_BOOT)) {
        exitRequested = true;
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // MATRIX RAIN ANIMATION — Core 1 only (display), Core 0 handles TX
    // No more TX calls here — Core 0 task sends beacons at full speed
    // ═══════════════════════════════════════════════════════════════════════
    if (spamming) {
        // Update matrix rain animation (throttled for smooth display)
        if (millis() - lastRainUpdate > 30) {  // ~33fps
            updateMatrixRain();
            lastRainUpdate = millis();

            // Update beacon counter every 30ms — reads volatile beaconCount from Core 0
            drawStatusHeader();
        }
    }
}

void start() {
    spamming = true;
    startTxTask();
    #if CYD_DEBUG
    Serial.println("[BEACON] Spam STARTED — dual-core TX active");
    #endif
}

void stop() {
    stopTxTask();
    spamming = false;
    #if CYD_DEBUG
    Serial.println("[BEACON] Spam STOPPED — Core 0 TX task terminated");
    #endif
}

void toggle() {
    if (spamming) {
        stop();
    } else {
        spamming = true;
        beaconCount = 0;
        startTxTask();
        #if CYD_DEBUG
        Serial.println("[BEACON] Spam STARTED — dual-core TX active");
        #endif
    }
}

bool isSpamming() {
    return spamming;
}

void setChannel(int channel) {
    if (channel < 1) channel = 1;
    if (channel > 14) channel = 14;
    bsChannel = channel;
    // If not spamming, set directly. If spamming, Core 0 picks it up next iteration.
    if (!spamming) esp_wifi_set_channel(bsChannel, WIFI_SECOND_CHAN_NONE);
}

int getChannel() {
    return bsChannel;
}

void nukeMode() {
    #if CYD_DEBUG
    Serial.println("[BEACON] NUKE MODE ACTIVATED — dual-core");
    #endif

    // Clear screen and show NUKE header
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Mushroom cloud watermark — dark red, 200x200 fills the screen
    int nukeX = (SCREEN_WIDTH - NUKE_CLOUD_XL_WIDTH) / 2;
    int nukeY = (SCREEN_HEIGHT - NUKE_CLOUD_XL_HEIGHT) / 2 - 10;
    tft.drawBitmap(nukeX, nukeY, bitmap_nuke_cloud_xl, NUKE_CLOUD_XL_WIDTH, NUKE_CLOUD_XL_HEIGHT, HALEHOUND_RED_DARK);

    // NUKE MODE title with flashing effect
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(SCALE_X(30), SCALE_Y(25));
    tft.print("!! NUKE MODE !!");

    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(SCALE_X(50), SCALE_Y(50));
    tft.print("TAP TO EXIT");

    // Initialize nuke rain — MAXIMUM CHAOS, random X, insane speed
    initMatrixRain();
    for (int i = 0; i < RAIN_COLUMNS; i++) {
        rainDrops[i].x = random(5, SCREEN_WIDTH - 10);  // Random spread for density
        rainDrops[i].speed = random(6, 12);              // INSANE speed
        rainDrops[i].y = RAIN_AREA_TOP - random(10, 60); // Tight stagger — all at once
    }

    unsigned long lastCloudRedraw = 0;
    unsigned long lastUpdate = 0;
    unsigned long lastFlash = 0;
    bool flashState = false;

    // Launch Core 0 nuke TX task — it handles ALL packet building and TX
    startNukeTxTask();

    // ═══════════════════════════════════════════════════════════════════════
    // NUKE DISPLAY LOOP — Core 1 only (rain + cloud + flash + touch)
    // Core 0 is blasting packets nonstop in nukeTxTask
    // ═══════════════════════════════════════════════════════════════════════
    while (true) {
        // Check for touch to exit
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            waitForTouchRelease();  // Wait for release
            break;
        }

        // Check BOOT button for exit
        if (buttonPressed(BTN_BOOT)) {
            break;
        }

        // Update matrix rain (30ms throttle — full framerate, no TX stealing time)
        if (millis() - lastUpdate > 30) {
            updateMatrixRain();
            lastUpdate = millis();
        }

        // Redraw mushroom cloud every 500ms
        if (millis() - lastCloudRedraw > 500) {
            tft.drawBitmap(nukeX, nukeY, bitmap_nuke_cloud_xl, NUKE_CLOUD_XL_WIDTH, NUKE_CLOUD_XL_HEIGHT, HALEHOUND_RED_DARK);
            lastCloudRedraw = millis();
        }

        // Flash the title for chaos effect
        if (millis() - lastFlash > 200) {
            flashState = !flashState;
            tft.setTextSize(2);
            tft.setTextColor(flashState ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA);
            tft.setCursor(SCALE_X(30), SCALE_Y(25));
            tft.print("!! NUKE MODE !!");

            // Update nuke counter — reads volatile nukeCount from Core 0
            tft.setTextSize(1);
            tft.setTextColor(HALEHOUND_BRIGHT);
            tft.fillRect(0, SCALE_Y(50), SCREEN_WIDTH, 10, HALEHOUND_BLACK);
            tft.setCursor(10, SCALE_Y(50));
            tft.print("TX: ");
            tft.print((uint32_t)nukeCount);
            tft.print("  TAP TO EXIT");

            lastFlash = millis();
        }
    }

    // Stop Core 0 nuke TX task before returning
    stopNukeTxTask();

    #if CYD_DEBUG
    Serial.println("[BEACON] NUKE MODE DEACTIVATED — Core 0 TX task terminated");
    #endif
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    // Stop Core 0 TX task if running (normal or nuke)
    if (spamming || bsTxTaskRunning) {
        stopTxTask();
    }
    if (nukeTxTaskRunning) {
        stopNukeTxTask();
    }

    spamming = false;
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(NULL);
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(50);
    esp_wifi_stop();
    delay(50);
    initialized = false;
    exitRequested = false;

    #if CYD_DEBUG
    Serial.println("[BEACON] Cleanup complete — all Core 0 tasks terminated");
    #endif
}

}  // namespace BeaconSpammer
