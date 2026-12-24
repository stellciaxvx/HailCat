// ===========================================================================
// HailCat ReplayAttack - split out of subghz_attacks.cpp (Stage 4).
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
// REPLAY ATTACK IMPLEMENTATION
// ═══════════════════════════════════════════════════════════════════════════

namespace ReplayAttack {

// ═══════════════════════════════════════════════════════════════════════════
// RMT PROTOCOL TIMING STRUCTURES
// ═══════════════════════════════════════════════════════════════════════════

struct RCProtocol {
    uint16_t pulseLength;      // Base pulse length in microseconds
    uint8_t syncHigh, syncLow; // Sync pulse ratios
    uint8_t zeroHigh, zeroLow; // Zero bit ratios
    uint8_t oneHigh, oneLow;   // One bit ratios
    bool inverted;             // Invert logic levels
};

// Protocol lookup table - matches RCSwitch library
static const RCProtocol rcProtocols[] = {
    // Proto 0: Invalid/placeholder
    { 0, 0, 0, 0, 0, 0, 0, false },
    // Proto 1: PT2262, EV1527 (most common - garage doors, remotes)
    { 350, 1, 31, 1, 3, 3, 1, false },
    // Proto 2: KlikAanKlikUit
    { 650, 1, 10, 1, 2, 2, 1, false },
    // Proto 3: Tri-state remotes
    { 100, 30, 71, 4, 11, 9, 6, false },
    // Proto 4: Intertechno
    { 380, 1, 6, 1, 3, 3, 1, false },
    // Proto 5: TPI/I-C sockets
    { 500, 6, 14, 1, 2, 2, 1, false },
    // Proto 6: HT6P20B, Conrad RSL (inverted)
    { 450, 23, 1, 1, 2, 2, 1, true },
    // Proto 7: HS2303-PT
    { 150, 2, 62, 1, 6, 6, 1, false },
    // Proto 8:
    { 200, 3, 130, 7, 16, 3, 16, false },
    // Proto 9: (inverted)
    { 200, 130, 7, 16, 7, 16, 3, true },
    // Proto 10: Brennenstuhl (inverted)
    { 365, 18, 1, 3, 1, 1, 3, true },
    // Proto 11: (inverted)
    { 270, 36, 1, 1, 2, 2, 1, true },
    // Proto 12: (inverted)
    { 320, 36, 1, 1, 2, 2, 1, true },
};
static const int NUM_RC_PROTOCOLS = sizeof(rcProtocols) / sizeof(rcProtocols[0]);

// RMT symbol buffer for TX
#define RMT_MAX_SYMBOLS 128
static rmt_item32_t rmtSymbols[RMT_MAX_SYMBOLS];
static bool rmtInitialized = false;

// RMT RX for signal capture (GPIO35 doesn't work with attachInterrupt)
#define RMT_RX_CHANNEL    RMT_CHANNEL_1
#define RMT_RX_BUF_SIZE   2048
#define RMT_CLK_DIV       80    // 80MHz/80 = 1MHz (1 tick = 1us)
static RingbufHandle_t rmtRxRingBuf = NULL;
static bool rmtRxInitialized = false;

#ifdef NMRF_HAT
// Hat: GDO0 and GDO2 share GPIO 22 — RMT TX and RX can't run simultaneously
static void pauseRmtRx() {
    if (rmtRxInitialized) {
        rmt_rx_stop(RMT_RX_CHANNEL);
        rmt_driver_uninstall(RMT_RX_CHANNEL);
        rmtRxInitialized = false;
        rmtRxRingBuf = NULL;
    }
}

static void resumeRmtRx() {
    if (rmtRxInitialized) return;
    rmt_config_t rxConfig = RMT_DEFAULT_CONFIG_RX((gpio_num_t)CC1101_GDO2, RMT_RX_CHANNEL);
    rxConfig.clk_div = RMT_CLK_DIV;
    rxConfig.rx_config.filter_en = true;
    rxConfig.rx_config.filter_ticks_thresh = 100;
    rxConfig.rx_config.idle_threshold = 12000;
    if (rmt_config(&rxConfig) == ESP_OK) {
        if (rmt_driver_install(RMT_RX_CHANNEL, RMT_RX_BUF_SIZE, 0) == ESP_OK) {
            rmt_get_ringbuf_handle(RMT_RX_CHANNEL, &rmtRxRingBuf);
            rmt_rx_start(RMT_RX_CHANNEL, true);
            rmtRxInitialized = true;
        }
    }
}
#endif

// ═══════════════════════════════════════════════════════════════════════════
// FREQUENCY LIST
// ═══════════════════════════════════════════════════════════════════════════

static const uint32_t frequencyList[] = {
    300000000, 303875000, 304250000, 310000000, 315000000, 318000000,
    390000000, 418000000, 433075000, 433420000, 433920000, 434420000,
    434775000, 438900000, 868350000, 915000000, 925000000
};
static const int frequencyCount = sizeof(frequencyList) / sizeof(frequencyList[0]);

// ═══════════════════════════════════════════════════════════════════════════
// STATE VARIABLES
// ═══════════════════════════════════════════════════════════════════════════

static bool initialized = false;
static bool exitRequested = false;
static int currentFreqIndex = 10;  // Default to 433.920 MHz

// Captured signal
static RCSwitch rcSwitch;
static bool signalCaptured = false;
static unsigned long capturedValue = 0;
static int capturedBitLength = 0;
static int capturedProtocol = 0;

// Auto-scan
static bool autoScanEnabled = false;
static int autoScanIndex = 0;
static unsigned long autoScanLastChange = 0;
static bool autoScanPaused = false;
static unsigned long autoScanPauseTime = 0;
#define AUTO_SCAN_DWELL_MS 100
#define AUTO_SCAN_RSSI_THRESHOLD -60
#define AUTO_SCAN_PAUSE_MS 2000

// Profiles
#define EEPROM_SIZE 512
#define EEPROM_PROFILE_START 100
#define EEPROM_PROFILE_COUNT_ADDR 0
static int profileCount = 0;

// ═══════════════════════════════════════════════════════════════════════════
// FFT WATERFALL VARIABLES
// ═══════════════════════════════════════════════════════════════════════════

#define FFT_SAMPLES_SUB 256
#define FFT_FREQUENCY_SUB 5000
static const unsigned long sampling_period_sub = round(1000000.0 / FFT_FREQUENCY_SUB);

static double vRealSUB[FFT_SAMPLES_SUB];
static double vImagSUB[FFT_SAMPLES_SUB];
static ArduinoFFT<double> FFTSUB = ArduinoFFT<double>();

static byte palette_red[128], palette_green[128], palette_blue[128];
static double attenuation_sub = 10;
static unsigned int epoch_sub = 0;
static bool paletteInitialized = false;

// Initialize color palette - HAILCAT CYBERPUNK (matches packet monitor)
static void initPalette() {
    if (paletteInitialized) return;

    // Stage 1 (0-31): Black → Deep Purple (emerging from darkness)
    for (int i = 0; i < 32; i++) {
        palette_red[i] = (i * 15) / 31;
        palette_green[i] = 0;
        palette_blue[i] = (i * 20) / 31;
    }
    // Stage 2 (32-63): Deep Purple → Electric Blue (the glow begins)
    for (int i = 32; i < 64; i++) {
        int t = i - 32;
        palette_red[i] = 15 - (t * 15) / 31;
        palette_green[i] = (t * 31) / 31;
        palette_blue[i] = 20 + (t * 11) / 31;
    }
    // Stage 3 (64-95): Electric Blue → Hot Pink (MAXIMUM POP)
    for (int i = 64; i < 96; i++) {
        int t = i - 64;
        palette_red[i] = (t * 31) / 31;
        palette_green[i] = 31 - (t * 31) / 31;
        palette_blue[i] = 31;
    }
    // Stage 4 (96-127): Hot Pink → White (blowout at peak)
    for (int i = 96; i < 128; i++) {
        int t = i - 96;
        palette_red[i] = 31;
        palette_green[i] = (t * 63) / 31;
        palette_blue[i] = 31;
    }

    paletteInitialized = true;
}

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE FFT ENGINE
// Core 0: RSSI sampling + FFT compute (CPU-intensive, ~51ms per frame)
// Core 1: Waterfall drawing + touch/buttons + auto-scan
// CC1101 SPI access protected by mutex (both cores need it)
// ═══════════════════════════════════════════════════════════════════════════

static SemaphoreHandle_t cc1101Mtx = NULL;
static TaskHandle_t fftTaskHandle = NULL;
static volatile bool fftTaskRunning = false;

// Shared FFT result buffer — Core 0 writes, Core 1 reads
#define FFT_LINE_WIDTH (SCREEN_WIDTH / 2)  // half of screen width
static volatile int* fftKValues = nullptr;
static volatile int fftMaxK = 0;
static volatile bool fftFrameReady = false;

static inline bool cc1101Lock(TickType_t timeout = pdMS_TO_TICKS(100)) {
    return cc1101Mtx && xSemaphoreTake(cc1101Mtx, timeout) == pdTRUE;
}
static inline void cc1101Unlock() {
    if (cc1101Mtx) xSemaphoreGive(cc1101Mtx);
}

// Core 0 FFT task — samples RSSI + computes FFT, stores results for Core 1 to draw
static void fftTask(void* param) {
    fftTaskRunning = true;

    while (!exitRequested && initialized) {
        // Wait for previous frame to be drawn before overwriting
        if (fftFrameReady) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }

        #define ALPHA_TASK 0.2f
        float ewmaRSSI = -50;

        // Acquire CC1101 mutex for RSSI sampling (~51ms)
        if (!cc1101Lock(pdMS_TO_TICKS(200))) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        unsigned long microseconds = micros();
        for (int i = 0; i < FFT_SAMPLES_SUB; i++) {
            int rssi = ELECHOUSE_cc1101.getRssi();
            rssi += 100;
            ewmaRSSI = (ALPHA_TASK * rssi) + ((1 - ALPHA_TASK) * ewmaRSSI);
            vRealSUB[i] = ewmaRSSI * 2;
            vImagSUB[i] = 1;
            while (micros() - microseconds < sampling_period_sub) { }
            microseconds += sampling_period_sub;
        }

        cc1101Unlock();  // Release CC1101 — FFT compute doesn't need SPI

        // DC offset removal
        double mean = 0;
        for (uint16_t i = 0; i < FFT_SAMPLES_SUB; i++) mean += vRealSUB[i];
        mean /= FFT_SAMPLES_SUB;
        for (uint16_t i = 0; i < FFT_SAMPLES_SUB; i++) vRealSUB[i] -= mean;

        // FFT compute
        FFTSUB.windowing(vRealSUB, FFT_SAMPLES_SUB, FFTWindow::Hamming, FFTDirection::Forward);
        FFTSUB.compute(vRealSUB, vImagSUB, FFT_SAMPLES_SUB, FFTDirection::Forward);
        FFTSUB.complexToMagnitude(vRealSUB, vImagSUB, FFT_SAMPLES_SUB);

        // Compute k-values for each pixel position
        const unsigned int half_width = FFT_LINE_WIDTH;
        float scale = (float)half_width / (float)(FFT_SAMPLES_SUB >> 1);
        int maxK = 0;

        for (int j = 0; j < (int)half_width; j++) {
            int fft_idx = (int)(j / scale);
            if (fft_idx >= (FFT_SAMPLES_SUB >> 1)) fft_idx = (FFT_SAMPLES_SUB >> 1) - 1;
            int k = vRealSUB[fft_idx] / attenuation_sub;
            if (k > maxK) maxK = k;
            if (k > 127) k = 127;
            if (k < 0) k = 0;
            fftKValues[j] = k;
        }

        fftMaxK = maxK;
        fftFrameReady = true;

        vTaskDelay(1);
    }

