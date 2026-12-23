// ===========================================================================
// HailCat ProtoKill - split out of nrf24_attacks.cpp (Stage 4).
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
// PROTO KILL - Multi-Protocol Jammer
// ═══════════════════════════════════════════════════════════════════════════

namespace ProtoKill {

enum OperationMode {
    BLE_MODULE,
    Bluetooth_MODULE,
    WiFi_MODULE,
    VIDEO_TX_MODULE,
    RC_MODULE,
    USB_WIRELESS_MODULE,
    ZIGBEE_MODULE,
    NRF24_MODULE
};

static OperationMode currentMode = WiFi_MODULE;
static volatile bool jammerActive = false;
static bool exitRequested = false;
static bool uiInitialized = false;

// Channel arrays for different protocols
static const byte bluetooth_channels[] = {32, 34, 46, 48, 50, 52, 0, 1, 2, 4, 6, 8, 22, 24, 26, 28, 30, 74, 76, 78, 80};
static const byte ble_channels[] = {2, 26, 80};
static const byte WiFi_channels[] = {
    2, 7, 12, 17, 22,     // WiFi Ch 1 (2412MHz ±11MHz)
    27, 32, 37, 42, 47,   // WiFi Ch 6 (2437MHz ±11MHz)
    52, 57, 62, 67, 72    // WiFi Ch 11 (2462MHz ±11MHz)
};
static const byte usbWireless_channels[] = {40, 50, 60};
static const byte videoTransmitter_channels[] = {70, 75, 80};
static const byte rc_channels[] = {10, 30, 50, 70};
static const byte zigbee_channels[] = {5, 25, 50, 75};
static const byte nrf24_channels[] = {76, 78, 79};

// ═══════════════════════════════════════════════════════════════════════════
// ADAPTIVE DWELL — same pattern as BLE Jammer
// Target ~1.5ms sweep regardless of channel count
// ═══════════════════════════════════════════════════════════════════════════
struct PkJamMode {
    const byte* channels;
    int count;
    int dwellUs;
};
static const PkJamMode pkModes[] = {
    {ble_channels,              3, 500},   //  3ch × 500us = 1.50ms
    {bluetooth_channels,       21,  71},   // 21ch ×  71us = 1.49ms
    {WiFi_channels,            15, 100},   // 15ch × 100us = 1.50ms
    {videoTransmitter_channels, 3, 500},   //  3ch × 500us = 1.50ms
    {rc_channels,               4, 375},   //  4ch × 375us = 1.50ms
    {usbWireless_channels,      3, 500},   //  3ch × 500us = 1.50ms
    {zigbee_channels,           4, 375},   //  4ch × 375us = 1.50ms
    {nrf24_channels,            3, 500}    //  3ch × 500us = 1.50ms
};

// Forward declaration (defined later in UI section)
static const char* getModeString(OperationMode mode);

// Shared state — written by jam task on core 0, read by display on core 1
static volatile int pkCurrentChannel = 0;
static volatile int pkHitCount = 0;

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE JAMMER — FreeRTOS task on Core 0
// Same architecture as BLE Jammer: NRF24 on VSPI (core 0), display on HSPI (core 1)
// ═══════════════════════════════════════════════════════════════════════════
static TaskHandle_t pkJamTaskHandle = NULL;
static volatile bool pkJamTaskRunning = false;
static volatile bool pkJamTaskDone = false;
static volatile int pkJamModeIndex = 2;  // shadow of currentMode for jam task

static void pkJamTask(void* param) {
    // ALL SPI + NRF24 operations on core 0
    SPI.end();
    delay(2);
    SPI.begin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, NRF24_CSN);
    delay(5);

