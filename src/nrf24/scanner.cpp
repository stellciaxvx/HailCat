// ===========================================================================
// HailCat Scanner - split out of nrf24_attacks.cpp (Stage 4).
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
// SCANNER - 2.4GHz Channel Scanner with Bar Graph
// WiFi-only scanning range: 2400-2484 MHz = NRF channels 0-84
// ═══════════════════════════════════════════════════════════════════════════

namespace Scanner {

// WiFi-only scanning range
#define SCAN_CHANNELS 85          // 0-84 = 85 channels (2400-2484 MHz)

// Bar graph layout
#define BAR_START_X 10
#define BAR_START_Y CONTENT_Y_START + 4
#define BAR_WIDTH CONTENT_INNER_W
#define BAR_HEIGHT SCALE_Y(210)

// WiFi channel positions (NRF24 channel numbers)
#define WIFI_CH1_NRF 12
#define WIFI_CH6_NRF 37
#define WIFI_CH11_NRF 62
#define WIFI_CH13_NRF 72

// Data arrays
static uint8_t bar_peak_levels[SCAN_CHANNELS];
static int backgroundNoise[SCAN_CHANNELS] = {0};
static bool noiseCalibrated = false;
static bool scanner_initialized = false;
static volatile bool scanning = true;
static volatile bool exitRequested = false;
static bool uiDrawn = false;

// Dual-core task state
static volatile bool scanTaskRunning = false;
static volatile bool scanTaskDone = false;
static volatile bool scanFrameReady = false;
static TaskHandle_t scanTaskHandle = NULL;

// Scan data — promoted from scanDisplay() local to namespace scope for Core 0 task
static uint8_t scanChannel[SCAN_CHANNELS] = {0};

// Skull signal meter icons and animation
static const unsigned char* scannerSkulls[] = {
    bitmap_icon_skull_wifi,
    bitmap_icon_skull_bluetooth,
    bitmap_icon_skull_jammer,
    bitmap_icon_skull_subghz,
    bitmap_icon_skull_ir,
    bitmap_icon_skull_tools,
    bitmap_icon_skull_setting,
    bitmap_icon_skull_about
};
static const int numScannerSkulls = 8;
static int scannerSkullFrame = 0;

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE SCANNER — FreeRTOS task on Core 0
// Same architecture as SubGHz Analyzer (saScanTask), BLE Spoofer, etc.
// Core 0 = scan, Core 1 = display + touch
// ═══════════════════════════════════════════════════════════════════════════

static void scanTask(void* param) {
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
    Serial.println("[SCANNER] Core 0: Scan task started");
    #endif

    while (scanTaskRunning) {
        if (scanFrameReady) {
            // Core 1 hasn't consumed the last frame yet — wait
            vTaskDelay(1);
            continue;
        }

        if (scanning) {
            // Single pass scan with exponential smoothing — matches original scanDisplay()
            for (int i = 0; i < SCAN_CHANNELS; i++) {
                if (!scanTaskRunning) break;
                nrfSetChannel(i);
                nrfSetRX();
                delayMicroseconds(50);  // Keep existing dwell — RPD accuracy fix is separate
                nrfDisable();

                int rpd = nrfCarrierDetected() ? 1 : 0;
                // Exponential smoothing: 50% old value + 50% new (scaled to 125)
                scanChannel[i] = (scanChannel[i] + rpd * 125) / 2;
            }

            // Copy smoothed values to display array and signal Core 1
            memcpy(bar_peak_levels, scanChannel, SCAN_CHANNELS);
            scanFrameReady = true;
        } else {
            vTaskDelay(20);  // Paused — idle
        }
    }

    // Cleanup — power down radio and release SPI
    nrfPowerDown();
    SPI.end();

    #if CYD_DEBUG
    Serial.println("[SCANNER] Core 0: Scan task exiting");
    #endif

    scanTaskHandle = NULL;
    scanTaskDone = true;
    vTaskDelete(NULL);
}

static void startScanTask() {
    if (scanTaskHandle != NULL) return;  // Already running
    scanTaskRunning = true;
    scanTaskDone = false;
    scanFrameReady = false;
    BaseType_t ret = xTaskCreatePinnedToCore(scanTask, "NrfScan", 4096, NULL, 1, &scanTaskHandle, 0);
    #if CYD_DEBUG
    Serial.printf("[SCANNER] Task create %s (heap=%d)\n",
                  ret == pdPASS ? "OK" : "FAILED", ESP.getFreeHeap());
    #endif
    if (ret != pdPASS) {
        scanTaskHandle = NULL;
        scanTaskRunning = false;
    }
}

static void stopScanTask() {
    if (scanTaskHandle == NULL) return;  // Not running
    scanTaskRunning = false;
    // Wait up to 500ms for task to self-terminate — NO force-delete EVER
    unsigned long start = millis();
    while (!scanTaskDone && millis() - start < 500) {
        delay(10);
    }
    scanTaskHandle = NULL;
}

// Get bar color (teal to hot pink gradient)
static uint16_t getBarColor(int height, int maxHeight) {
    float ratio = (float)height / (float)maxHeight;
    if (ratio > 1.0f) ratio = 1.0f;

    // Teal RGB(0, 207, 255) -> Hot Pink RGB(255, 28, 82)
    uint8_t r = 0 + (uint8_t)(ratio * 255);
    uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
    uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));

    return tft.color565(r, g, b);
}