    fftTaskRunning = false;
    vTaskDelete(NULL);
}

static void startFFTTask() {
    if (fftTaskHandle != NULL) return;
    if (cc1101Mtx == NULL) cc1101Mtx = xSemaphoreCreateMutex();
    xTaskCreatePinnedToCore(fftTask, "fftSample", 8192, NULL, 1, &fftTaskHandle, 0);
}

static void stopFFTTask() {
    // exitRequested already set by caller — task checks it
    if (fftTaskHandle == NULL) return;

    unsigned long start = millis();
    while (fftTaskRunning && (millis() - start < 500)) {
        delay(10);
    }

    if (fftTaskRunning) {
        vTaskDelete(fftTaskHandle);
    }

    fftTaskHandle = NULL;
    fftTaskRunning = false;
}

// Core 1: Draw one waterfall line from shared FFT buffer
static void drawWaterfallLine() {
    if (!fftFrameReady) return;

    const unsigned int center_x = SCREEN_WIDTH / 2;
    const unsigned int half_width = FFT_LINE_WIDTH;
    const unsigned int waterfall_y = CONTENT_Y_START + 17;
    const unsigned int waterfall_height = SCREEN_HEIGHT - waterfall_y - 5;

    // Right side waterfall
    for (int j = 0; j < (int)half_width; j++) {
        int k = fftKValues[j];
        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x + j, epoch_sub + waterfall_y, color);
    }

    // Left side waterfall (mirrored)
    for (int j = 0; j < (int)half_width; j++) {
        int k = fftKValues[j];
        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x - j - 1, epoch_sub + waterfall_y, color);
    }

    // Auto-scale attenuation
    double tattenuation = fftMaxK / 127.0;
    if (tattenuation > attenuation_sub) {
        attenuation_sub = tattenuation;
    }

    // Advance waterfall row
    epoch_sub++;
    if (epoch_sub >= waterfall_height) {
        epoch_sub = 0;
    }

    fftFrameReady = false;
}