    if (!nrf24Radio.begin()) {
        Serial.println("[PROTOKILL] Core 0: NRF24 begin() FAILED");
        pkJamTaskDone = true;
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

    Serial.printf("[PROTOKILL] Core 0: CW carrier active, isPVariant=%d\n",
                  nrf24Radio.isPVariant());

    int localHop = 0;
    int yieldCounter = 0;

    while (pkJamTaskRunning) {
        int modeIdx = pkJamModeIndex;
        const PkJamMode& m = pkModes[modeIdx];

        localHop++;
        if (localHop >= m.count) localHop = 0;

        uint8_t ch = m.channels[localHop];
        nrf24Radio.setChannel(ch);
        delayMicroseconds(m.dwellUs);

        // Update shared state for display
        pkCurrentChannel = ch;
        pkHitCount++;

        // Feed watchdog
        yieldCounter++;
        if (yieldCounter >= 100) {
            yieldCounter = 0;
            vTaskDelay(1);
        }
    }

    // Cleanup on core 0 — full chip reinit required (same as WLAN Jammer)
    nrf24Radio.stopConstCarrier();
    nrf24Radio.begin();       // Full chip reinit — restores CRC, auto-ack, all registers
    nrf24Radio.powerDown();
    SPI.end();

    Serial.println("[PROTOKILL] Core 0: Radio fully reset + powered down, SPI released");
    pkJamTaskDone = true;
    vTaskDelete(NULL);
}

static void pkStartJamming() {
    pkHitCount = 0;
    pkJamModeIndex = (int)currentMode;
    pkJamTaskDone = false;
    jammerActive = true;

    pkJamTaskRunning = true;
    xTaskCreatePinnedToCore(pkJamTask, "ProtoKill", 8192, NULL, 1, &pkJamTaskHandle, 0);

    Serial.printf("[PROTOKILL] DUAL-CORE Started - Mode: %s, Core0 task launched\n",
                  getModeString(currentMode));
}

static void pkStopJamming() {
    pkJamTaskRunning = false;

    if (pkJamTaskHandle) {
        unsigned long waitStart = millis();
        while (!pkJamTaskDone && (millis() - waitStart < 500)) {
            vTaskDelay(10 / portTICK_PERIOD_MS);
        }
        pkJamTaskHandle = NULL;
    }

    jammerActive = false;
    Serial.println("[PROTOKILL] Stopped — core 0 task terminated");
}

#define PK_LINE_HEIGHT 12
#define PK_MAX_LINES 15

static String pkBuffer[PK_MAX_LINES];
static uint16_t pkBufferColor[PK_MAX_LINES];
static int pkIndex = 0;

// Icon bar for proto kill
#define PK_ICON_NUM 4
static int pkIconX[PK_ICON_NUM] = {SCALE_X(50), SCALE_X(130), SCALE_X(170), 10};
static const unsigned char* pkIcons[PK_ICON_NUM] = {
    bitmap_icon_start,     // Toggle ON/OFF
    bitmap_icon_RIGHT,     // Mode +
    bitmap_icon_LEFT,      // Mode -
    bitmap_icon_go_back    // Back
};

static int pkActiveIcon = -1;
static int pkAnimState = 0;
static unsigned long pkLastAnim = 0;

static void drawPkIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < PK_ICON_NUM; i++) {
        if (pkIcons[i] != NULL) {
            tft.drawBitmap(pkIconX[i], ICON_BAR_Y, pkIcons[i], 16, 16, HALEHOUND_MAGENTA);
        }
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

static int checkPkIconTouch() {
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            for (int i = 0; i < PK_ICON_NUM; i++) {
                if (tx >= pkIconX[i] - 5 && tx <= pkIconX[i] + 21) {
                    if (pkAnimState == 0) {
                        tft.drawBitmap(pkIconX[i], ICON_BAR_Y, pkIcons[i], 16, 16, TFT_BLACK);
                        pkAnimState = 1;
                        pkActiveIcon = i;
                        pkLastAnim = millis();
                    }
                    return i;
                }
            }
        }
    }
    return -1;
}

static int processPkIconAnim() {
    if (pkAnimState > 0 && millis() - pkLastAnim >= 50) {
        if (pkAnimState == 1) {
            tft.drawBitmap(pkIconX[pkActiveIcon], ICON_BAR_Y, pkIcons[pkActiveIcon], 16, 16, HALEHOUND_MAGENTA);
            pkAnimState = 2;
            int action = pkActiveIcon;
            pkLastAnim = millis();
            return action;
        } else if (pkAnimState == 2) {
            pkAnimState = 0;
            pkActiveIcon = -1;
        }
    }
    return -1;
}

