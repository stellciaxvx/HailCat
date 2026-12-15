// ===========================================================================
// HailCat SubJammer - split out of subghz_attacks.cpp (Stage 4).
// Body is verbatim, including the namespace wrapper.
#include "subghz/subghz_common.h"
#include "subghz_attacks.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "spi_manager.h"
#include "icon.h"
#include "skull_bg.h"
#include <EEPROM.h>
#include <arduinoFFT.h>

// ===========================================================================

// ═══════════════════════════════════════════════════════════════════════════
// ═══════════════════════════════════════════════════════════════════════════
// SUBGHZ JAMMER IMPLEMENTATION - WLAN Jammer Style UI
// Equalizer bars, skull row, gradient heat map
// ═══════════════════════════════════════════════════════════════════════════

namespace SubJammer {

// Frequency list (same as ReplayAttack)
static const float frequencyListMHz[] = {
    300.000, 303.875, 304.250, 310.000, 315.000, 318.000,
    390.000, 418.000, 433.075, 433.420, 433.920, 434.420,
    434.775, 438.900, 868.350, 915.000, 925.000
};
static const int frequencyCount = sizeof(frequencyListMHz) / sizeof(frequencyListMHz[0]);

// ═══════════════════════════════════════════════════════════════════════════
// DISPLAY CONSTANTS - INSANE EQUALIZER MODE (85 skinny bars!)
// Matches WLAN Jammer bar style exactly
// ═══════════════════════════════════════════════════════════════════════════
#define SJ_GRAPH_X 2
#define SJ_GRAPH_Y SCALE_Y(95)
#define SJ_GRAPH_WIDTH GRAPH_FULL_W
#define SJ_GRAPH_HEIGHT SCALE_Y(140)
#define SJ_NUM_BARS 85       // 85 skinny bars - same density as WLAN Jammer
// Each freq maps to a bar: barIdx = freqIndex * 85 / 17 = freqIndex * 5
#define SJ_FREQ_TO_BAR(f) ((f) * SJ_NUM_BARS / 17)

// Skull rows for jammer feedback - 3 rows of 8 = 24 skulls!
#define SJ_SKULL_Y SCALE_Y(250)
#define SJ_SKULL_ROWS 3
#define SJ_SKULL_ROW_SPACING SCALE_Y(18)
#define SJ_SKULL_NUM 8

// ═══════════════════════════════════════════════════════════════════════════
// STATE VARIABLES
// ═══════════════════════════════════════════════════════════════════════════
static bool initialized = false;
static bool exitRequested = false;
static volatile bool jamming = false;
static volatile bool continuousMode = true;   // true = carrier, false = noise
static volatile bool autoSweep = false;
static volatile int currentFreqIndex = 10;    // Default to 433.920 MHz
static volatile unsigned long lastSweepTime = 0;
static unsigned long lastDisplayTime = 0;
static volatile bool freqChanged = false;     // Core 1 sets, Core 0 reads

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE TASK MANAGEMENT
// Core 0: CC1101 TX engine (frequency sweep + jam signal)
// Core 1: Display + touch (Arduino main loop)
// ═══════════════════════════════════════════════════════════════════════════

static TaskHandle_t sjTaskHandle = NULL;
static volatile bool sjTaskRunning = false;

#define SWEEP_INTERVAL_MS 50

// Equalizer heat levels
static uint8_t channelHeat[SJ_NUM_BARS] = {0};
static int skullFrame = 0;

// ═══════════════════════════════════════════════════════════════════════════
// SKULL ICONS
// ═══════════════════════════════════════════════════════════════════════════
static const unsigned char* sjSkulls[] = {
    bitmap_icon_skull_wifi,
    bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_jammer,
    bitmap_icon_skull_subghz,
    bitmap_icon_skull_ir,
    bitmap_icon_skull_tools,
    bitmap_icon_skull_setting,
    bitmap_icon_skull_about
};

// ═══════════════════════════════════════════════════════════════════════════
// ICON BAR - 5 icons matching HaleHound style
// ═══════════════════════════════════════════════════════════════════════════
#define SJ_ICON_SIZE 16
#define SJ_ICON_NUM 6
// Layout: Back(10) | Toggle(60) | Prev(105) | Next(140) | Sweep(180) | Mode(215)
static int sjIconX[SJ_ICON_NUM] = {10, SCALE_X(60), SCALE_X(105), SCALE_X(140), SCALE_X(180), SCALE_X(215)};
static const unsigned char* sjIcons[SJ_ICON_NUM] = {
    bitmap_icon_go_back,           // 0: Back
    bitmap_icon_start,             // 1: Toggle ON/OFF
    bitmap_icon_sort_down_minus,   // 2: Prev freq
    bitmap_icon_sort_up_plus,      // 3: Next freq
    bitmap_icon_antenna,           // 4: Auto sweep toggle
    bitmap_icon_recycle            // 5: Toggle mode (Carrier/Noise)
};

// ═══════════════════════════════════════════════════════════════════════════
// UI DRAWING FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

static void drawIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < SJ_ICON_NUM; i++) {
        uint16_t color = HALEHOUND_MAGENTA;
        // Highlight start icon when jamming
        if (i == 1 && jamming) color = HALEHOUND_HOTPINK;
        // Highlight sweep icon when active
        if (i == 3 && autoSweep) color = HALEHOUND_HOTPINK;
        tft.drawBitmap(sjIconX[i], ICON_BAR_Y, sjIcons[i], SJ_ICON_SIZE, SJ_ICON_SIZE, color);
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

static void drawHeader() {
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCALE_Y(52), TFT_BLACK);

    // Title — Nosifer with glitch effect
    drawGlitchText(SCALE_Y(55), "SUBGHZ JAM", &Nosifer_Regular10pt7b);

    // Status
    if (jamming) {
        drawGlitchStatus(SCALE_Y(72), "JAMMING", HALEHOUND_HOTPINK);
    } else {
        drawGlitchStatus(SCALE_Y(72), "STANDBY", HALEHOUND_GUNMETAL);
    }

    // Frequency info
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(10, SCALE_Y(70));
    if (autoSweep) {
        tft.print("Mode: SWEEP ALL (");
        tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
        tft.printf("%.3f", frequencyListMHz[currentFreqIndex]);
        tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
        tft.print(" MHz)");
    } else {
        tft.printf("Freq: %.3f MHz", frequencyListMHz[currentFreqIndex]);
    }

    // Jam mode and sweep indicator
    tft.setCursor(10, SCALE_Y(82));
    tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
    tft.printf("Jam: %s", continuousMode ? "CARRIER" : "NOISE");

    tft.setCursor(SCALE_X(140), SCALE_Y(82));
    tft.printf("Sweep: %s", autoSweep ? "AUTO" : "OFF");

    tft.drawLine(0, SCALE_Y(92), SCREEN_WIDTH, SCALE_Y(92), HALEHOUND_HOTPINK);
}

