// ===========================================================================
// HailCat Analyzer - split out of nrf24_attacks.cpp (Stage 4).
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
// ANALYZER - Spectrum Analyzer with Waterfall Display
// ═══════════════════════════════════════════════════════════════════════════

namespace Analyzer {

#define ANA_CHANNELS 85   // Same as scanner - WiFi band 2400-2484 MHz

// Display layout - FULL SCREEN (scaled for 2.8" and 3.5")
#define GRAPH_X 2
#define GRAPH_Y (CONTENT_Y_START + 4)
#define GRAPH_WIDTH GRAPH_FULL_W
#define GRAPH_HEIGHT SCALE_Y(115)

#define WATERFALL_Y (GRAPH_Y + GRAPH_HEIGHT + SCALE_Y(5))
#define WATERFALL_HEIGHT SCALE_Y(126)  // 7 rows × scaled spacing

// Skull waterfall grid
#define SKULL_SIZE 16
#define SKULL_COLS (GRAPH_FULL_W / 17)  // Scale columns to available width
#define SKULL_ROWS 7                    // 7 rows of skulls
#define SKULL_SPACING_X (GRAPH_FULL_W / SKULL_COLS)  // Evenly spaced
#define SKULL_SPACING_Y (WATERFALL_HEIGHT / SKULL_ROWS)

// WiFi channel positions
#define WIFI_CH1 12
#define WIFI_CH6 37
#define WIFI_CH11 62
#define WIFI_CH13 72

// Data arrays
static uint8_t current_levels[ANA_CHANNELS];
static uint8_t peak_levels[ANA_CHANNELS];
static uint8_t skull_waterfall[SKULL_ROWS][SKULL_COLS];  // Skull-based waterfall
static bool waterfall_initialized = false;
static volatile bool analyzerRunning = true;
static volatile bool exitRequested = false;
static unsigned long lastSkullTime = 0;
static int skullAnimFrame = 0;

// Dual-core task state
static volatile bool anaTaskRunning = false;
static volatile bool anaTaskDone = false;
static volatile bool anaFrameReady = false;
static TaskHandle_t anaTaskHandle = NULL;

// Scan data — promoted from scanAllChannels() local to namespace scope for Core 0 task
static uint8_t anaChannel[ANA_CHANNELS] = {0};

// Skull types for waterfall - cycle through all 8
static const unsigned char* skullTypes[] = {
    bitmap_icon_skull_wifi,
    bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_jammer,
    bitmap_icon_skull_subghz,
    bitmap_icon_skull_ir,
    bitmap_icon_skull_tools,
    bitmap_icon_skull_setting,
    bitmap_icon_skull_about
};
static const int numSkullTypes = 8;

// Skull waterfall color - hot pink (strong) -> electric blue (weak) -> dark gray (none)
static uint16_t getSkullColor(uint8_t level) {
    if (level == 0) return HALEHOUND_GUNMETAL;  // No signal = dark gray

    // BOOST sensitivity - multiply level by 2 for subtle gradient
    int boosted = level * 2;
    if (boosted > 125) boosted = 125;

    float ratio = (float)boosted / 125.0f;

    // Electric Blue RGB(0, 207, 255) -> Hot Pink RGB(255, 28, 82)
    uint8_t r = (uint8_t)(ratio * 255);
    uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
    uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));

    return tft.color565(r, g, b);
}

static void clearSkullWaterfall() {
    memset(skull_waterfall, 0, sizeof(skull_waterfall));
}