// ═══════════════════════════════════════════════════════════════════════════
// PROTO KILL - Complete UI Redesign
// 85-bar equalizer, big protocol display, no diagnostic log clutter
// ═══════════════════════════════════════════════════════════════════════════

static const char* getModeString(OperationMode mode) {
    switch (mode) {
        case BLE_MODULE:          return "BLE";
        case Bluetooth_MODULE:    return "BLUETOOTH";
        case WiFi_MODULE:         return "WIFI";
        case USB_WIRELESS_MODULE: return "USB";
        case VIDEO_TX_MODULE:     return "VIDEO TX";
        case RC_MODULE:           return "RC";
        case ZIGBEE_MODULE:       return "ZIGBEE";
        case NRF24_MODULE:        return "NRF24";
        default:                  return "UNKNOWN";
    }
}

// Old raw SPI functions removed — dual-core task handles all radio ops on core 0

// ═══════════════════════════════════════════════════════════════════════════
// EQUALIZER SYSTEM - 85 bars like WLAN Jammer
// ═══════════════════════════════════════════════════════════════════════════

#define PK_NUM_BARS      85
#define PK_GRAPH_X       5
#define PK_GRAPH_Y       SCALE_Y(160)
#define PK_GRAPH_WIDTH   GRAPH_PADDED_W
#define PK_GRAPH_HEIGHT  (SCREEN_HEIGHT - PK_GRAPH_Y - 5)

static uint8_t pkChannelHeat[PK_NUM_BARS] = {0};
static unsigned long pkLastUpdate = 0;

// Get channel array and size for current protocol
static void getProtocolChannels(OperationMode mode, const byte** channels, int* numChannels) {
    switch (mode) {
        case BLE_MODULE:
            *channels = ble_channels;
            *numChannels = sizeof(ble_channels);
            break;
        case Bluetooth_MODULE:
            *channels = bluetooth_channels;
            *numChannels = sizeof(bluetooth_channels);
            break;
        case WiFi_MODULE:
            *channels = WiFi_channels;
            *numChannels = sizeof(WiFi_channels);
            break;
        case USB_WIRELESS_MODULE:
            *channels = usbWireless_channels;
            *numChannels = sizeof(usbWireless_channels);
            break;
        case VIDEO_TX_MODULE:
            *channels = videoTransmitter_channels;
            *numChannels = sizeof(videoTransmitter_channels);
            break;
        case RC_MODULE:
            *channels = rc_channels;
            *numChannels = sizeof(rc_channels);
            break;
        case ZIGBEE_MODULE:
            *channels = zigbee_channels;
            *numChannels = sizeof(zigbee_channels);
            break;
        case NRF24_MODULE:
            *channels = nrf24_channels;
            *numChannels = sizeof(nrf24_channels);
            break;
        default:
            *channels = WiFi_channels;
            *numChannels = sizeof(WiFi_channels);
    }
}

// Update heat levels for equalizer
static void updatePkHeat() {
    if (!jammerActive) {
        // Decay when not jamming
        for (int i = 0; i < PK_NUM_BARS; i++) {
            if (pkChannelHeat[i] > 0) {
                pkChannelHeat[i] = pkChannelHeat[i] / 2;
            }
        }
        return;
    }

    // Get channels for current protocol
    const byte* channels;
    int numChannels;
    getProtocolChannels(currentMode, &channels, &numChannels);

    // All protocol channels get activity
    for (int i = 0; i < PK_NUM_BARS; i++) {
        int dist = abs(i - pkCurrentChannel);

        if (i == pkCurrentChannel) {
            // Direct hit - MAX HEAT
            pkChannelHeat[i] = 125;
        } else if (dist <= 5) {
            // Splash zone
            int splash = 100 - (dist * 15);
            pkChannelHeat[i] = (pkChannelHeat[i] + splash) / 2;
        } else {
            // Check if this bar is near any protocol channel
            bool nearTarget = false;
            for (int c = 0; c < numChannels; c++) {
                if (abs(i - channels[c]) <= 3) {
                    nearTarget = true;
                    break;
                }
            }
            if (nearTarget) {
                // Background activity on protocol channels
                int chaos = 40 + random(30);
                pkChannelHeat[i] = (pkChannelHeat[i] + chaos) / 2;
            } else {
                // Decay non-target areas
                if (pkChannelHeat[i] > 0) {
                    pkChannelHeat[i] = (pkChannelHeat[i] * 3) / 4;
                }
            }
        }
    }
}