// Legacy single-threaded FFT (kept for reference, replaced by fftTask + drawWaterfallLine)
static void doSamplingFFT() {
    unsigned long microseconds = micros();

    #define ALPHA_SUB 0.2
    float ewmaRSSI = -50;

    // Sample RSSI from CC1101
    for (int i = 0; i < FFT_SAMPLES_SUB; i++) {
        int rssi = ELECHOUSE_cc1101.getRssi();
        rssi += 100;  // Shift to positive range

        ewmaRSSI = (ALPHA_SUB * rssi) + ((1 - ALPHA_SUB) * ewmaRSSI);

        vRealSUB[i] = ewmaRSSI * 2;
        vImagSUB[i] = 1;

        while (micros() - microseconds < sampling_period_sub) {
            // Busy wait for precise timing
        }
        microseconds += sampling_period_sub;
    }

    // Remove DC offset
    double mean = 0;
    for (uint16_t i = 0; i < FFT_SAMPLES_SUB; i++) {
        mean += vRealSUB[i];
    }
    mean /= FFT_SAMPLES_SUB;
    for (uint16_t i = 0; i < FFT_SAMPLES_SUB; i++) {
        vRealSUB[i] -= mean;
    }

    // Perform FFT (old-style API matching original ESP32-DIV)
    FFTSUB.windowing(vRealSUB, FFT_SAMPLES_SUB, FFTWindow::Hamming, FFTDirection::Forward);
    FFTSUB.compute(vRealSUB, vImagSUB, FFT_SAMPLES_SUB, FFTDirection::Forward);
    FFTSUB.complexToMagnitude(vRealSUB, vImagSUB, FFT_SAMPLES_SUB);

    // ═══════════════════════════════════════════════════════════════════════
    // WATERFALL DISPLAY - Centered, mirrored from middle of screen
    // ═══════════════════════════════════════════════════════════════════════

    const unsigned int center_x = SCREEN_WIDTH / 2;
    const unsigned int half_width = min((int)(FFT_SAMPLES_SUB >> 1), (int)center_x);
    const unsigned int waterfall_y = CONTENT_Y_START + 17;
    const unsigned int waterfall_height = SCREEN_HEIGHT - waterfall_y - 5;

    int max_k = 0;
    float scale = (float)half_width / (float)(FFT_SAMPLES_SUB >> 1);

    // Right side waterfall
    for (int j = 0; j < half_width; j++) {
        int fft_idx = (int)(j / scale);
        if (fft_idx >= (FFT_SAMPLES_SUB >> 1)) fft_idx = (FFT_SAMPLES_SUB >> 1) - 1;

        int k = vRealSUB[fft_idx] / attenuation_sub;
        if (k > max_k) max_k = k;
        if (k > 127) k = 127;
        if (k < 0) k = 0;

        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x + j, epoch_sub + waterfall_y, color);
    }

    // Left side waterfall (mirrored)
    for (int j = 0; j < half_width; j++) {
        int fft_idx = (int)(j / scale);
        if (fft_idx >= (FFT_SAMPLES_SUB >> 1)) fft_idx = (FFT_SAMPLES_SUB >> 1) - 1;

        int k = vRealSUB[fft_idx] / attenuation_sub;
        if (k > 127) k = 127;
        if (k < 0) k = 0;

        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x - j - 1, epoch_sub + waterfall_y, color);
    }

    // Auto-scale attenuation
    double tattenuation = max_k / 127.0;
    if (tattenuation > attenuation_sub) {
        attenuation_sub = tattenuation;
    }

    // Advance waterfall row
    epoch_sub++;
    if (epoch_sub >= waterfall_height) {
        epoch_sub = 0;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// DISPLAY FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

static void updateDisplay() {
    // Status bar below icon bar
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, 14, HALEHOUND_BLACK);
    tft.setTextSize(1);

    // Frequency
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(5, CONTENT_Y_START + 2);
    if (autoScanEnabled) {
        tft.setTextColor(autoScanPaused ? HALEHOUND_HOTPINK : HALEHOUND_BRIGHT);
        tft.print(frequencyList[autoScanIndex] / 1000000.0, 3);
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.print(" SCAN");
    } else {
        tft.setTextColor(HALEHOUND_BRIGHT);
        tft.print(frequencyList[currentFreqIndex] / 1000000.0, 3);
        tft.setTextColor(HALEHOUND_MAGENTA);
        tft.print(" MHz");
    }

    // Signal info (if captured)
    if (signalCaptured) {
        tft.setCursor(SCALE_X(120), CONTENT_Y_START + 2);
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.print("P");
        tft.print(capturedProtocol);
        tft.print(" ");
        tft.print(capturedBitLength);
        tft.print("b");
    }

    // RSSI + CC1101 tune (mutex protects from Core 0 FFT sampling)
    int rssi = -99;
    if (cc1101Lock(pdMS_TO_TICKS(60))) {
        rssi = ELECHOUSE_cc1101.getRssi();

        // Tune CC1101
        cc1101PaSetIdle();
        if (autoScanEnabled) {
            ELECHOUSE_cc1101.setMHZ(frequencyList[autoScanIndex] / 1000000.0);
        } else {
            ELECHOUSE_cc1101.setMHZ(frequencyList[currentFreqIndex] / 1000000.0);
        }
        cc1101PaSetRx();
        cc1101Unlock();
    }

    tft.setCursor(SCALE_X(190), CONTENT_Y_START + 2);
    tft.setTextColor(rssi > -60 ? HALEHOUND_HOTPINK : HALEHOUND_VIOLET);
    tft.print(rssi);
}

