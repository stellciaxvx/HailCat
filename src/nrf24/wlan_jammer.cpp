// ===========================================================================
// HailCat WLANJammer - split out of nrf24_attacks.cpp (Stage 4).
// Body is verbatim, including the namespace wrapper.
#include "nrf24/nrf24_common.h"
#include "nrf24_attacks.h"
#include "nrf24_config.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include <SPI.h>

// ===========================================================================

// ═══════════════════════════════════════════════════════════════════════════
// WLAN JAMMER - WiFi Channel Jammer
// ═══════════════════════════════════════════════════════════════════════════

namespace WLANJammer {

// WiFi channel mapping to NRF24 channels
static const uint8_t WIFI_CH_START[] = {1, 6, 11, 16, 21, 26, 31, 36, 41, 46, 51, 56, 61};
static const uint8_t WIFI_CH_END[] =   {23, 28, 33, 38, 43, 48, 53, 58, 63, 68, 73, 78, 83};
static const uint8_t WIFI_CH_CENTER[] = {12, 17, 22, 27, 32, 37, 42, 47, 52, 57, 62, 67, 72};

#define NUM_WIFI_CHANNELS 13
#define ALL_CHANNELS_MODE 0

// Display constants - INSANE EQUALIZER MODE
#define JAM_GRAPH_X 2
#define JAM_GRAPH_Y SCALE_Y(95)
#define JAM_GRAPH_WIDTH GRAPH_FULL_W
#define JAM_GRAPH_HEIGHT SCALE_Y(140)
#define JAM_NUM_BARS 85    // One bar per NRF channel (0-84 = WiFi range)

// Skull row for jammer feedback
#define JAM_SKULL_Y SCALE_Y(250)
#define JAM_SKULL_NUM 8

static volatile bool jammerActive = false;
static int currentWiFiChannel = ALL_CHANNELS_MODE;
static volatile int currentNRFChannel = 0;
static unsigned long lastDisplayTime = 0;
static bool exitRequested = false;
static bool uiInitialized = false;

static const int HOP_DELAY_US = 500;

static uint8_t signalLevels[13] = {0};
static int jamSkullFrame = 0;
static uint8_t channelHeat[JAM_NUM_BARS] = {0};  // Heat level for each NRF channel - EQUALIZER MODE!

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE JAMMER — FreeRTOS task on Core 0
// Same architecture as BLE Jammer & ProtoKill
// ═══════════════════════════════════════════════════════════════════════════
static TaskHandle_t wlanJamTaskHandle = NULL;
static volatile bool wlanJamTaskRunning = false;
static volatile bool wlanJamTaskDone = false;
static volatile int wlanJamChannel = ALL_CHANNELS_MODE;  // shadow of currentWiFiChannel

static void wlanJamTask(void* param) {
    // ALL SPI + NRF24 operations on core 0
    SPI.end();
    delay(2);
    SPI.begin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, NRF24_CSN);
    delay(5);

    if (!nrf24Radio.begin()) {
        Serial.println("[WLANJAMMER] Core 0: NRF24 begin() FAILED");
        wlanJamTaskDone = true;
        vTaskDelete(NULL);
        return;
    }

    // startConstCarrier — continuous wave, 100% duty cycle
    nrf24Radio.stopListening();
    nrf24Radio.setPALevel(RF24_PA_MAX);
    nrf24Radio.startConstCarrier(RF24_PA_MAX, 50);
    nrf24Radio.setAddressWidth(5);
    nrf24Radio.setPayloadSize(2);
    nrf24Radio.setDataRate(RF24_2MBPS);

    Serial.printf("[WLANJAMMER] Core 0: CW carrier active, isPVariant=%d\n",
                  nrf24Radio.isPVariant());

    int localHop = 1;
    int yieldCounter = 0;

    while (wlanJamTaskRunning) {
        int wifiCh = wlanJamChannel;

        localHop++;
        if (wifiCh == ALL_CHANNELS_MODE) {
            if (localHop > 83) localHop = 1;
        } else {
            if (localHop > WIFI_CH_END[wifiCh - 1] || localHop < WIFI_CH_START[wifiCh - 1]) {
                localHop = WIFI_CH_START[wifiCh - 1];
            }
        }

        nrf24Radio.setChannel(localHop);
        delayMicroseconds(HOP_DELAY_US);

        // Update shared state for display
        currentNRFChannel = localHop;

        // Feed watchdog
        yieldCounter++;
        if (yieldCounter >= 100) {
            yieldCounter = 0;
            vTaskDelay(1);
        }
    }