// Draw protocol channel markers at bottom of equalizer
static void drawPkChannelMarkers() {
    const byte* channels;
    int numChannels;
    getProtocolChannels(currentMode, &channels, &numChannels);

    int markerY = PK_GRAPH_Y + PK_GRAPH_HEIGHT - 8;

    for (int c = 0; c < numChannels; c++) {
        int x = PK_GRAPH_X + (channels[c] * PK_GRAPH_WIDTH / PK_NUM_BARS);
        tft.drawFastVLine(x, markerY, 6, HALEHOUND_MAGENTA);
        tft.drawFastVLine(x + 1, markerY, 6, HALEHOUND_MAGENTA);
    }
}

// Draw the full equalizer display
static void drawPkEqualizer() {
    updatePkHeat();

    // Clear display area
    tft.fillRect(PK_GRAPH_X, PK_GRAPH_Y, PK_GRAPH_WIDTH, PK_GRAPH_HEIGHT, TFT_BLACK);

    // Draw frame
    tft.drawRect(PK_GRAPH_X - 1, PK_GRAPH_Y - 1, PK_GRAPH_WIDTH + 2, PK_GRAPH_HEIGHT + 2, HALEHOUND_MAGENTA);

    int maxBarH = PK_GRAPH_HEIGHT - 20;

    if (!jammerActive) {
        // Check for remaining heat (decay animation)
        bool hasHeat = false;
        for (int i = 0; i < PK_NUM_BARS; i++) {
            if (pkChannelHeat[i] > 3) { hasHeat = true; break; }
        }

        if (!hasHeat) {
            // Standby - show idle bars
            for (int i = 0; i < PK_NUM_BARS; i++) {
                int x = PK_GRAPH_X + (i * PK_GRAPH_WIDTH / PK_NUM_BARS);
                int barH = 6 + (i % 4) * 2;
                int barY = PK_GRAPH_Y + PK_GRAPH_HEIGHT - barH - 12;
                tft.drawFastVLine(x, barY, barH, HALEHOUND_GUNMETAL);
                tft.drawFastVLine(x + 1, barY, barH, HALEHOUND_GUNMETAL);
            }

            // Standby text
            tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
            tft.setTextSize(2);
            tft.setCursor(PK_GRAPH_X + 65, PK_GRAPH_Y + 50);
            tft.print("STANDBY");
            tft.setTextSize(1);

            drawPkChannelMarkers();
            return;
        }
    }

    // DRAW THE EQUALIZER - 85 bars of FIRE!
    for (int i = 0; i < PK_NUM_BARS; i++) {
        int x = PK_GRAPH_X + (i * PK_GRAPH_WIDTH / PK_NUM_BARS);
        uint8_t heat = pkChannelHeat[i];

        // Bar height based on heat
        int barH = (heat * maxBarH) / 100;
        if (barH > maxBarH) barH = maxBarH;
        if (barH < 6) barH = 6;

        int barY = PK_GRAPH_Y + PK_GRAPH_HEIGHT - barH - 12;

        // Color gradient from cyan to hot pink
        for (int y = 0; y < barH; y++) {
            float heightRatio = (float)y / (float)barH;
            float heatRatio = (float)heat / 125.0f;
            float ratio = heightRatio * (0.3f + heatRatio * 0.7f);
            if (ratio > 1.0f) ratio = 1.0f;

            // Cyan -> Hot Pink gradient
            uint8_t r = (uint8_t)(ratio * 255);
            uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
            uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
            uint16_t color = tft.color565(r, g, b);

            tft.drawFastHLine(x, barY + barH - 1 - y, 2, color);
        }

        // Glow at base for hot bars
        if (heat > 80) {
            tft.drawFastHLine(x, barY + barH, 2, HALEHOUND_HOTPINK);
            tft.drawFastHLine(x, barY + barH + 1, 2, tft.color565(128, 14, 41));
        }
    }

    // Channel markers
    drawPkChannelMarkers();
}