// Icon bar configuration - MATCHES ORIGINAL (5 icons)
#define RA_ICON_SIZE 16
#define RA_ICON_NUM 5
static int raIconX[RA_ICON_NUM] = {SCALE_X(90), SCALE_X(130), SCALE_X(170), SCALE_X(210), 10};
static const unsigned char* raIcons[RA_ICON_NUM] = {
    bitmap_icon_sort_up_plus,      // 0: Next freq
    bitmap_icon_sort_down_minus,   // 1: Prev freq
    bitmap_icon_flash,             // 2: REPLAY (transmit captured signal)
    bitmap_icon_floppy,            // 3: Save/Profiles
    bitmap_icon_go_back            // 4: Back
};

// Draw icon bar - MATCHES ORIGINAL HALEHOUND
static void drawReplayUI() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_PANEL);
    for (int i = 0; i < RA_ICON_NUM; i++) {
        tft.drawBitmap(raIconX[i], ICON_BAR_Y, raIcons[i], RA_ICON_SIZE, RA_ICON_SIZE, HALEHOUND_MAGENTA);
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

static void drawUI() {
    // Separator below status bar
    tft.drawLine(0, CONTENT_Y_START + 15, SCREEN_WIDTH, CONTENT_Y_START + 15, HALEHOUND_HOTPINK);

    // Skull splatter watermark - full screen
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, HALEHOUND_WATERMARK_DIM);  // Dark cyan watermark
}

static void drawSignalCaptured() {
    int panelX = SCALE_X(20);
    int panelY = SCALE_Y(100);
    int panelW = CONTENT_INNER_W;
    int panelH = SCALE_Y(90);

    // Flash effect
    tft.fillRect(panelX, panelY, panelW, panelH, HALEHOUND_HOTPINK);
    delay(50);
    tft.fillRect(panelX, panelY, panelW, panelH, HALEHOUND_DARK);

    // Draw capture panel with border
    tft.drawRect(panelX, panelY, panelW, panelH, HALEHOUND_HOTPINK);
    tft.drawRect(panelX + 1, panelY + 1, panelW - 2, panelH - 2, HALEHOUND_MAGENTA);

    // Header
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(SCALE_X(55), panelY + 8);
    tft.print(">> CAPTURED <<");

    // Value (larger, centered)
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.setCursor(panelX + 10, panelY + 25);
    tft.print(capturedValue);

    // Details row
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(panelX + 10, panelY + 45);
    tft.print("P:");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print(capturedProtocol);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.print(" B:");
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print(capturedBitLength);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.print(" ");
    tft.setTextColor(HALEHOUND_BRIGHT);
    if (autoScanEnabled) {
        tft.print(frequencyList[autoScanIndex] / 1000000.0, 2);
    } else {
        tft.print(frequencyList[currentFreqIndex] / 1000000.0, 2);
    }

    // Action hint
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setCursor(SCALE_X(50), panelY + panelH - 15);
    tft.print("TAP CENTER: REPLAY");
}

// ═══════════════════════════════════════════════════════════════════════════
// RMT DRIVER
// ═══════════════════════════════════════════════════════════════════════════

bool initRMT() {
    if (rmtInitialized) return true;

    rmt_config_t config = RMT_DEFAULT_CONFIG_TX((gpio_num_t)CC1101_GDO0, RMT_CHANNEL_0);
    config.clk_div = 80;  // 1μs resolution (80MHz / 80 = 1MHz)
    config.tx_config.idle_level = RMT_IDLE_LEVEL_LOW;
    config.tx_config.idle_output_en = true;

    esp_err_t err = rmt_config(&config);
    if (err != ESP_OK) {
        #if CYD_DEBUG
        Serial.println("[RMT] Config failed: " + String(err));
        #endif
        return false;
    }

    err = rmt_driver_install(RMT_CHANNEL_0, 0, 0);
    if (err != ESP_OK) {
        #if CYD_DEBUG
        Serial.println("[RMT] Driver install failed: " + String(err));
        #endif
        return false;
    }

    rmtInitialized = true;
    #if CYD_DEBUG
    Serial.println("[RMT] Initialized on GPIO " + String(CC1101_GDO0));
    #endif
    return true;
}

bool isRMTInitialized() {
    return rmtInitialized;
}

void rmtTransmit(rmt_item32_t* items, size_t numItems) {
    if (!rmtInitialized) return;
    rmt_write_items(RMT_CHANNEL_0, items, numItems, true);
    rmt_wait_tx_done(RMT_CHANNEL_0, portMAX_DELAY);
}

static int buildRMTSymbols(int protocol, unsigned long value, int bitLength) {
    if (protocol < 1 || protocol >= NUM_RC_PROTOCOLS) {
        return 0;
    }

    const RCProtocol& proto = rcProtocols[protocol];
    uint8_t highLevel = proto.inverted ? 0 : 1;
    uint8_t lowLevel = proto.inverted ? 1 : 0;

    int idx = 0;

    // Data bits (MSB first)
    for (int i = bitLength - 1; i >= 0 && idx < RMT_MAX_SYMBOLS - 1; i--) {
        if ((value >> i) & 1) {
            // One bit
            rmtSymbols[idx].level0 = highLevel;
            rmtSymbols[idx].duration0 = proto.pulseLength * proto.oneHigh;
            rmtSymbols[idx].level1 = lowLevel;
            rmtSymbols[idx].duration1 = proto.pulseLength * proto.oneLow;
        } else {
            // Zero bit
            rmtSymbols[idx].level0 = highLevel;
            rmtSymbols[idx].duration0 = proto.pulseLength * proto.zeroHigh;
            rmtSymbols[idx].level1 = lowLevel;
            rmtSymbols[idx].duration1 = proto.pulseLength * proto.zeroLow;
        }
        idx++;
    }

    // Sync pulse after data
    rmtSymbols[idx].level0 = highLevel;
    rmtSymbols[idx].duration0 = proto.pulseLength * proto.syncHigh;
    rmtSymbols[idx].level1 = lowLevel;
    rmtSymbols[idx].duration1 = proto.pulseLength * proto.syncLow;
    idx++;

    return idx;
}