static void updateSkullWaterfall() {
    // Shift all rows down by one
    for (int row = SKULL_ROWS - 1; row > 0; row--) {
        for (int col = 0; col < SKULL_COLS; col++) {
            skull_waterfall[row][col] = skull_waterfall[row - 1][col];
        }
    }

    // Average channels into skull columns for top row
    int channelsPerSkull = ANA_CHANNELS / SKULL_COLS;  // 85 / 14 = 6 channels per skull

    for (int col = 0; col < SKULL_COLS; col++) {
        int startCh = col * channelsPerSkull;
        int endCh = startCh + channelsPerSkull;
        if (col == SKULL_COLS - 1) endCh = ANA_CHANNELS;  // Last skull gets remaining

        // Find max signal in this range (more responsive than average)
        uint8_t maxLevel = 0;
        for (int ch = startCh; ch < endCh; ch++) {
            if (peak_levels[ch] > maxLevel) {
                maxLevel = peak_levels[ch];
            }
        }
        skull_waterfall[0][col] = maxLevel;
    }
}

static void drawSkullWaterfall() {
    // Clear waterfall area
    tft.fillRect(GRAPH_X, WATERFALL_Y, GRAPH_WIDTH, WATERFALL_HEIGHT, TFT_BLACK);

    // Draw skull grid with wave animation
    for (int row = 0; row < SKULL_ROWS; row++) {
        int y = WATERFALL_Y + (row * SKULL_SPACING_Y);

        for (int col = 0; col < SKULL_COLS; col++) {
            int x = GRAPH_X + (col * SKULL_SPACING_X);
            uint8_t level = skull_waterfall[row][col];

            uint16_t color;
            if (level == 0) {
                color = HALEHOUND_GUNMETAL;  // No signal = dark gray
            } else {
                // Apply fade based on row (older = dimmer)
                float rowFade = 1.0f - (row * 0.12f);

                // Wave animation phase - creates pulsing color wave
                int phase = (skullAnimFrame + col + row) % 8;
                float waveBoost = (phase < 4) ? (phase / 4.0f) : ((8 - phase) / 4.0f);

                // Combine signal level with wave animation
                float signalRatio = (float)(level * 2) / 125.0f;
                if (signalRatio > 1.0f) signalRatio = 1.0f;

                // Blend: signal determines base, wave adds shimmer
                float finalRatio = (signalRatio * 0.7f) + (waveBoost * 0.3f);
                finalRatio *= rowFade;
                if (finalRatio > 1.0f) finalRatio = 1.0f;

                // Electric Blue RGB(0, 207, 255) -> Hot Pink RGB(255, 28, 82)
                uint8_t r = (uint8_t)(finalRatio * 255);
                uint8_t g = 207 - (uint8_t)(finalRatio * (207 - 28));
                uint8_t b = 255 - (uint8_t)(finalRatio * (255 - 82));
                color = tft.color565(r, g, b);
            }

            // Cycle through all 8 skull types left to right
            const unsigned char* skullIcon = skullTypes[col % numSkullTypes];
            tft.drawBitmap(x, y, skullIcon, SKULL_SIZE, SKULL_SIZE, color);
        }
    }
    skullAnimFrame++;  // Advance animation
}

static void drawWiFiMarkers() {
    int x1 = GRAPH_X + (WIFI_CH1 * GRAPH_WIDTH / ANA_CHANNELS);
    int x6 = GRAPH_X + (WIFI_CH6 * GRAPH_WIDTH / ANA_CHANNELS);
    int x11 = GRAPH_X + (WIFI_CH11 * GRAPH_WIDTH / ANA_CHANNELS);
    int x13 = GRAPH_X + (WIFI_CH13 * GRAPH_WIDTH / ANA_CHANNELS);

    for (int y = GRAPH_Y; y < GRAPH_Y + GRAPH_HEIGHT; y += 4) {
        tft.drawPixel(x1, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x6, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x11, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x13, y, HALEHOUND_VIOLET);
    }

    // Labels
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(x1 - 4, GRAPH_Y - 10);
    tft.print("1");
    tft.setCursor(x6 - 4, GRAPH_Y - 10);
    tft.print("6");
    tft.setCursor(x11 - 8, GRAPH_Y - 10);
    tft.print("11");
    tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
    tft.setCursor(x13 - 8, GRAPH_Y - 10);
    tft.print("13");
}