// ═══════════════════════════════════════════════════════════════════════════
// MAIN UI DRAWING - FreeMonoBold fonts for terminal/hacker look
// ═══════════════════════════════════════════════════════════════════════════

// Helper to draw centered FreeFont text
static void pkDrawFreeFont(int y, const char* text, uint16_t color, const GFXfont* font) {
    tft.setFreeFont(font);
    tft.setTextColor(color, TFT_BLACK);

    // Calculate width for centering using textWidth()
    int w = tft.textWidth(text);
    int x = (SCREEN_WIDTH - w) / 2;
    if (x < 0) x = 0;

    tft.setCursor(x, y);
    tft.print(text);

    // Reset to default font
    tft.setFreeFont(NULL);
}

static void drawPkMainUI() {
    // Clear main area
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCALE_Y(122), TFT_BLACK);

    // Title line
    tft.drawLine(0, CONTENT_Y_START, SCREEN_WIDTH, CONTENT_Y_START, HALEHOUND_HOTPINK);
    tft.setFreeFont(NULL);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setCursor(SCALE_X(75), SCALE_Y(45));
    tft.print("PROTO KILL");
    tft.drawLine(0, SCALE_Y(56), SCREEN_WIDTH, SCALE_Y(56), HALEHOUND_HOTPINK);

    // Rounded frame for main content
    tft.drawRoundRect(10, SCALE_Y(60), CONTENT_INNER_W, SCALE_Y(70), 8, HALEHOUND_VIOLET);
    tft.drawRoundRect(11, SCALE_Y(61), CONTENT_INNER_W - 2, SCALE_Y(68), 7, HALEHOUND_GUNMETAL);

    // Protocol Name - StellaMystica 18pt with glitch effect
    tft.fillRect(15, SCALE_Y(65), CONTENT_INNER_W - 10, SCALE_Y(30), TFT_BLACK);
    drawGlitchTitle(SCALE_Y(90), getModeString(currentMode));

    // Status - StellaMystica 14pt
    tft.fillRect(15, SCALE_Y(100), CONTENT_INNER_W - 10, SCALE_Y(25), TFT_BLACK);
    if (jammerActive) {
        drawGlitchStatus(SCALE_Y(120), "JAMMING", HALEHOUND_HOTPINK);
    } else {
        drawGlitchStatus(SCALE_Y(120), "STANDBY", HALEHOUND_GUNMETAL);
    }

    // Stats line - default font
    tft.setFreeFont(NULL);
    tft.fillRect(0, SCALE_Y(135), SCREEN_WIDTH, 20, TFT_BLACK);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(SCALE_X(35), SCALE_Y(140));
    tft.printf("CH: %03d", pkCurrentChannel);
    tft.setCursor(SCALE_X(130), SCALE_Y(140));
    tft.printf("HITS: %d", pkHitCount);

    // Separator before equalizer
    tft.drawLine(0, SCALE_Y(155), SCREEN_WIDTH, SCALE_Y(155), HALEHOUND_HOTPINK);
}

static void updatePkStats() {
    // Only update stats line (fast partial update)
    tft.setFreeFont(NULL);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);

    // Channel
    tft.fillRect(SCALE_X(35), SCALE_Y(140), SCALE_W(70), 10, TFT_BLACK);
    tft.setCursor(SCALE_X(35), SCALE_Y(140));
    tft.printf("CH: %03d", pkCurrentChannel);

    // Hits
    tft.fillRect(SCALE_X(130), SCALE_Y(140), SCALE_W(100), 10, TFT_BLACK);
    tft.setCursor(SCALE_X(130), SCALE_Y(140));
    tft.printf("HITS: %d", pkHitCount);
}