static void clearBarGraph() {
    memset(bar_peak_levels, 0, sizeof(bar_peak_levels));
}

static void drawScannerFrame() {
    // Y-axis line
    tft.drawFastVLine(BAR_START_X - 2, BAR_START_Y, BAR_HEIGHT, HALEHOUND_MAGENTA);

    // X-axis line
    tft.drawFastHLine(BAR_START_X, BAR_START_Y + BAR_HEIGHT, BAR_WIDTH, HALEHOUND_MAGENTA);

    // WiFi channel markers - vertical dashed lines
    int x1 = BAR_START_X + (WIFI_CH1_NRF * BAR_WIDTH / SCAN_CHANNELS);
    int x6 = BAR_START_X + (WIFI_CH6_NRF * BAR_WIDTH / SCAN_CHANNELS);
    int x11 = BAR_START_X + (WIFI_CH11_NRF * BAR_WIDTH / SCAN_CHANNELS);
    int x13 = BAR_START_X + (WIFI_CH13_NRF * BAR_WIDTH / SCAN_CHANNELS);

    for (int y = BAR_START_Y; y < BAR_START_Y + BAR_HEIGHT; y += 6) {
        tft.drawPixel(x1, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x6, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x11, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x13, y, HALEHOUND_VIOLET);
    }

    // Channel labels
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(x1 - 2, BAR_START_Y - 10);
    tft.print("1");
    tft.setCursor(x6 - 2, BAR_START_Y - 10);
    tft.print("6");
    tft.setCursor(x11 - 6, BAR_START_Y - 10);
    tft.print("11");
    tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
    tft.setCursor(x13 - 6, BAR_START_Y - 10);
    tft.print("13");

    // Frequency labels
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(BAR_START_X - 5, BAR_START_Y + BAR_HEIGHT + 4);
    tft.print("2400");
    tft.setCursor(BAR_START_X + BAR_WIDTH/2 - 12, BAR_START_Y + BAR_HEIGHT + 4);
    tft.print("2442");
    tft.setCursor(BAR_START_X + BAR_WIDTH - 28, BAR_START_Y + BAR_HEIGHT + 4);
    tft.print("2484");

    // Divider
    tft.drawFastHLine(0, BAR_START_Y + BAR_HEIGHT + 16, SCREEN_WIDTH, HALEHOUND_HOTPINK);
}