static void drawAxes() {
    tft.drawLine(GRAPH_X - 2, GRAPH_Y, GRAPH_X - 2, GRAPH_Y + GRAPH_HEIGHT, HALEHOUND_MAGENTA);
    tft.drawLine(GRAPH_X, GRAPH_Y + GRAPH_HEIGHT, GRAPH_X + GRAPH_WIDTH, GRAPH_Y + GRAPH_HEIGHT, HALEHOUND_MAGENTA);

    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(GRAPH_X - 5, GRAPH_Y + GRAPH_HEIGHT + 3);
    tft.print("2400");
    tft.setCursor(GRAPH_X + GRAPH_WIDTH/2 - 15, GRAPH_Y + GRAPH_HEIGHT + 3);
    tft.print("2442");
    tft.setCursor(GRAPH_X + GRAPH_WIDTH - 25, GRAPH_Y + GRAPH_HEIGHT + 3);
    tft.print("2484");

    tft.drawLine(0, WATERFALL_Y - 2, SCREEN_WIDTH, WATERFALL_Y - 2, HALEHOUND_HOTPINK);
}

// Get bar color - matches Scanner style (teal to hot pink gradient)
static uint16_t getAnalyzerBarColor(int height, int maxHeight) {
    float ratio = (float)height / (float)maxHeight;
    if (ratio > 1.0f) ratio = 1.0f;

    // Teal RGB(0, 207, 255) -> Hot Pink RGB(255, 28, 82)
    uint8_t r = 0 + (uint8_t)(ratio * 255);
    uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
    uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));

    return tft.color565(r, g, b);
}

static void drawSpectrum() {
    tft.fillRect(GRAPH_X, GRAPH_Y, GRAPH_WIDTH, GRAPH_HEIGHT, TFT_BLACK);
    drawWiFiMarkers();

    for (int i = 0; i < ANA_CHANNELS; i++) {
        int x = GRAPH_X + (i * GRAPH_WIDTH / ANA_CHANNELS);

        // Use peak_levels for sticky bars - SAME SCALING AS SCANNER
        int barH = (peak_levels[i] * GRAPH_HEIGHT) / 125;
        if (barH > GRAPH_HEIGHT) barH = GRAPH_HEIGHT;
        if (barH < 4 && peak_levels[i] > 0) barH = 4;

        if (barH > 0) {
            int barY = GRAPH_Y + GRAPH_HEIGHT - barH;

            // Gradient bar - MATCHES SCANNER STYLE
            for (int y = 0; y < barH; y++) {
                uint16_t color = getAnalyzerBarColor(y, GRAPH_HEIGHT);
                tft.drawFastHLine(x, barY + barH - 1 - y, 2, color);
            }
        }
    }
    // Skulls drawn separately in loop for performance
}

static void scanAllChannels() {
    // Persistent channel values - same smoothing as Scanner
    static uint8_t channel[ANA_CHANNELS] = {0};

    // Single pass scan with exponential smoothing - MATCHES SCANNER
    for (int ch = 0; ch < ANA_CHANNELS && analyzerRunning && !exitRequested; ch++) {
        nrfSetChannel(ch);
        nrfSetRX();
        delayMicroseconds(50);
        nrfDisable();

        int rpd = nrfCarrierDetected() ? 1 : 0;
        // Exponential smoothing: 50% old + 50% new (scaled to 125) - SAME AS SCANNER
        channel[ch] = (channel[ch] + rpd * 125) / 2;
    }

    // Check touch for exit
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty) && tx < 40 && ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
        exitRequested = true;
    }

    // Copy smoothed values to peak_levels for display
    for (int i = 0; i < ANA_CHANNELS; i++) {
        peak_levels[i] = channel[i];
    }

    // NOTE: Mid-scan touch check removed — Core 0 must never touch the touchscreen.
    // Exit is handled by Core 1 via analyzerLoop() touch/button checks.
}