// ═══════════════════════════════════════════════════════════════════════════
// RMT RX SIGNAL DECODING (replaces RCSwitch interrupt-based detection)
// ═══════════════════════════════════════════════════════════════════════════

// Check if pulse duration is within tolerance of target
static bool pulseMatch(uint32_t duration, uint32_t target, uint8_t tolerance = 60) {
    uint32_t tol = (target * tolerance) / 100;
    return (duration >= (target - tol) && duration <= (target + tol));
}

// Decode RMT items into signal value, returns true if valid signal found
static bool decodeRmtSignal(rmt_item32_t* items, size_t itemCount,
                            unsigned long* outValue, int* outBitLength, int* outProtocol) {
    if (itemCount < 8) return false;  // Need at least sync + some bits

    // Try each protocol
    for (int proto = 1; proto < NUM_RC_PROTOCOLS; proto++) {
        const RCProtocol& p = rcProtocols[proto];
        if (p.pulseLength == 0) continue;

        // Look for sync pulse in the data
        for (size_t i = 0; i < itemCount - 1; i++) {
            uint32_t high = items[i].duration0;
            uint32_t low = items[i].duration1;

            // Check for sync: short high, long low (or inverted)
            uint32_t expectedSyncHigh = p.pulseLength * p.syncHigh;
            uint32_t expectedSyncLow = p.pulseLength * p.syncLow;

            bool syncFound = false;
            if (!p.inverted) {
                syncFound = pulseMatch(high, expectedSyncHigh, 70) &&
                           pulseMatch(low, expectedSyncLow, 70);
            } else {
                syncFound = pulseMatch(low, expectedSyncHigh, 70) &&
                           pulseMatch(high, expectedSyncLow, 70);
            }

            if (!syncFound) continue;

            // Found potential sync, try to decode bits
            unsigned long value = 0;
            int bitCount = 0;
            bool valid = true;

            // Decode subsequent items as data bits
            for (size_t j = i + 1; j < itemCount && bitCount < 32; j++) {
                uint32_t h = items[j].duration0;
                uint32_t l = items[j].duration1;

                // Skip if this looks like another sync (end of packet)
                if (l > p.pulseLength * 10) break;

                uint32_t expectedZeroHigh = p.pulseLength * p.zeroHigh;
                uint32_t expectedZeroLow = p.pulseLength * p.zeroLow;
                uint32_t expectedOneHigh = p.pulseLength * p.oneHigh;
                uint32_t expectedOneLow = p.pulseLength * p.oneLow;

                bool isZero, isOne;
                if (!p.inverted) {
                    isZero = pulseMatch(h, expectedZeroHigh) && pulseMatch(l, expectedZeroLow);
                    isOne = pulseMatch(h, expectedOneHigh) && pulseMatch(l, expectedOneLow);
                } else {
                    isZero = pulseMatch(l, expectedZeroHigh) && pulseMatch(h, expectedZeroLow);
                    isOne = pulseMatch(l, expectedOneHigh) && pulseMatch(h, expectedOneLow);
                }

                if (isZero) {
                    value = (value << 1) | 0;
                    bitCount++;
                } else if (isOne) {
                    value = (value << 1) | 1;
                    bitCount++;
                } else {
                    // Unknown bit pattern, stop
                    break;
                }
            }

            // Valid if we got enough bits
            if (bitCount >= 8 && value != 0) {
                *outValue = value;
                *outBitLength = bitCount;
                *outProtocol = proto;
                return true;
            }
        }
    }

    return false;
}