static void drawBarGraph() {
    // Clear bar area
    tft.fillRect(BAR_START_X, BAR_START_Y, BAR_WIDTH, BAR_HEIGHT, TFT_BLACK);

    // Redraw WiFi channel markers
    int x1 = BAR_START_X + (WIFI_CH1_NRF * BAR_WIDTH / SCAN_CHANNELS);
    int x6 = BAR_START_X + (WIFI_CH6_NRF * BAR_WIDTH / SCAN_CHANNELS);
    int x11 = BAR_START_X + (WIFI_CH11_NRF * BAR_WIDTH / SCAN_CHANNELS);
    int x13 = BAR_START_X + (WIFI_CH13_NRF * BAR_WIDTH / SCAN_CHANNELS);

    for (int y = BAR_START_Y; y < BAR_START_Y + BAR_HEIGHT; y += 6) {
        tft.drawPixel(x1, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x6, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x11, y, HALEHOUND_HOTPINK);
        tft.drawPixel(x13, y, HALEHOUND_VIOLET);
    }

    // Track peak
    int peakChannel = 0;
    uint8_t peakLevel = 0;

    // Draw bars
    for (int ch = 0; ch < SCAN_CHANNELS; ch++) {
        uint8_t level = bar_peak_levels[ch];

        if (level > peakLevel) {
            peakLevel = level;
            peakChannel = ch;
        }

        if (level > 0) {
            int x = BAR_START_X + (ch * BAR_WIDTH / SCAN_CHANNELS);
            int barH = (level * BAR_HEIGHT) / 125;
            if (barH > BAR_HEIGHT) barH = BAR_HEIGHT;
            if (barH < 4 && level > 0) barH = 4;

            int barY = BAR_START_Y + BAR_HEIGHT - barH;

            // Gradient bar
            for (int y = 0; y < barH; y++) {
                uint16_t color = getBarColor(y, BAR_HEIGHT);
                tft.drawFastHLine(x, barY + barH - 1 - y, 2, color);
            }
        }
    }

    // Status area - compact layout below graph
    int statusY = BAR_START_Y + BAR_HEIGHT + 6;
    tft.fillRect(0, statusY, SCREEN_WIDTH, SCREEN_HEIGHT - statusY, TFT_BLACK);

    // Divider line
    tft.drawFastHLine(0, statusY - 2, SCREEN_WIDTH, HALEHOUND_HOTPINK);

    // Peak frequency - compact above skulls
    int peakFreq = 2400 + peakChannel;
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setCursor(SCALE_X(85), statusY + 2);
    tft.print("PEAK: ");
    tft.setTextColor(HALEHOUND_BRIGHT, TFT_BLACK);
    tft.print(peakFreq);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.print(" MHz");

    // Skull signal meter - row of 8 skulls
    int skullY = statusY + 14;
    int skullStartX = 10;
    int skullSpacing = SCALE_X(28);  // 16px icon + scaled gap

    // How many skulls to light based on signal (0-8)
    int litSkulls = (peakLevel * 8) / 4;
    if (litSkulls > 8) litSkulls = 8;

    for (int i = 0; i < numScannerSkulls; i++) {
        int x = skullStartX + (i * skullSpacing);
        tft.fillRect(x, skullY, 16, 16, HALEHOUND_BLACK);

        if (i < litSkulls && peakLevel > 0) {
            // Animated color wave - teal to pink
            int phase = (scannerSkullFrame + i) % 8;
            uint16_t skullColor;
            if (phase < 4) {
                float ratio = phase / 3.0f;
                uint8_t r = (uint8_t)(ratio * 255);
                uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
                uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
                skullColor = tft.color565(r, g, b);
            } else {
                float ratio = (phase - 4) / 3.0f;
                uint8_t r = 255 - (uint8_t)(ratio * 255);
                uint8_t g = 28 + (uint8_t)(ratio * (207 - 28));
                uint8_t b = 82 + (uint8_t)(ratio * (255 - 82));
                skullColor = tft.color565(r, g, b);
            }
            tft.drawBitmap(x, skullY, scannerSkulls[i], 16, 16, skullColor);
        } else {
            // Unlit skull - gray
            tft.drawBitmap(x, skullY, scannerSkulls[i], 16, 16, HALEHOUND_GUNMETAL);
        }
    }
    scannerSkullFrame++;

    // Percentage at end
    int pct = (peakLevel * 100) / 125;
    if (pct > 100) pct = 100;
    tft.setTextColor(HALEHOUND_BRIGHT, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(skullStartX + (numScannerSkulls * skullSpacing) + 2, skullY + 4);
    tft.printf("%d%%", pct);
}

static void calibrateBackgroundNoise() {
    tft.fillRect(10, BAR_START_Y + BAR_HEIGHT + 40, CONTENT_INNER_W, 20, TFT_BLACK);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(10, BAR_START_Y + BAR_HEIGHT + 40);
    tft.print("Calibrating noise floor...");

    memset(backgroundNoise, 0, sizeof(backgroundNoise));

    int samples = 5;
    for (int s = 0; s < samples; s++) {
        nrfDisable();
        for (int cycles = 0; cycles < 35; cycles++) {
            for (int i = 0; i < SCAN_CHANNELS; i++) {
                nrfSetChannel(i);
                nrfSetRX();  // MUST set PRIM_RX bit to actually receive!
                delayMicroseconds(50);
                nrfDisable();
                if (nrfCarrierDetected()) {
                    backgroundNoise[i]++;
                }
            }
        }
    }

    for (int i = 0; i < SCAN_CHANNELS; i++) {
        backgroundNoise[i] /= samples;
    }

    noiseCalibrated = true;

    tft.fillRect(10, BAR_START_Y + BAR_HEIGHT + 40, CONTENT_INNER_W, 20, TFT_BLACK);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(10, BAR_START_Y + BAR_HEIGHT + 40);
    tft.print("Noise floor captured!");
}

static void scanDisplay() {
    // Persistent channel values (0-125 range) - NOT reset each frame
    static uint8_t channel[SCAN_CHANNELS] = {0};

    if (!scanner_initialized) {
        clearBarGraph();
        drawScannerFrame();
        memset(channel, 0, sizeof(channel));  // Only reset on init
        scanner_initialized = true;
    }

    // Single pass scan with exponential smoothing
    for (int i = 0; i < SCAN_CHANNELS && scanning && !exitRequested; ++i) {
        nrfSetChannel(i);
        nrfSetRX();  // MUST set PRIM_RX bit to actually receive! (not just CE high)
        delayMicroseconds(50);
        nrfDisable();

        int rpd = nrfCarrierDetected() ? 1 : 0;
        // Exponential smoothing: 50% old value + 50% new (scaled to 125)
        channel[i] = (channel[i] + rpd * 125) / 2;
    }

    if (scanning) {
        // Copy smoothed values to display array
        for (int i = 0; i < SCAN_CHANNELS; i++) {
            bar_peak_levels[i] = channel[i];
        }

        drawBarGraph();
    }
}

void scannerSetup() {
    exitRequested = false;
    scanning = true;
    uiDrawn = false;
    scanner_initialized = false;
    nrfAnimState = 0;
    nrfActiveIcon = -1;

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();

    // Title
    tft.fillRect(0, ICON_BAR_Y, SCALE_X(160), ICON_BAR_H, HALEHOUND_GUNMETAL);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(SCALE_X(35), ICON_BAR_Y + 4);
    tft.print("2.4GHz Scanner");

    drawNrfIconBar();

    // Initialize NRF24
    if (!nrfInit()) {
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setTextSize(2);
        drawCenteredText(100, "NRF24 NOT FOUND", HALEHOUND_HOTPINK, 2);
        tft.setTextSize(1);
        drawCenteredText(130, "Check wiring:", HALEHOUND_MAGENTA, 1);
        drawCenteredText(145, ("CE=GPIO" + String(NRF24_CE) + " CSN=GPIO" + String(NRF24_CSN)).c_str(), HALEHOUND_MAGENTA, 1);
        drawCenteredText(160, "Add 10uF cap on VCC!", HALEHOUND_VIOLET, 1);
        return;
    }

    clearBarGraph();
    noiseCalibrated = false;
    memset(scanChannel, 0, sizeof(scanChannel));

    #if CYD_DEBUG
    Serial.println("[SCANNER] NRF24 initialized successfully");
    #endif

    // Draw initial frame (axes, labels, markers) then start Core 0 scan task
    drawScannerFrame();
    scanner_initialized = true;
    startScanTask();
    uiDrawn = true;
}

void scannerLoop() {
    // Touch uses software bit-banged SPI - no conflict with NRF24 on hardware VSPI

    if (!uiDrawn) {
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
            // Calibrate icon
            if (tx >= nrfIconX[0] - 10 && tx < nrfIconX[0] + NRF_ICON_SIZE + 10) {
                stopScanTask();  // Stop Core 0 task — releases SPI
                // Reclaim SPI for calibration on Core 1
                nrfInit();
                calibrateBackgroundNoise();
                waitForTouchRelease();
                delay(200);
                // Full reset after calibration
                scanning = true;
                exitRequested = false;
                clearBarGraph();
                memset(scanChannel, 0, sizeof(scanChannel));
                tft.fillRect(BAR_START_X, BAR_START_Y, BAR_WIDTH, BAR_HEIGHT, TFT_BLACK);
                drawScannerFrame();
                startScanTask();  // Restart Core 0 scan
                return;
            }
            // Refresh icon
            if (tx >= nrfIconX[1] - 10) {
                stopScanTask();  // Stop Core 0 task — releases SPI
                waitForTouchRelease();
                delay(200);
                // Full reset
                scanning = true;
                exitRequested = false;
                clearBarGraph();
                memset(scanChannel, 0, sizeof(scanChannel));
                tft.fillRect(BAR_START_X, BAR_START_Y, BAR_WIDTH, BAR_HEIGHT, TFT_BLACK);
                drawScannerFrame();
                startScanTask();  // Restart Core 0 scan
                return;
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        exitRequested = true;
        return;
    }

    // CONSUMER: draw when Core 0 delivers new scan data
    if (scanFrameReady && scanning) {
        drawBarGraph();
        scanFrameReady = false;  // Release Core 0 for next scan pass
    }
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    bool hadTask = (scanTaskHandle != NULL);
    stopScanTask();  // Task handles nrfPowerDown() + SPI.end()
    if (!hadTask) {
        nrfPowerDown();  // No task was running — power down directly
    }
    scanning = false;
    exitRequested = false;
    scanner_initialized = false;
    uiDrawn = false;
}

}  // namespace Scanner