static void resetPeaks() {
    memset(peak_levels, 0, sizeof(peak_levels));
    clearSkullWaterfall();
}

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE ANALYZER — FreeRTOS task on Core 0
// Same architecture as Scanner scanTask and SubGHz Analyzer (saScanTask)
// Core 0 = scan, Core 1 = display + touch
// ═══════════════════════════════════════════════════════════════════════════

static void anaTask(void* param) {
    // Reinit SPI on Core 0 — take ownership from Core 1
    SPI.end();
    delay(5);
    SPI.begin(18, 19, 23);  // SCK, MISO, MOSI — manual CS via digitalWrite
    SPI.setFrequency(8000000);

    // Reinit NRF24 registers on Core 0
    nrfPowerUp();
    nrfSetRegister(_NRF24_EN_AA, 0x00);       // Disable auto-ack
    nrfSetRegister(_NRF24_RF_SETUP, 0x0F);    // 2Mbps, max power

    #if CYD_DEBUG
    Serial.println("[ANALYZER] Core 0: Analyze task started");
    #endif

    while (anaTaskRunning) {
        if (anaFrameReady) {
            // Core 1 hasn't consumed the last frame yet — wait
            vTaskDelay(1);
            continue;
        }

        if (analyzerRunning) {
            // Single pass scan with exponential smoothing — matches original scanAllChannels()
            for (int ch = 0; ch < ANA_CHANNELS; ch++) {
                if (!anaTaskRunning) break;
                nrfSetChannel(ch);
                nrfSetRX();
                delayMicroseconds(50);  // Keep existing dwell — RPD accuracy fix is separate
                nrfDisable();

                int rpd = nrfCarrierDetected() ? 1 : 0;
                // Exponential smoothing: 50% old + 50% new (scaled to 125) — SAME AS SCANNER
                anaChannel[ch] = (anaChannel[ch] + rpd * 125) / 2;
            }

            // Copy smoothed values to display array and signal Core 1
            memcpy(peak_levels, anaChannel, ANA_CHANNELS);
            anaFrameReady = true;
        } else {
            vTaskDelay(20);  // Paused (start/stop toggle) — idle
        }
    }

    // Cleanup — power down radio and release SPI
    nrfPowerDown();
    SPI.end();

    #if CYD_DEBUG
    Serial.println("[ANALYZER] Core 0: Analyze task exiting");
    #endif

    anaTaskHandle = NULL;
    anaTaskDone = true;
    vTaskDelete(NULL);
}

static void startAnaTask() {
    if (anaTaskHandle != NULL) return;  // Already running
    anaTaskRunning = true;
    anaTaskDone = false;
    anaFrameReady = false;
    BaseType_t ret = xTaskCreatePinnedToCore(anaTask, "NrfAnalyze", 4096, NULL, 1, &anaTaskHandle, 0);
    #if CYD_DEBUG
    Serial.printf("[ANALYZER] Task create %s (heap=%d)\n",
                  ret == pdPASS ? "OK" : "FAILED", ESP.getFreeHeap());
    #endif
    if (ret != pdPASS) {
        anaTaskHandle = NULL;
        anaTaskRunning = false;
    }
}

static void stopAnaTask() {
    if (anaTaskHandle == NULL) return;  // Not running
    anaTaskRunning = false;
    // Wait up to 500ms for task to self-terminate — NO force-delete EVER
    unsigned long start = millis();
    while (!anaTaskDone && millis() - start < 500) {
        delay(10);
    }
    anaTaskHandle = NULL;
}

static void drawStatusArea() {
    int statusY = WATERFALL_Y + WATERFALL_HEIGHT + 4;
    tft.fillRect(0, statusY, SCREEN_WIDTH, 20, TFT_BLACK);

    int peakCh = 0;
    uint8_t peakVal = 0;
    for (int i = 0; i < ANA_CHANNELS; i++) {
        if (peak_levels[i] > peakVal) {
            peakVal = peak_levels[i];
            peakCh = i;
        }
    }

    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(5, statusY + 5);
    tft.printf("Peak:%dMHz Lv:%d", 2400 + peakCh, peakVal);
}