// Forward declaration
static void drawFreqMarkers();

// Update channel heat levels - INSANE EQUALIZER MODE (85 bars!)
// Matches WLAN Jammer heat logic exactly
static void updateChannelHeat() {
    int currentBar = SJ_FREQ_TO_BAR(currentFreqIndex);

    if (!jamming) {
        // Decay all channels when not jamming
        for (int i = 0; i < SJ_NUM_BARS; i++) {
            if (channelHeat[i] > 0) {
                channelHeat[i] = channelHeat[i] / 2;  // Fast decay when stopped
            }
        }
        return;
    }

    if (autoSweep) {
        // AUTO SWEEP MODE - INSANE EQUALIZER
        // All bars dance because we're jamming EVERYTHING
        for (int i = 0; i < SJ_NUM_BARS; i++) {
            int dist = abs(i - currentBar);

            if (i == currentBar) {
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
        // SINGLE FREQUENCY MODE - focused attack
        // Target bar gets 5-bar cluster (like WiFi channel width)
        int startBar = currentBar - 2;
        int endBar = currentBar + 2;
        if (startBar < 0) startBar = 0;
        if (endBar >= SJ_NUM_BARS) endBar = SJ_NUM_BARS - 1;

        for (int i = 0; i < SJ_NUM_BARS; i++) {
            bool isTargeted = (i >= startBar && i <= endBar);
            bool isCurrentBar = (i == currentBar);

            if (isCurrentBar) {
                // Currently being hit - MAX HEAT
                channelHeat[i] = 125;
            } else if (isTargeted) {
                // In target range - keep warm with variation
                int baseHeat = 50 + random(30);
                int dist = abs(i - currentBar);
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
    tft.fillRect(SJ_GRAPH_X, SJ_GRAPH_Y, SJ_GRAPH_WIDTH, SJ_GRAPH_HEIGHT, TFT_BLACK);

    // Draw frame
    tft.drawRect(SJ_GRAPH_X - 1, SJ_GRAPH_Y - 1, SJ_GRAPH_WIDTH + 2, SJ_GRAPH_HEIGHT + 2, HALEHOUND_MAGENTA);

    int maxBarH = SJ_GRAPH_HEIGHT - 25;

    if (!jamming) {
        // Check if any heat remains (for decay animation)
        bool hasHeat = false;
        for (int i = 0; i < SJ_NUM_BARS; i++) {
            if (channelHeat[i] > 3) { hasHeat = true; break; }
        }

        if (!hasHeat) {
            // Fully stopped - show standby bars
            for (int i = 0; i < SJ_NUM_BARS; i++) {
                int x = SJ_GRAPH_X + (i * SJ_GRAPH_WIDTH / SJ_NUM_BARS);
                int barH = 8 + (i % 5) * 2;  // Slight variation
                int barY = SJ_GRAPH_Y + SJ_GRAPH_HEIGHT - barH - 10;
                tft.drawFastVLine(x, barY, barH, HALEHOUND_GUNMETAL);
                tft.drawFastVLine(x + 1, barY, barH, HALEHOUND_GUNMETAL);
            }

            // Standby text
            tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
            tft.setTextSize(1);
            tft.setCursor(SJ_GRAPH_X + 85, SJ_GRAPH_Y + 5);
            tft.print("STANDBY");

            // Frequency markers
            drawFreqMarkers();
            return;
        }
    }

    // ═══════════════════════════════════════════════════════════════════════
    // DRAW THE EQUALIZER - 85 skinny bars of FIRE!
    // ═══════════════════════════════════════════════════════════════════════
    for (int i = 0; i < SJ_NUM_BARS; i++) {
        int x = SJ_GRAPH_X + (i * SJ_GRAPH_WIDTH / SJ_NUM_BARS);
        uint8_t heat = channelHeat[i];

        // Bar height based on heat - MORE AGGRESSIVE scaling
        int barH = (heat * maxBarH) / 100;  // Taller bars!
        if (barH > maxBarH) barH = maxBarH;
        if (barH < 8) barH = 8;  // Higher minimum

        int barY = SJ_GRAPH_Y + SJ_GRAPH_HEIGHT - barH - 8;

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

    // Frequency markers
    drawFreqMarkers();

    // Current frequency display
    if (jamming) {
        tft.fillRect(SJ_GRAPH_X + 50, SJ_GRAPH_Y + 2, 140, 12, TFT_BLACK);
        tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
        tft.setTextSize(1);
        tft.setCursor(SJ_GRAPH_X + 55, SJ_GRAPH_Y + 3);
        tft.printf(">>> %.3f MHz <<<", frequencyListMHz[currentFreqIndex]);
    }
}

// Draw frequency markers below the equalizer bars
static void drawFreqMarkers() {
    int markerY = SJ_GRAPH_Y + SJ_GRAPH_HEIGHT - 8;

    // Map freq indices to bar positions: barIdx = freqIdx * 85 / 17
    // idx 0 = 300MHz (bar 0), idx 10 = 433MHz (bar 50), idx 14 = 868MHz (bar 70), idx 15 = 915MHz (bar 75)
    int x300 = SJ_GRAPH_X + (SJ_FREQ_TO_BAR(0) * SJ_GRAPH_WIDTH / SJ_NUM_BARS);
    int x433 = SJ_GRAPH_X + (SJ_FREQ_TO_BAR(10) * SJ_GRAPH_WIDTH / SJ_NUM_BARS);
    int x868 = SJ_GRAPH_X + (SJ_FREQ_TO_BAR(14) * SJ_GRAPH_WIDTH / SJ_NUM_BARS);
    int x915 = SJ_GRAPH_X + (SJ_FREQ_TO_BAR(15) * SJ_GRAPH_WIDTH / SJ_NUM_BARS);

    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(x300 - 2, markerY);
    tft.print("300");
    tft.setCursor(x433 - 2, markerY);
    tft.print("433");
    tft.setCursor(x868 - 4, markerY);
    tft.print("868");
    tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
    tft.setCursor(x915 - 4, markerY);
    tft.print("915");
}

// Draw skull rows with animated wave - 3 rows of 8 = 24 skulls!
// Active frequency skull turns RED, adjacent skulls glow orange
static void drawSkulls() {
    int skullStartX = 10;
    int skullSpacing = SCALE_X(28);

    // Map current frequency index to skull position (0-7)
    // 17 frequencies spread across 8 skulls
    int activeSkull = currentFreqIndex * SJ_SKULL_NUM / frequencyCount;
    if (activeSkull >= SJ_SKULL_NUM) activeSkull = SJ_SKULL_NUM - 1;

    for (int row = 0; row < SJ_SKULL_ROWS; row++) {
        int rowY = SJ_SKULL_Y + (row * SJ_SKULL_ROW_SPACING);

        for (int i = 0; i < SJ_SKULL_NUM; i++) {
            int x = skullStartX + (i * skullSpacing);
            tft.fillRect(x, rowY, 16, 16, TFT_BLACK);

            uint16_t color;
            if (jamming) {
                int dist = abs(i - activeSkull);

                if (dist == 0) {
                    // ACTIVE FREQUENCY SKULL - PULSING BRIGHT RED
                    int pulse = (skullFrame + (row * 2)) % 4;
                    uint8_t brightness = 180 + (pulse * 25);  // 180-255 pulse
                    color = tft.color565(brightness, 0, 0);
                } else if (dist == 1) {
                    // ADJACENT SKULLS - ORANGE/RED GLOW (frequency neighbors)
                    int pulse = (skullFrame + i + (row * 3)) % 6;
                    uint8_t r = 200 + (pulse * 9);
                    uint8_t g = 40 + (pulse * 8);
                    color = tft.color565(r, g, 0);
                } else {
                    // Normal cyan-to-hot-pink wave for distant skulls
                    int phase = (skullFrame + i + (row * 3)) % 8;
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
                }
            } else {
                color = HALEHOUND_GUNMETAL;  // Gray when inactive
            }

            tft.drawBitmap(x, rowY, sjSkulls[i], 16, 16, color);
        }

        // Status text next to skulls on first row only
        if (row == 0) {
            tft.fillRect(skullStartX + (SJ_SKULL_NUM * skullSpacing), rowY, 50, 16, TFT_BLACK);
            tft.setTextColor(jamming ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
            tft.setTextSize(1);
            tft.setCursor(skullStartX + (SJ_SKULL_NUM * skullSpacing) + 5, rowY + 4);
            tft.print(jamming ? "TX!" : "OFF");
        }
    }

    skullFrame++;
}

// ═══════════════════════════════════════════════════════════════════════════
// CORE 0 JAM TASK — CC1101 TX engine (frequency sweep + jam signal)
// Core 0 owns ALL CC1101 SPI access while jamming is active
// ═══════════════════════════════════════════════════════════════════════════

static void sjJamTask(void* param) {
    sjTaskRunning = true;
    unsigned long sweepTime = millis();

    while (jamming) {
        // Check if Core 1 requested a frequency change
        if (freqChanged) {
            ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);
            cc1101PaSetTx();
            freqChanged = false;
        }

        // Auto-sweep frequency hopping
        if (autoSweep && millis() - sweepTime >= SWEEP_INTERVAL_MS) {
            currentFreqIndex = (currentFreqIndex + 1) % frequencyCount;
            ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);
            cc1101PaSetTx();
            sweepTime = millis();
            lastSweepTime = sweepTime;  // Expose for display
        }

        // Transmit jam signal
        if (continuousMode) {
            // Continuous carrier - hold TX
            ELECHOUSE_cc1101.SpiWriteReg(CC1101_TXFIFO, 0xFF);
            ELECHOUSE_cc1101.SpiStrobe(CC1101_STX);
            digitalWrite(CC1101_GDO0, HIGH);
        } else {
            // Noise mode - random pulses
            for (int i = 0; i < 10; i++) {
                uint32_t noise = random(16777216);
                ELECHOUSE_cc1101.SpiWriteReg(CC1101_TXFIFO, noise >> 16);
                ELECHOUSE_cc1101.SpiWriteReg(CC1101_TXFIFO, (noise >> 8) & 0xFF);
                ELECHOUSE_cc1101.SpiWriteReg(CC1101_TXFIFO, noise & 0xFF);
                ELECHOUSE_cc1101.SpiStrobe(CC1101_STX);
                delayMicroseconds(50);
            }
        }

        vTaskDelay(1);  // Yield to watchdog
    }

    sjTaskRunning = false;
    vTaskDelete(NULL);
}

static void startJamTask() {
    if (sjTaskHandle != NULL) return;
    xTaskCreatePinnedToCore(sjJamTask, "subJam", 4096, NULL, 1, &sjTaskHandle, 0);
}

static void stopJamTask() {
    jamming = false;
    if (sjTaskHandle == NULL) return;

    // Wait for task to finish (500ms timeout)
    unsigned long start = millis();
    while (sjTaskRunning && (millis() - start < 500)) {
        delay(10);
    }

    // Force kill if task didn't exit cleanly
    if (sjTaskRunning) {
        vTaskDelete(sjTaskHandle);
    }

    sjTaskHandle = NULL;
    sjTaskRunning = false;
}

// ═══════════════════════════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    exitRequested = false;
    jamming = false;
    skullFrame = 0;
    freqChanged = false;
    sjTaskHandle = NULL;
    sjTaskRunning = false;
    memset(channelHeat, 0, sizeof(channelHeat));

    #if CYD_DEBUG
    Serial.println("[JAMMER] Initializing SubGHz Jammer...");
    #endif

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawIconBar();

    // Deselect other SPI devices
    pinMode(NRF24_CSN, OUTPUT);
    digitalWrite(NRF24_CSN, HIGH);
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    // Reset SPI bus so ELECHOUSE can configure fresh
    SPI.end();
    delay(5);

    // Safe check — ELECHOUSE has blocking MISO loops that freeze with no CC1101
    if (!cc1101SafeCheck()) {
        #if CYD_DEBUG
        Serial.println("[JAMMER] CC1101 not detected (safe check)");
        #endif
        return;
    }

    // Configure CC1101 SPI and GDO pins
    ELECHOUSE_cc1101.setSpiPin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, CC1101_CS);
    ELECHOUSE_cc1101.setGDO(CC1101_GDO0, CC1101_GDO2);
    #ifdef NMRF_HAT
    pinMode(CC1101_GDO0, OUTPUT);  // Hat: GDO_Set() leaves as INPUT when GDO0==GDO2
    #endif

    // Initialize CC1101
    if (ELECHOUSE_cc1101.getCC1101()) {
        ELECHOUSE_cc1101.Init();
        ELECHOUSE_cc1101.setModulation(2);  // ASK/OOK
        ELECHOUSE_cc1101.setRxBW(500.0);
        ELECHOUSE_cc1101.setPA(12);         // Max power
        ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);

        #if CYD_DEBUG
        Serial.println("[JAMMER] CC1101 initialized");
        #endif
    } else {
        #if CYD_DEBUG
        Serial.println("[JAMMER] CC1101 not found!");
        #endif
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setTextSize(2);
        drawCenteredText(100, "CC1101 NOT FOUND", HALEHOUND_HOTPINK, 2);
        tft.setTextSize(1);
        drawCenteredText(130, "Check wiring:", HALEHOUND_MAGENTA, 1);
        drawCenteredText(145, "CS=27 GDO0=22 GDO2=35", HALEHOUND_MAGENTA, 1);
        initialized = false;
        return;
    }

    // Draw full UI
    drawHeader();
    drawJammerDisplay();
    drawSkulls();

    lastDisplayTime = millis();
    initialized = true;
}

// ═══════════════════════════════════════════════════════════════════════════
// MAIN LOOP
// ═══════════════════════════════════════════════════════════════════════════

void loop() {
    if (!initialized) {
        // CC1101 not found - just check for exit
        touchButtonsUpdate();
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty) || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            exitRequested = true;
        }
        return;
    }

    touchButtonsUpdate();

    // ═══════════════════════════════════════════════════════════════════════
    // TOUCH HANDLING - with release detection (prevents repeat triggers)
    // Icons: Back=10, Toggle=60, Prev=105, Next=140, Sweep=180, Mode=215
    // ═══════════════════════════════════════════════════════════════════════
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        // Icon bar area
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            // Wait for touch release to prevent repeated triggers
            waitForTouchRelease();

            // Back icon (x=10)
            if (tx >= 5 && tx <= 30) {
                if (jamming) stop();
                exitRequested = true;
                return;
            }
            // Toggle icon (x=60)
            else if (tx >= 50 && tx <= 80) {
                toggle();
                drawIconBar();
                drawHeader();
                return;
            }
            // Prev freq icon (x=105)
            else if (tx >= 95 && tx <= 125) {
                if (!autoSweep) {
                    prevFrequency();
                    drawHeader();
                }
                return;
            }
            // Next freq icon (x=140)
            else if (tx >= 130 && tx <= 160) {
                if (!autoSweep) {
                    nextFrequency();
                    drawHeader();
                }
                return;
            }
            // Sweep icon (x=180)
            else if (tx >= 170 && tx <= 200) {
                toggleAutoSweep();
                drawIconBar();
                drawHeader();
                return;
            }
            // Mode icon at right edge
            else if (tx >= (tft.width() - 35) && tx <= tft.width()) {
                toggleContinuousMode();
                drawHeader();
                return;
            }
        }
    }

    // Hardware button fallback
    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        if (jamming) stop();
        exitRequested = true;
        return;
    }

    // Jam engine runs on Core 0 (sjJamTask)
    // Frequency sweep + TX all handled by Core 0

    // ═══════════════════════════════════════════════════════════════════════
    // DISPLAY UPDATE (throttled at ~12fps for smooth equalizer animation)
    // ═══════════════════════════════════════════════════════════════════════
    if (millis() - lastDisplayTime >= 80) {
        drawJammerDisplay();
        drawSkulls();
        lastDisplayTime = millis();
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// CONTROL FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

void start() {
    if (!jamming) {
        // CC1101 init before task launch — sequential, no contention
        ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);
        cc1101PaSetTx();
        lastSweepTime = millis();
        jamming = true;

        startJamTask();  // Launch Core 0 TX engine

        #if CYD_DEBUG
        Serial.printf("[JAMMER] Started on %.3f MHz (Core 0)\n", frequencyListMHz[currentFreqIndex]);
        #endif
    }
}