// ═══════════════════════════════════════════════════════════════════════════
// PUBLIC FUNCTIONS
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    if (initialized) return;

    // Heap-allocate FFT k-value buffer (saves DRAM .bss for 3.5" CYD)
    if (!fftKValues) {
        fftKValues = (volatile int*)calloc(FFT_LINE_WIDTH, sizeof(int));
    }

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Initializing Replay Attack...");
    #endif

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawReplayUI();  // Icon bar instead of title bar

    // Deselect other SPI devices so they don't interfere
    pinMode(NRF24_CSN, OUTPUT);
    digitalWrite(NRF24_CSN, HIGH);  // Deselect NRF24 (GPIO4)
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);       // Deselect SD (GPIO5)

    // Reset SPI bus so ELECHOUSE can configure fresh (same pattern as working NRF24)
    SPI.end();
    delay(5);

    // Safe check — ELECHOUSE has blocking MISO loops that freeze with no CC1101
    if (!cc1101SafeCheck()) {
        #if CYD_DEBUG
        Serial.println("[REPLAY] CC1101 not detected (safe check)");
        #endif
        return;
    }

    // Configure CC1101 SPI and GDO pins
    ELECHOUSE_cc1101.setSpiPin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, CC1101_CS);
    ELECHOUSE_cc1101.setGDO(CC1101_GDO0, CC1101_GDO2);

    // Initialize CC1101
    if (ELECHOUSE_cc1101.getCC1101()) {
        ELECHOUSE_cc1101.Init();
        ELECHOUSE_cc1101.setCCMode(0);       // Raw/RCSwitch mode - enables serial data on GDO2
        ELECHOUSE_cc1101.setModulation(2);   // ASK/OOK modulation
        ELECHOUSE_cc1101.setRxBW(135.0);     // Narrow RX bandwidth — rejects off-freq noise
        ELECHOUSE_cc1101.setDRate(4.8);       // Low data rate — matches OOK remote timing
        ELECHOUSE_cc1101.setMHZ(frequencyList[currentFreqIndex] / 1000000.0);
        cc1101PaSetRx();

        #if CYD_DEBUG
        Serial.println("[SUBGHZ] CC1101 initialized on SPI18/19/23 CS27 GDO0=22 GDO2=35");
        #endif
    } else {
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] CC1101 not found! Check wiring.");
        #endif
        tft.setTextColor(TFT_RED);
        tft.setCursor(10, 100);
        tft.print("ERROR: CC1101 not found!");
        tft.setCursor(10, 115);
        tft.print("Check SPI wiring!");
        delay(2000);
    }

    // Initialize RMT RX for signal capture (GPIO35 doesn't work with attachInterrupt)
    // Using RMT hardware peripheral instead - captures pulses via DMA, no interrupts needed
    {
        rmt_config_t rxConfig = RMT_DEFAULT_CONFIG_RX((gpio_num_t)CC1101_GDO2, RMT_RX_CHANNEL);
        rxConfig.clk_div = RMT_CLK_DIV;  // 1 tick = 1 microsecond
        rxConfig.rx_config.filter_en = true;
        rxConfig.rx_config.filter_ticks_thresh = 100;  // Ignore pulses < 100us (noise)
        rxConfig.rx_config.idle_threshold = 12000;     // End packet after 12ms idle

        esp_err_t err = rmt_config(&rxConfig);
        if (err == ESP_OK) {
            err = rmt_driver_install(RMT_RX_CHANNEL, RMT_RX_BUF_SIZE, 0);
        }
        if (err == ESP_OK) {
            rmt_get_ringbuf_handle(RMT_RX_CHANNEL, &rmtRxRingBuf);
            rmt_rx_start(RMT_RX_CHANNEL, true);
            rmtRxInitialized = true;
            #if CYD_DEBUG
            Serial.println("[SUBGHZ] RMT RX initialized on GPIO35");
            #endif
        } else {
            #if CYD_DEBUG
            Serial.printf("[SUBGHZ] RMT RX init failed: %d\n", err);
            #endif
        }
    }

    // Load profile count from EEPROM
    EEPROM.begin(EEPROM_SIZE);
    profileCount = EEPROM.read(EEPROM_PROFILE_COUNT_ADDR);
    if (profileCount > MAX_PROFILES || profileCount < 0) {
        profileCount = 0;
    }
    EEPROM.end();

    // Reset state
    signalCaptured = false;
    capturedValue = 0;
    capturedBitLength = 0;
    capturedProtocol = 0;
    autoScanEnabled = false;
    exitRequested = false;

    // Initialize FFT waterfall
    initPalette();
    epoch_sub = 0;
    attenuation_sub = 10;
    fftFrameReady = false;
    fftTaskHandle = NULL;
    fftTaskRunning = false;

    drawUI();
    updateDisplay();

    initialized = true;

    // Launch Core 0 FFT sampling task
    startFFTTask();

    #if CYD_DEBUG
    Serial.printf("[SUBGHZ] Ready on %.3f MHz (FFT on Core 0)\n", frequencyList[currentFreqIndex] / 1000000.0);
    #endif
}

void loop() {
    if (!initialized) return;

    // Heartbeat debug
    static unsigned long lastHB = 0;
    if (millis() - lastHB > 2000) {
        Serial.printf("[HB] ReplayAttack rmtInit=%d ringBuf=%p\n", rmtRxInitialized, rmtRxRingBuf);
        lastHB = millis();
    }

    // Update touch buttons
    touchButtonsUpdate();

    // Icon bar touch handling
    static unsigned long lastIconTap = 0;
    if (millis() - lastIconTap > 200) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
                for (int i = 0; i < RA_ICON_NUM; i++) {
                    if (tx >= raIconX[i] && tx < raIconX[i] + RA_ICON_SIZE) {
                        lastIconTap = millis();
                        switch (i) {
                            case 0: // Next freq
                                if (!autoScanEnabled) { nextFrequency(); updateDisplay(); }
                                break;
                            case 1: // Prev freq
                                if (!autoScanEnabled) { prevFrequency(); updateDisplay(); }
                                break;
                            case 2: // REPLAY signal
                                if (signalCaptured) {
                                    sendSignal();
                                } else {
                                    // Flash "NO SIGNAL" feedback
                                    tft.fillRect(SCALE_X(60), SCALE_Y(140), SCALE_W(120), 20, HALEHOUND_HOTPINK);
                                    tft.setTextColor(HALEHOUND_BLACK);
                                    tft.setCursor(SCALE_X(70), SCALE_Y(144));
                                    tft.print("NO SIGNAL");
                                    delay(300);
                                    tft.fillRect(SCALE_X(60), SCALE_Y(140), SCALE_W(120), 20, HALEHOUND_BLACK);
                                }
                                break;
                            case 3: // Profiles/Save
                                // TODO: Profile menu
                                break;
                            case 4: // Back
                                exitRequested = true;
                                return;
                        }
                        break;
                    }
                }
            }
        }
    }

    // Handle frequency change (LEFT/RIGHT)
    if (buttonPressed(BTN_LEFT)) {
        if (!autoScanEnabled) {
            prevFrequency();
            updateDisplay();
        }
    }

    if (buttonPressed(BTN_RIGHT)) {
        if (!autoScanEnabled) {
            nextFrequency();
            updateDisplay();
        }
    }

    // Toggle auto-scan (UP)
    if (buttonPressed(BTN_UP)) {
        toggleAutoScan();
        updateDisplay();
    }

    // Send signal (SELECT)
    if (buttonPressed(BTN_SELECT)) {
        if (signalCaptured) {
            sendSignal();
        }
    }

    // Exit (BACK or BOOT)
    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        exitRequested = true;
        return;
    }

    // Auto-scan logic
    if (autoScanEnabled) {
        unsigned long now = millis();

        if (autoScanPaused) {
            // Check if pause time expired
            if (now - autoScanPauseTime >= AUTO_SCAN_PAUSE_MS) {
                autoScanPaused = false;
                autoScanLastChange = now;
            }
        } else {
            // Check if dwell time expired
            if (now - autoScanLastChange >= AUTO_SCAN_DWELL_MS) {
                // Move to next frequency
                autoScanIndex = (autoScanIndex + 1) % frequencyCount;
                autoScanLastChange = now;

                // Tune CC1101 (mutex protects from Core 0 FFT sampling)
                if (cc1101Lock(pdMS_TO_TICKS(60))) {
                    cc1101PaSetIdle();
                    ELECHOUSE_cc1101.setMHZ(frequencyList[autoScanIndex] / 1000000.0);
                    cc1101PaSetRx();
                    cc1101Unlock();
                }

                updateDisplay();
            }

            // Check RSSI for signal
            if (cc1101Lock(pdMS_TO_TICKS(10))) {
                int rssi = ELECHOUSE_cc1101.getRssi();
                cc1101Unlock();
                if (rssi > AUTO_SCAN_RSSI_THRESHOLD) {
                    autoScanPaused = true;
                    autoScanPauseTime = now;
                    updateDisplay();
                }
            }
        }
    }

    // Check for received signal via RMT (hardware capture, no interrupts)
    if (rmtRxInitialized && rmtRxRingBuf != NULL) {
        size_t rxSize = 0;
        rmt_item32_t* items = (rmt_item32_t*)xRingbufferReceive(rmtRxRingBuf, &rxSize, pdMS_TO_TICKS(5));

        if (items != NULL && rxSize > 0) {
            size_t itemCount = rxSize / sizeof(rmt_item32_t);

            // DEBUG: Show raw RMT data
            Serial.printf("[RMT] Got %d items\n", itemCount);
            if (itemCount > 0 && itemCount < 50) {
                for (size_t i = 0; i < min(itemCount, (size_t)5); i++) {
                    Serial.printf("  [%d] d0=%u d1=%u\n", i, items[i].duration0, items[i].duration1);
                }
            }

            unsigned long newValue = 0;
            int newBitLength = 0;
            int newProtocol = 0;

            if (decodeRmtSignal(items, itemCount, &newValue, &newBitLength, &newProtocol)) {
                capturedValue = newValue;
                capturedBitLength = newBitLength;
                capturedProtocol = newProtocol;
                signalCaptured = true;

                // If auto-scanning, save the frequency where signal was found
                if (autoScanEnabled) {
                    currentFreqIndex = autoScanIndex;
                }

                #if CYD_DEBUG
                Serial.println("[SUBGHZ] Captured: " + String(capturedValue) +
                              " (" + String(capturedBitLength) + " bits, proto " +
                              String(capturedProtocol) + ")");
                #endif

                drawSignalCaptured();
            }

            // Return buffer to ring buffer
            vRingbufferReturnItem(rmtRxRingBuf, (void*)items);
        }
    }

    // FFT waterfall — Core 0 samples + computes, Core 1 draws
    drawWaterfallLine();
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    // Stop Core 0 FFT task first
    exitRequested = true;
    stopFFTTask();

    // Stop RMT RX
    if (rmtRxInitialized) {
        rmt_rx_stop(RMT_RX_CHANNEL);
        rmt_driver_uninstall(RMT_RX_CHANNEL);
        rmtRxInitialized = false;
        rmtRxRingBuf = NULL;
    }

    // Stop RMT TX
    if (rmtInitialized) {
        rmt_driver_uninstall(RMT_CHANNEL_0);
        rmtInitialized = false;
    }

    cc1101PaSetIdle();
    spiDeselect();

    // Clean up mutex
    if (cc1101Mtx) {
        vSemaphoreDelete(cc1101Mtx);
        cc1101Mtx = NULL;
    }

    initialized = false;
    exitRequested = false;
    fftFrameReady = false;
    if (fftKValues) { free((void*)fftKValues); fftKValues = nullptr; }

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Cleanup complete");
    #endif
}