    // Cleanup on core 0 — full chip reinit required!
    // startConstCarrier() calls disableCRC(), setAutoAck(0), setRetries(0,0),
    // reUseTX(), and sets CONT_WAVE/PLL_LOCK test mode bits.
    // stopConstCarrier() only partially cleans up (never re-enables CRC).
    // begin() reinitializes ALL registers to known defaults.
    nrf24Radio.stopConstCarrier();
    nrf24Radio.begin();       // Full chip reinit — restores CRC, auto-ack, all registers
    nrf24Radio.powerDown();
    SPI.end();

    Serial.println("[WLANJAMMER] Core 0: Radio fully reset + powered down, SPI released");
    wlanJamTaskDone = true;
    vTaskDelete(NULL);
}

// Skull icons for jammer display
static const unsigned char* jamSkulls[] = {
    bitmap_icon_skull_wifi,
    bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_jammer,
    bitmap_icon_skull_subghz,
    bitmap_icon_skull_ir,
    bitmap_icon_skull_tools,
    bitmap_icon_skull_setting,
    bitmap_icon_skull_about
};

// Icon bar for jammer - uses start/stop icon
#define JAM_ICON_NUM 3
static int jamIconX[JAM_ICON_NUM] = {SCALE_X(90), SCALE_X(170), 10};
static const unsigned char* jamIcons[JAM_ICON_NUM] = {
    bitmap_icon_start,     // Toggle ON/OFF
    bitmap_icon_RIGHT,     // Next channel
    bitmap_icon_go_back    // Back
};

static int jamActiveIcon = -1;
static int jamAnimState = 0;
static unsigned long jamLastAnim = 0;

static void drawJamIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < JAM_ICON_NUM; i++) {
        if (jamIcons[i] != NULL) {
            tft.drawBitmap(jamIconX[i], ICON_BAR_Y, jamIcons[i], 16, 16, HALEHOUND_MAGENTA);
        }
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

static int checkJamIconTouch() {
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            for (int i = 0; i < JAM_ICON_NUM; i++) {
                if (tx >= jamIconX[i] - 5 && tx <= jamIconX[i] + 21) {
                    if (jamAnimState == 0) {
                        tft.drawBitmap(jamIconX[i], ICON_BAR_Y, jamIcons[i], 16, 16, TFT_BLACK);
                        jamAnimState = 1;
                        jamActiveIcon = i;
                        jamLastAnim = millis();
                    }
                    return i;
                }
            }
        }
    }
    return -1;
}

static int processJamIconAnim() {
    if (jamAnimState > 0 && millis() - jamLastAnim >= 50) {
        if (jamAnimState == 1) {
            tft.drawBitmap(jamIconX[jamActiveIcon], ICON_BAR_Y, jamIcons[jamActiveIcon], 16, 16, HALEHOUND_MAGENTA);
            jamAnimState = 2;
            int action = jamActiveIcon;
            jamLastAnim = millis();
            return action;
        } else if (jamAnimState == 2) {
            jamAnimState = 0;
            jamActiveIcon = -1;
        }
    }
    return -1;
}

// Old raw SPI functions removed — dual-core task handles all radio ops on core 0

static void drawHeader() {
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCALE_Y(50), TFT_BLACK);

    drawGlitchText(SCALE_Y(55), "WLAN JAMMER", &Nosifer_Regular10pt7b);

    if (jammerActive) {
        drawGlitchStatus(SCALE_Y(72), "JAMMING", HALEHOUND_HOTPINK);
    } else {
        drawGlitchStatus(SCALE_Y(72), "STANDBY", HALEHOUND_GUNMETAL);
    }

    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(10, SCALE_Y(70));
    if (currentWiFiChannel == ALL_CHANNELS_MODE) {
        tft.print("Mode: ALL WiFi Channels (1-13)");
    } else {
        int freq = 2407 + (currentWiFiChannel * 5);
        tft.printf("Mode: WiFi Ch %d (%d MHz)", currentWiFiChannel, freq);
    }

    tft.drawLine(0, SCALE_Y(85), SCREEN_WIDTH, SCALE_Y(85), HALEHOUND_HOTPINK);
}