static void updatePkStatus() {
    // Clear inside the frame and redraw
    tft.fillRect(15, SCALE_Y(65), CONTENT_INNER_W - 10, SCALE_Y(60), TFT_BLACK);

    // Protocol Name
    drawGlitchTitle(SCALE_Y(90), getModeString(currentMode));

    // Status
    if (jammerActive) {
        drawGlitchStatus(SCALE_Y(120), "JAMMING", HALEHOUND_HOTPINK);
    } else {
        drawGlitchStatus(SCALE_Y(120), "STANDBY", HALEHOUND_GUNMETAL);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SETUP AND LOOP
// ═══════════════════════════════════════════════════════════════════════════

void prokillSetup() {
    exitRequested = false;
    jammerActive = false;
    currentMode = WiFi_MODULE;
    pkHitCount = 0;
    pkCurrentChannel = 0;

    // Clear heat
    for (int i = 0; i < PK_NUM_BARS; i++) {
        pkChannelHeat[i] = 0;
    }

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawPkIconBar();

    // Quick check that NRF24 is present (jam task does full init on core 0)
    SPI.begin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, NRF24_CSN);
    nrf24Radio.begin();
    if (!nrf24Radio.isChipConnected()) {
        tft.setTextSize(2);
        drawCenteredText(100, "NRF24 NOT FOUND", HALEHOUND_HOTPINK, 2);
        tft.setTextSize(1);
        drawCenteredText(130, "Check wiring:", HALEHOUND_MAGENTA, 1);
        drawCenteredText(145, ("CE=GPIO" + String(NRF24_CE) + " CSN=GPIO" + String(NRF24_CSN)).c_str(), HALEHOUND_MAGENTA, 1);
        uiInitialized = false;
        return;
    }

    drawPkMainUI();
    drawPkEqualizer();

    uiInitialized = true;

    #if CYD_DEBUG
    Serial.println("[PROTOKILL] NRF24 initialized successfully");
    #endif
}

void prokillLoop() {
    if (!uiInitialized) {
        touchButtonsUpdate();
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty) || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            exitRequested = true;
        }
        return;
    }

    touchButtonsUpdate();

    // Touch handling
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            // Back icon (x=10)
            if (tx < 40) {
                if (jammerActive) pkStopJamming();
                exitRequested = true;
                return;
            }
            // Toggle icon (x=50)
            if (tx >= 40 && tx < 100) {
                if (jammerActive) {
                    pkStopJamming();
                } else {
                    pkStartJamming();
                }
                updatePkStatus();
                waitForTouchRelease();
            }
            // Mode + icon (x=130)
            if (tx >= 100 && tx < 170) {
                currentMode = static_cast<OperationMode>((currentMode + 1) % 8);
                pkJamModeIndex = (int)currentMode;  // sync to jam task
                updatePkStatus();
                waitForTouchRelease();
            }
            // Mode - icon (x=170)
            if (tx >= 170) {
                currentMode = static_cast<OperationMode>((currentMode == 0) ? 7 : (currentMode - 1));
                pkJamModeIndex = (int)currentMode;  // sync to jam task
                updatePkStatus();
                waitForTouchRelease();
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        if (jammerActive) pkStopJamming();
        exitRequested = true;
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // JAMMING ENGINE RUNS ON CORE 0 — display runs here on core 1
    // Full equalizer + stats at full speed, zero impact on jamming
    // ═══════════════════════════════════════════════════════════════════════
    unsigned long displayInterval = jammerActive ? 80 : 30;
    if (millis() - pkLastUpdate >= displayInterval) {
        pkLastUpdate = millis();
        updatePkStats();
        drawPkEqualizer();
    }
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    if (jammerActive || pkJamTaskRunning) {
        pkStopJamming();
    }
    exitRequested = false;
    uiInitialized = false;
}

}  // namespace ProtoKill