// ═══════════════════════════════════════════════════════════════════════════
// FREQUENCY CONTROL
// ═══════════════════════════════════════════════════════════════════════════

int getFrequencyCount() {
    return frequencyCount;
}

uint32_t getFrequency(int index) {
    if (index < 0 || index >= frequencyCount) return 0;
    return frequencyList[index];
}

float getFrequencyMHz(int index) {
    return getFrequency(index) / 1000000.0;
}

void setFrequencyIndex(int index) {
    if (index < 0) index = frequencyCount - 1;
    if (index >= frequencyCount) index = 0;
    currentFreqIndex = index;

    if (cc1101Lock(pdMS_TO_TICKS(60))) {
        cc1101PaSetIdle();
        ELECHOUSE_cc1101.setMHZ(frequencyList[currentFreqIndex] / 1000000.0);
        cc1101PaSetRx();
        cc1101Unlock();
    }

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Frequency: " + String(frequencyList[currentFreqIndex] / 1000000.0, 3) + " MHz");
    #endif
}

int getFrequencyIndex() {
    return currentFreqIndex;
}

uint32_t getCurrentFrequency() {
    return frequencyList[currentFreqIndex];
}

float getCurrentFrequencyMHz() {
    return frequencyList[currentFreqIndex] / 1000000.0;
}

void nextFrequency() {
    setFrequencyIndex(currentFreqIndex + 1);
}

void prevFrequency() {
    setFrequencyIndex(currentFreqIndex - 1);
}

// ═══════════════════════════════════════════════════════════════════════════
// AUTO-SCAN
// ═══════════════════════════════════════════════════════════════════════════

void setAutoScan(bool enabled) {
    autoScanEnabled = enabled;
    if (enabled) {
        autoScanIndex = 0;
        autoScanLastChange = millis();
        autoScanPaused = false;
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] Auto-scan ENABLED");
        #endif
    } else {
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] Auto-scan DISABLED");
        #endif
    }
}

void toggleAutoScan() {
    setAutoScan(!autoScanEnabled);
}

bool isAutoScanEnabled() {
    return autoScanEnabled;
}

bool isAutoScanPaused() {
    return autoScanPaused;
}

// ═══════════════════════════════════════════════════════════════════════════
// SIGNAL CAPTURE
// ═══════════════════════════════════════════════════════════════════════════

bool hasSignal() {
    return signalCaptured;
}

unsigned long getCapturedValue() {
    return capturedValue;
}

int getCapturedBitLength() {
    return capturedBitLength;
}

int getCapturedProtocol() {
    return capturedProtocol;
}

int getRSSI() {
    return ELECHOUSE_cc1101.getRssi();
}

void clearSignal() {
    signalCaptured = false;
    capturedValue = 0;
    capturedBitLength = 0;
    capturedProtocol = 0;
}

// ═══════════════════════════════════════════════════════════════════════════
// SIGNAL TRANSMISSION
// ═══════════════════════════════════════════════════════════════════════════

void sendSignal() {
    sendSignal(capturedValue, capturedBitLength, capturedProtocol);
}