static void drawChannelDisplay() {
    int channelY = SCALE_Y(90);
    tft.fillRect(JAM_GRAPH_X, channelY, JAM_GRAPH_WIDTH, 15, TFT_BLACK);

    tft.setTextSize(1);
    for (int ch = 1; ch <= 13; ch++) {
        int x = JAM_GRAPH_X + ((ch - 1) * JAM_GRAPH_WIDTH / 13);

        if (currentWiFiChannel == ALL_CHANNELS_MODE || currentWiFiChannel == ch) {
            if (jammerActive) {
                tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
            } else {
                tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
            }
        } else {
            tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
        }

        tft.setCursor(x + 2, channelY);
        if (ch < 10) {
            tft.printf(" %d", ch);
        } else {
            tft.printf("%d", ch);
        }
    }
}

// Forward declaration
static void drawJammerWiFiMarkers();

// Update channel heat levels - EQUALIZER MODE (85 bars!)
static void updateChannelHeat() {
    if (!jammerActive) {
        // Decay all channels when not jamming
        for (int i = 0; i < JAM_NUM_BARS; i++) {
            if (channelHeat[i] > 0) {
                channelHeat[i] = channelHeat[i] / 2;  // Fast decay when stopped
            }
        }
        return;
    }

    if (currentWiFiChannel == ALL_CHANNELS_MODE) {
        // ALL CHANNELS MODE - INSANE EQUALIZER
        // All bars dance because we're jamming EVERYTHING
        for (int i = 0; i < JAM_NUM_BARS; i++) {
            int dist = abs(i - currentNRFChannel);

            if (i == currentNRFChannel) {
                // Direct hit - MAX HEAT
                channelHeat[i] = 125;
            } else if (dist <= 6) {
                // Splash zone - strong heat with falloff
                int splash = 110 - (dist * 12);
                channelHeat[i] = (channelHeat[i] + splash) / 2;
            } else {
                // Background chaos - all bars dance randomly
                // Base 50-80 with random variation = visible activity everywhere
                int chaos = 50 + random(40);
                channelHeat[i] = (channelHeat[i] + chaos) / 2;
            }
        }
    } else {
        // SINGLE CHANNEL MODE - focused attack
        int startCh = WIFI_CH_START[currentWiFiChannel - 1];
        int endCh = WIFI_CH_END[currentWiFiChannel - 1];

        for (int i = 0; i < JAM_NUM_BARS; i++) {
            bool isTargeted = (i >= startCh && i <= endCh);
            bool isCurrentChannel = (i == currentNRFChannel);

            if (isCurrentChannel) {
                // Currently being hit - MAX HEAT
                channelHeat[i] = 125;
            } else if (isTargeted) {
                // In target range - keep warm with variation
                int baseHeat = 50 + random(30);
                int dist = abs(i - currentNRFChannel);
                int neighborBoost = (dist <= 2) ? (30 - dist * 10) : 0;
                int targetHeat = baseHeat + neighborBoost;
                channelHeat[i] = (channelHeat[i] + targetHeat) / 2;
            } else {
                // Not targeted - decay
                if (channelHeat[i] > 0) {
                    channelHeat[i] = (channelHeat[i] * 3) / 4;
                }
            }
        }
    }
}