void analyzerSetup() {
    exitRequested = false;
    analyzerRunning = true;
    nrfAnimState = 0;
    nrfActiveIcon = -1;

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Title
    tft.fillRect(0, ICON_BAR_Y, SCALE_X(200), ICON_BAR_H, HALEHOUND_GUNMETAL);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(SCALE_X(25), ICON_BAR_Y + 4);
    tft.print("2.4GHz SPECTRUM ANALYZER");

    drawNrfIconBar();

    if (!nrfInit()) {
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setTextSize(2);
        drawCenteredText(100, "NRF24 NOT FOUND", HALEHOUND_HOTPINK, 2);
        tft.setTextSize(1);
        drawCenteredText(130, "Check wiring:", HALEHOUND_MAGENTA, 1);
        drawCenteredText(145, ("CE=GPIO" + String(NRF24_CE) + " CSN=GPIO" + String(NRF24_CSN)).c_str(), HALEHOUND_MAGENTA, 1);
        return;
    }

    waterfall_initialized = true;
    memset(current_levels, 0, sizeof(current_levels));
    memset(peak_levels, 0, sizeof(peak_levels));
    clearSkullWaterfall();

    drawAxes();
    lastSkullTime = millis();
    skullAnimFrame = 0;
    memset(anaChannel, 0, sizeof(anaChannel));
    startAnaTask();

    #if CYD_DEBUG
    Serial.println("[ANALYZER] NRF24 initialized successfully");
    #endif
}

void analyzerLoop() {
    // Touch uses software bit-banged SPI - no conflict with NRF24 on hardware VSPI

    if (!waterfall_initialized) {
        touchButtonsUpdate();
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty) || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            exitRequested = true;
        }
        return;
    }

    touchButtonsUpdate();

    // Direct touch check - no animation delay
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            // Back icon (x=10)
            if (tx < 40) {
                exitRequested = true;
                return;
            }
            // Reset peaks icon
            if (tx >= nrfIconX[0] - 10 && tx < nrfIconX[0] + NRF_ICON_SIZE + 10) {
                stopAnaTask();  // Stop Core 0 task — releases SPI
                waitForTouchRelease();
                delay(200);
                // Reset all data and redraw statics
                resetPeaks();
                memset(anaChannel, 0, sizeof(anaChannel));
                tft.fillRect(GRAPH_X, GRAPH_Y, GRAPH_WIDTH, GRAPH_HEIGHT, TFT_BLACK);
                tft.fillRect(GRAPH_X, WATERFALL_Y, GRAPH_WIDTH, WATERFALL_HEIGHT, TFT_BLACK);
                drawAxes();
                startAnaTask();  // Restart Core 0 scan
                return;
            }
            // Start/Stop icon
            if (tx >= nrfIconX[1] - 10) {
                // Wait for touch release
                waitForTouchRelease();
                delay(200);
                // Toggle scanning
                analyzerRunning = !analyzerRunning;
                return;
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        exitRequested = true;
        return;
    }

    // CONSUMER: draw when Core 0 delivers new scan data
    if (anaFrameReady && analyzerRunning) {
        drawSpectrum();
        anaFrameReady = false;  // Release Core 0 for next scan pass
    }

    // Skulls draw every 100ms - saves performance
    if (millis() - lastSkullTime >= 100) {
        updateSkullWaterfall();
        drawSkullWaterfall();
        drawStatusArea();
        lastSkullTime = millis();
    }
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    bool hadTask = (anaTaskHandle != NULL);
    stopAnaTask();  // Task handles nrfPowerDown() + SPI.end()
    if (!hadTask) {
        nrfPowerDown();  // No task was running — power down directly
    }
    analyzerRunning = false;
    exitRequested = false;
    waterfall_initialized = false;
}

}  // namespace Analyzer