void sendSignal(unsigned long value, int bitLength, int protocol) {
    if (value == 0 || bitLength == 0 || protocol == 0) {
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] No signal to send");
        #endif
        return;
    }

    // Disable receive
    rcSwitch.disableReceive();
    #ifdef NMRF_HAT
    pauseRmtRx();  // Hat: GDO0==GDO2, must stop RMT RX before TX
    #endif
    delay(50);

    // Switch CC1101 to TX mode at max power (mutex protects from Core 0 FFT)
    if (cc1101Lock(pdMS_TO_TICKS(200))) {
        ELECHOUSE_cc1101.setPA(12);
        cc1101PaSetTx();
        cc1101Unlock();
    }

    tft.fillRect(0, SCALE_Y(100), SCREEN_WIDTH, SCALE_Y(80), HALEHOUND_BLACK);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(10, SCALE_Y(120));
    tft.print("[!] Sending (RMT)...");
    tft.setCursor(10, SCALE_Y(140));
    tft.setTextColor(HALEHOUND_BRIGHT);
    tft.print(value);

    // Try RMT first
    bool success = sendSignalRMT(value, bitLength, protocol, 10);

    // Fallback to RCSwitch if RMT fails
    if (!success) {
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] RMT failed, using RCSwitch");
        #endif
        rcSwitch.enableTransmit(CC1101_GDO0);
        rcSwitch.setProtocol(protocol);
        rcSwitch.send(value, bitLength);
        rcSwitch.disableTransmit();
    }

    delay(500);

    tft.fillRect(0, SCALE_Y(100), SCREEN_WIDTH, SCALE_Y(80), HALEHOUND_BLACK);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(10, SCALE_Y(120));
    tft.print("[+] Done!");

    // Switch back to RX
    if (cc1101Lock(pdMS_TO_TICKS(200))) {
        cc1101PaSetRx();
        cc1101Unlock();
    }
    delay(100);
    #ifdef NMRF_HAT
    resumeRmtRx();  // Hat: restart RMT RX after TX done
    #endif
    rcSwitch.enableReceive(CC1101_GDO2);

    delay(500);
    updateDisplay();

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Signal sent: " + String(value));
    #endif
}

bool sendSignalRMT(unsigned long value, int bitLength, int protocol, int repetitions) {
    if (!rmtInitialized) {
        if (!initRMT()) {
            return false;
        }
    }

    int numSymbols = buildRMTSymbols(protocol, value, bitLength);
    if (numSymbols == 0) {
        return false;
    }

    #if CYD_DEBUG
    Serial.println("[RMT] Sending: proto=" + String(protocol) +
                  ", val=" + String(value) +
                  ", bits=" + String(bitLength) +
                  ", reps=" + String(repetitions));
    #endif

    for (int rep = 0; rep < repetitions; rep++) {
        rmtTransmit(rmtSymbols, numSymbols);
        yield();
    }

    return true;
}

// ═══════════════════════════════════════════════════════════════════════════
// PROFILE MANAGEMENT
// ═══════════════════════════════════════════════════════════════════════════

bool saveProfile(const char* name) {
    if (profileCount >= MAX_PROFILES) {
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] Profile storage full");
        #endif
        return false;
    }

    if (!signalCaptured) {
        #if CYD_DEBUG
        Serial.println("[SUBGHZ] No signal to save");
        #endif
        return false;
    }

    SignalProfile profile;
    profile.frequency = frequencyList[currentFreqIndex];
    profile.value = capturedValue;
    profile.bitLength = capturedBitLength;
    profile.protocol = capturedProtocol;
    strncpy(profile.name, name, 15);
    profile.name[15] = '\0';

    int addr = EEPROM_PROFILE_START + (profileCount * sizeof(SignalProfile));

    EEPROM.begin(EEPROM_SIZE);
    EEPROM.put(addr, profile);
    profileCount++;
    EEPROM.write(EEPROM_PROFILE_COUNT_ADDR, profileCount);
    EEPROM.commit();
    EEPROM.end();

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Profile saved: " + String(name));
    #endif

    return true;
}

bool loadProfile(int index) {
    if (index < 0 || index >= profileCount) {
        return false;
    }

    int addr = EEPROM_PROFILE_START + (index * sizeof(SignalProfile));

    SignalProfile profile;
    EEPROM.begin(EEPROM_SIZE);
    EEPROM.get(addr, profile);
    EEPROM.end();

    // Find matching frequency index
    for (int i = 0; i < frequencyCount; i++) {
        if (frequencyList[i] == profile.frequency) {
            currentFreqIndex = i;
            break;
        }
    }

    capturedValue = profile.value;
    capturedBitLength = profile.bitLength;
    capturedProtocol = profile.protocol;
    signalCaptured = true;

    // Tune to frequency
    cc1101PaSetIdle();
    ELECHOUSE_cc1101.setMHZ(profile.frequency / 1000000.0);
    cc1101PaSetRx();

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Profile loaded: " + String(profile.name));
    #endif

    return true;
}

bool deleteProfile(int index) {
    if (index < 0 || index >= profileCount) {
        return false;
    }

    // Shift profiles down
    EEPROM.begin(EEPROM_SIZE);
    for (int i = index; i < profileCount - 1; i++) {
        SignalProfile profile;
        int srcAddr = EEPROM_PROFILE_START + ((i + 1) * sizeof(SignalProfile));
        int dstAddr = EEPROM_PROFILE_START + (i * sizeof(SignalProfile));
        EEPROM.get(srcAddr, profile);
        EEPROM.put(dstAddr, profile);
    }
    profileCount--;
    EEPROM.write(EEPROM_PROFILE_COUNT_ADDR, profileCount);
    EEPROM.commit();
    EEPROM.end();

    #if CYD_DEBUG
    Serial.println("[SUBGHZ] Profile deleted at index " + String(index));
    #endif

    return true;
}

int getProfileCount() {
    return profileCount;
}

SignalProfile* getProfile(int index) {
    static SignalProfile profile;
    if (index < 0 || index >= profileCount) {
        return nullptr;
    }

    int addr = EEPROM_PROFILE_START + (index * sizeof(SignalProfile));
    EEPROM.begin(EEPROM_SIZE);
    EEPROM.get(addr, profile);
    EEPROM.end();

    return &profile;
}

}  // namespace ReplayAttack