static void drawJammerDisplay() {
    // Update heat levels first
    updateChannelHeat();

    // Clear display area
    tft.fillRect(JAM_GRAPH_X, JAM_GRAPH_Y, JAM_GRAPH_WIDTH, JAM_GRAPH_HEIGHT, TFT_BLACK);

    // Draw frame
    tft.drawRect(JAM_GRAPH_X - 1, JAM_GRAPH_Y - 1, JAM_GRAPH_WIDTH + 2, JAM_GRAPH_HEIGHT + 2, HALEHOUND_MAGENTA);

    int maxBarH = JAM_GRAPH_HEIGHT - 25;

    if (!jammerActive) {
        // Check if any heat remains (for decay animation)
        bool hasHeat = false;
        for (int i = 0; i < JAM_NUM_BARS; i++) {
            if (channelHeat[i] > 3) { hasHeat = true; break; }
        }

        if (!hasHeat) {
            // Fully stopped - show standby bars
            for (int i = 0; i < JAM_NUM_BARS; i++) {
                int x = JAM_GRAPH_X + (i * JAM_GRAPH_WIDTH / JAM_NUM_BARS);
                int barH = 8 + (i % 5) * 2;  // Slight variation
                int barY = JAM_GRAPH_Y + JAM_GRAPH_HEIGHT - barH - 10;
                tft.drawFastVLine(x, barY, barH, HALEHOUND_GUNMETAL);
                tft.drawFastVLine(x + 1, barY, barH, HALEHOUND_GUNMETAL);
            }

            // Standby text
            tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
            tft.setTextSize(1);
            tft.setCursor(JAM_GRAPH_X + 85, JAM_GRAPH_Y + 5);
            tft.print("STANDBY");

            // WiFi channel markers
            drawJammerWiFiMarkers();
            return;
        }
    }

    // DRAW THE EQUALIZER - 85 skinny bars of FIRE!
    for (int i = 0; i < JAM_NUM_BARS; i++) {
        int x = JAM_GRAPH_X + (i * JAM_GRAPH_WIDTH / JAM_NUM_BARS);
        uint8_t heat = channelHeat[i];

        // Bar height based on heat - MORE AGGRESSIVE scaling
        int barH = (heat * maxBarH) / 100;  // Taller bars!
        if (barH > maxBarH) barH = maxBarH;
        if (barH < 8) barH = 8;  // Higher minimum

        int barY = JAM_GRAPH_Y + JAM_GRAPH_HEIGHT - barH - 8;

        // Color based on heat - vibrant gradient from cyan to hot pink
        for (int y = 0; y < barH; y++) {
            float heightRatio = (float)y / (float)barH;
            float heatRatio = (float)heat / 125.0f;

            // More aggressive color gradient
            float ratio = heightRatio * (0.3f + heatRatio * 0.7f);
            if (ratio > 1.0f) ratio = 1.0f;

            // Cyan (0, 207, 255) -> Hot Pink (255, 28, 82)
            uint8_t r = (uint8_t)(ratio * 255);
            uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
            uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
            uint16_t color = tft.color565(r, g, b);

            tft.drawFastHLine(x, barY + barH - 1 - y, 2, color);
        }

        // Add glow effect at base for hot bars
        if (heat > 80) {
            tft.drawFastHLine(x, barY + barH, 2, HALEHOUND_HOTPINK);
            tft.drawFastHLine(x, barY + barH + 1, 2, tft.color565(128, 14, 41));
        }
    }

    // WiFi channel markers
    drawJammerWiFiMarkers();

    // Current frequency display
    if (jammerActive) {
        tft.fillRect(JAM_GRAPH_X + 50, JAM_GRAPH_Y + 2, 140, 12, TFT_BLACK);
        tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(JAM_GRAPH_X + 55, JAM_GRAPH_Y + 3);
        tft.printf(">>> %d MHz <<<", 2400 + currentNRFChannel);
    }
}

// Draw WiFi channel markers below the equalizer
static void drawJammerWiFiMarkers() {
    int markerY = JAM_GRAPH_Y + JAM_GRAPH_HEIGHT - 8;

    // Draw markers for channels 1, 6, 11, 13
    int x1 = JAM_GRAPH_X + (12 * JAM_GRAPH_WIDTH / JAM_NUM_BARS);
    int x6 = JAM_GRAPH_X + (37 * JAM_GRAPH_WIDTH / JAM_NUM_BARS);
    int x11 = JAM_GRAPH_X + (62 * JAM_GRAPH_WIDTH / JAM_NUM_BARS);
    int x13 = JAM_GRAPH_X + (72 * JAM_GRAPH_WIDTH / JAM_NUM_BARS);

    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(x1 - 2, markerY);
    tft.print("1");
    tft.setCursor(x6 - 2, markerY);
    tft.print("6");
    tft.setCursor(x11 - 4, markerY);
    tft.print("11");
    tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
    tft.setCursor(x13 - 4, markerY);
    tft.print("13");
}