void stop() {
    if (jamming) {
        stopJamTask();  // Kill Core 0 task first

        // CC1101 cleanup — task is dead, safe to access from Core 1
        cc1101PaSetIdle();
        digitalWrite(CC1101_GDO0, LOW);

        #if CYD_DEBUG
        Serial.println("[JAMMER] Stopped");
        #endif
    }
}

void toggle() {
    if (jamming) {
        stop();
    } else {
        start();
    }
}

bool isJamming() {
    return jamming;
}

void setFrequency(float mhz) {
    // Find closest frequency in list
    for (int i = 0; i < frequencyCount; i++) {
        if (abs(frequencyListMHz[i] - mhz) < 0.01) {
            currentFreqIndex = i;
            break;
        }
    }
    if (jamming) {
        freqChanged = true;  // Core 0 task will retune CC1101
    } else {
        ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);
    }
}

float getFrequency() {
    return frequencyListMHz[currentFreqIndex];
}

void nextFrequency() {
    currentFreqIndex = (currentFreqIndex + 1) % frequencyCount;
    if (jamming) {
        freqChanged = true;  // Core 0 task will retune CC1101
    } else {
        ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);
    }
}

void prevFrequency() {
    currentFreqIndex = (currentFreqIndex - 1 + frequencyCount) % frequencyCount;
    if (jamming) {
        freqChanged = true;  // Core 0 task will retune CC1101
    } else {
        ELECHOUSE_cc1101.setMHZ(frequencyListMHz[currentFreqIndex]);
    }
}

void toggleAutoSweep() {
    autoSweep = !autoSweep;
    if (autoSweep) {
        lastSweepTime = millis();
    }

    #if CYD_DEBUG
    Serial.println("[JAMMER] Auto-sweep: " + String(autoSweep ? "ON" : "OFF"));
    #endif
}

bool isAutoSweep() {
    return autoSweep;
}

void toggleContinuousMode() {
    continuousMode = !continuousMode;

    #if CYD_DEBUG
    Serial.println("[JAMMER] Mode: " + String(continuousMode ? "Carrier" : "Noise"));
    #endif
}

bool isContinuousMode() {
    return continuousMode;
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    if (jamming) {
        stop();  // Kills Core 0 task + CC1101 cleanup
    }
    stopJamTask();  // Belt and suspenders — ensure task is dead
    cc1101PaSetIdle();
    spiDeselect();

    initialized = false;
    exitRequested = false;

    #if CYD_DEBUG
    Serial.println("[JAMMER] Cleanup complete");
    #endif
}

}  // namespace SubJammer