static void drawJammerSkulls() {
    // Skull row at bottom - visual feedback
    int skullStartX = 10;
    int skullSpacing = SCALE_X(28);

    for (int i = 0; i < JAM_SKULL_NUM; i++) {
        int x = skullStartX + (i * skullSpacing);
        tft.fillRect(x, JAM_SKULL_Y, 16, 16, TFT_BLACK);

        uint16_t color;
        if (jammerActive) {
            // Animated wave when jamming - hot pink to cyan
            int phase = (jamSkullFrame + i) % 8;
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
            color = HALEHOUND_GUNMETAL;  // Gray when inactive
        }

        tft.drawBitmap(x, JAM_SKULL_Y, jamSkulls[i], 16, 16, color);
    }

    // Status text next to skulls
    tft.fillRect(skullStartX + (JAM_SKULL_NUM * skullSpacing), JAM_SKULL_Y, 50, 16, TFT_BLACK);
    tft.setTextColor(jammerActive ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(skullStartX + (JAM_SKULL_NUM * skullSpacing) + 5, JAM_SKULL_Y + 4);
    tft.print(jammerActive ? "TX!" : "OFF");

    jamSkullFrame++;
}

static void startJamming() {
    wlanJamChannel = currentWiFiChannel;
    wlanJamTaskDone = false;
    jammerActive = true;

    wlanJamTaskRunning = true;
    xTaskCreatePinnedToCore(wlanJamTask, "WLANJam", 8192, NULL, 1, &wlanJamTaskHandle, 0);

    Serial.printf("[WLANJAMMER] DUAL-CORE Started - WiFi Ch: %s, Core0 task launched\n",
                  currentWiFiChannel == ALL_CHANNELS_MODE ? "ALL" : String(currentWiFiChannel).c_str());
}

static void stopJamming() {
    wlanJamTaskRunning = false;

    if (wlanJamTaskHandle) {
        unsigned long waitStart = millis();
        while (!wlanJamTaskDone && (millis() - waitStart < 500)) {
            vTaskDelay(10 / portTICK_PERIOD_MS);
        }
        wlanJamTaskHandle = NULL;
    }

    jammerActive = false;
    Serial.println("[WLANJAMMER] Stopped — core 0 task terminated");
}

void wlanjammerSetup() {
    exitRequested = false;
    jammerActive = false;
    currentWiFiChannel = ALL_CHANNELS_MODE;
    currentNRFChannel = 0;
    jamAnimState = 0;
    jamActiveIcon = -1;
    jamSkullFrame = 0;
    memset(channelHeat, 0, sizeof(channelHeat));

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawJamIconBar();

    // Quick check that NRF24 is present (jam task does full init on core 0)
    SPI.begin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, NRF24_CSN);
    nrf24Radio.begin();
    if (!nrf24Radio.isChipConnected()) {
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setTextSize(2);
        drawCenteredText(100, "NRF24 NOT FOUND", HALEHOUND_HOTPINK, 2);
        tft.setTextSize(1);
        drawCenteredText(130, "Check wiring:", HALEHOUND_MAGENTA, 1);
        drawCenteredText(145, ("CE=GPIO" + String(NRF24_CE) + " CSN=GPIO" + String(NRF24_CSN)).c_str(), HALEHOUND_MAGENTA, 1);
        uiInitialized = false;
        return;
    }

    memset(signalLevels, 0, sizeof(signalLevels));

    drawHeader();
    drawChannelDisplay();
    drawJammerDisplay();
    drawJammerSkulls();

    lastDisplayTime = millis();
    uiInitialized = true;

    #if CYD_DEBUG
    Serial.println("[WLANJAMMER] NRF24 initialized successfully");
    #endif
}

void wlanjammerLoop() {
    if (!uiInitialized) {
        touchButtonsUpdate();
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty) || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            exitRequested = true;
        }
        return;
    }

    touchButtonsUpdate();

    // Direct touch check with touch release handling
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            // Back icon (x=10)
            if (tx < 40) {
                if (jammerActive) stopJamming();
                exitRequested = true;
                return;
            }
            // Toggle icon
            if (tx >= jamIconX[0] - 10 && tx < jamIconX[0] + 30) {
                // Wait for touch release
                waitForTouchRelease();
                delay(200);
                if (jammerActive) stopJamming(); else startJamming();
                drawHeader();
                drawChannelDisplay();
                return;
            }
            // Next channel icon
            if (tx >= jamIconX[1] - 10 && tx < jamIconX[1] + 30) {
                // Wait for touch release
                waitForTouchRelease();
                delay(200);
                currentWiFiChannel++;
                if (currentWiFiChannel > 13) currentWiFiChannel = ALL_CHANNELS_MODE;
                wlanJamChannel = currentWiFiChannel;  // sync to jam task
                drawHeader();
                drawChannelDisplay();
                return;
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        if (jammerActive) stopJamming();
        exitRequested = true;
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // JAMMING ENGINE RUNS ON CORE 0 — display runs here on core 1
    // Full equalizer + skulls at full speed, zero impact on jamming
    // ═══════════════════════════════════════════════════════════════════════

    // Update display
    if (millis() - lastDisplayTime >= 80) {
        drawJammerDisplay();
        drawJammerSkulls();
        lastDisplayTime = millis();
    }
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    if (jammerActive || wlanJamTaskRunning) {
        stopJamming();
    }
    exitRequested = false;
    uiInitialized = false;
}

}  // namespace WLANJammer
