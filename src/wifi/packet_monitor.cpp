// ===========================================================================
// HailCat PacketMonitor - split out of wifi_attacks.cpp (Stage 4).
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
// PACKET MONITOR IMPLEMENTATION
// ═══════════════════════════════════════════════════════════════════════════

namespace PacketMonitor {

// Configuration
#define MAX_CH 14
#define SNAP_LEN 2324
#define FFT_SAMPLES 256

// FFT Configuration
static const double samplingFrequency = 5000;
static double attenuation = 10;
static unsigned int sampling_period_us;

static double vReal[FFT_SAMPLES];
static double vImag[FFT_SAMPLES];

// ArduinoFFT v2.x object (initialized in setup)
static ArduinoFFT<double> FFT = ArduinoFFT<double>(vReal, vImag, FFT_SAMPLES, samplingFrequency);

// Color palette for FFT display
static byte palette_red[128], palette_green[128], palette_blue[128];

// State variables
static bool initialized = false;
static bool exitRequested = false;
static volatile int currentChannel = 1;
static volatile uint32_t packetCounter = 0;
static volatile uint32_t deauthCounter = 0;
static volatile int rssiSum = 0;
static unsigned int epoch = 0;

static Preferences preferences;

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE ENGINE — Core 0 does FFT sampling + compute, Core 1 draws
// Sampling busy-waits 51ms per frame — moved off Core 1 for responsive UI
// ═══════════════════════════════════════════════════════════════════════════

static TaskHandle_t pmFftTaskHandle = NULL;
static volatile bool pmFftTaskRunning = false;
static volatile bool pmFftTaskDone = false;

// Shared FFT results — Core 0 writes, Core 1 reads when fftFrameReady
#define PM_HALF_WIDTH (SCREEN_WIDTH / 2)   // Half screen width for mirrored FFT display
static volatile int* pmKValues = nullptr;
static volatile int pmMaxK = 0;
static volatile bool fftFrameReady = false;
static volatile uint32_t pmDisplayPktCount = 0;  // snapshot for Core 1 display

// Promiscuous mode callback
static void IRAM_ATTR wifiPromiscuousCB(void* buf, wifi_promiscuous_pkt_type_t type) {
    wifi_promiscuous_pkt_t* pkt = (wifi_promiscuous_pkt_t*)buf;
    wifi_pkt_rx_ctrl_t ctrl = (wifi_pkt_rx_ctrl_t)pkt->rx_ctrl;

    // Detect deauth frames
    if (type == WIFI_PKT_MGMT && (pkt->payload[0] == 0xA0 || pkt->payload[0] == 0xC0)) {
        deauthCounter++;
    }

    if (type == WIFI_PKT_MISC) return;
    if (ctrl.sig_len > SNAP_LEN) return;

    packetCounter++;
    rssiSum += ctrl.rssi;
}

// Initialize color palette - HALEHOUND CYBERPUNK (black → purple → blue → pink → white)
static void initPalette() {
    // Stage 1 (0-31): Black → Deep Purple (emerging from darkness)
    for (int i = 0; i < 32; i++) {
        palette_red[i] = (i * 15) / 31;    // 0 → 15
        palette_green[i] = 0;               // Stay dark
        palette_blue[i] = (i * 20) / 31;   // 0 → 20 (purple has more blue)
    }
    // Stage 2 (32-63): Deep Purple → Electric Blue (the glow begins)
    for (int i = 32; i < 64; i++) {
        int t = i - 32;
        palette_red[i] = 15 - (t * 15) / 31;   // 15 → 0 (fade red)
        palette_green[i] = (t * 31) / 31;       // 0 → 31 (cyan glow)
        palette_blue[i] = 20 + (t * 11) / 31;  // 20 → 31 (max blue)
    }
    // Stage 3 (64-95): Electric Blue → Hot Pink (MAXIMUM POP - complementary colors!)
    for (int i = 64; i < 96; i++) {
        int t = i - 64;
        palette_red[i] = (t * 31) / 31;        // 0 → 31 (blast red)
        palette_green[i] = 31 - (t * 31) / 31; // 31 → 0 (kill green)
        palette_blue[i] = 31;                   // Stay max blue
    }
    // Stage 4 (96-127): Hot Pink → White (blowout at peak intensity)
    for (int i = 96; i < 128; i++) {
        int t = i - 96;
        palette_red[i] = 31;                   // Max red
        palette_green[i] = (t * 63) / 31;      // 0 → 63 (add green for white)
        palette_blue[i] = 31;                   // Max blue
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// CORE 0 FFT TASK — Sampling + compute, stores k-values in shared buffer
// ═══════════════════════════════════════════════════════════════════════════

static void pmFftTask(void* param) {
    #if CYD_DEBUG
    Serial.println("[PKTMON] Core 0: FFT task started");
    #endif

    const unsigned int half_width = min((int)(FFT_SAMPLES >> 1), (int)(SCREEN_WIDTH / 2));
    const float scale = (float)half_width / (float)(FFT_SAMPLES >> 1);

    while (pmFftTaskRunning) {
        // Wait for Core 1 to consume previous frame
        if (fftFrameReady) {
            vTaskDelay(1);
            continue;
        }

        // ─── Sampling (51ms busy-wait) ───────────────────────────────────
        unsigned long microseconds = micros();
        for (int i = 0; i < FFT_SAMPLES; i++) {
            vReal[i] = packetCounter * 300;
            vImag[i] = 1;
            while (micros() - microseconds < sampling_period_us) {
                // Busy wait on Core 0 — Core 1 stays free
            }
            microseconds += sampling_period_us;
        }

        // Snapshot packet count for display, then reset counters
        pmDisplayPktCount = packetCounter;
        packetCounter = 0;
        deauthCounter = 0;
        rssiSum = 0;

        // ─── FFT Compute ─────────────────────────────────────────────────
        // Remove DC offset
        double mean = 0;
        for (uint16_t i = 0; i < FFT_SAMPLES; i++) {
            mean += vReal[i];
        }
        mean /= FFT_SAMPLES;
        for (uint16_t i = 0; i < FFT_SAMPLES; i++) {
            vReal[i] -= mean;
        }

        // FFT transform
        FFT.windowing(FFTWindow::Hamming, FFTDirection::Forward);
        FFT.compute(FFTDirection::Forward);
        FFT.complexToMagnitude();

        // ─── Convert to k-values and store in shared buffer ──────────────
        int maxK = 0;
        for (int j = 0; j < (int)half_width; j++) {
            int fft_idx = (int)(j / scale);
            if (fft_idx >= (FFT_SAMPLES >> 1)) fft_idx = (FFT_SAMPLES >> 1) - 1;

            int k = vReal[fft_idx] / attenuation;
            if (k > maxK) maxK = k;
            if (k > 127) k = 127;
            if (k < 0) k = 0;
            pmKValues[j] = k;
        }

        // Auto-scale attenuation
        double tempAttenuation = maxK / 127.0;
        if (tempAttenuation > attenuation) {
            attenuation = tempAttenuation;
        }

        pmMaxK = maxK;
        fftFrameReady = true;  // Signal Core 1 to draw
    }

    #if CYD_DEBUG
    Serial.println("[PKTMON] Core 0: FFT task exiting");
    #endif
    pmFftTaskHandle = NULL;
    pmFftTaskDone = true;
    vTaskDelete(NULL);
}

static void startFftTask() {
    if (pmFftTaskHandle) return;
    pmFftTaskRunning = true;
    pmFftTaskDone = false;
    fftFrameReady = false;
    xTaskCreatePinnedToCore(pmFftTask, "PktMonFFT", 8192, NULL, 1, &pmFftTaskHandle, 0);
}

static void stopFftTask() {
    pmFftTaskRunning = false;
    if (pmFftTaskHandle) {
        // Wait for task to self-delete (it sets pmFftTaskDone before vTaskDelete(NULL))
        unsigned long t0 = millis();
        while (!pmFftTaskDone && (millis() - t0 < 500)) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        // Task already deleted itself — just clear the handle
        pmFftTaskHandle = NULL;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// CORE 1 DRAWING — Reads k-values from shared buffer, draws waterfall + area graph
// ═══════════════════════════════════════════════════════════════════════════

static void drawFftFrame() {
    const unsigned int center_x = SCREEN_WIDTH / 2;
    const unsigned int half_width = min((int)(FFT_SAMPLES >> 1), (int)center_x);
    const unsigned int icon_bar_bottom = ICON_BAR_BOTTOM;
    const unsigned int area_graph_y = icon_bar_bottom + 2;
    const unsigned int area_graph_height = SCALE_H(50);
    const unsigned int waterfall_y = area_graph_y + area_graph_height + 3;

    // ─── WATERFALL — mirrored from center ────────────────────────────────
    for (int j = 0; j < (int)half_width; j++) {
        int k = pmKValues[j];
        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x + j, epoch + waterfall_y, color);
        tft.drawPixel(center_x - j - 1, epoch + waterfall_y, color);
    }

    // ─── AREA GRAPH — RIGHT SIDE ────────────────────────────────────────
    static int last_y[256] = {0};

    tft.fillRect(center_x, area_graph_y, center_x, area_graph_height, HALEHOUND_BLACK);
    for (int j = 0; j < (int)half_width; j++) {
        int k = pmKValues[j];
        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        int current_y = area_graph_height - map(k, 0, 127, 0, area_graph_height) + area_graph_y;
        unsigned int x = center_x + j;
        if (j > 0) {
            tft.fillTriangle(x - 1, area_graph_y + area_graph_height, x, area_graph_y + area_graph_height, x - 1, last_y[j - 1], color);
            tft.fillTriangle(x - 1, last_y[j - 1], x, area_graph_y + area_graph_height, x, current_y, color);
        }
        last_y[j] = current_y;
    }

    // ─── AREA GRAPH — LEFT SIDE (mirrored) ──────────────────────────────
    tft.fillRect(0, area_graph_y, center_x, area_graph_height, HALEHOUND_BLACK);
    for (int j = 0; j < (int)half_width; j++) {
        int k = pmKValues[j];
        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        int current_y = area_graph_height - map(k, 0, 127, 0, area_graph_height) + area_graph_y;
        unsigned int x = center_x - j - 1;
        if (j > 0 && x > 0) {
            tft.fillTriangle(x + 1, area_graph_y + area_graph_height, x, area_graph_y + area_graph_height, x + 1, last_y[j - 1], color);
            tft.fillTriangle(x + 1, last_y[j - 1], x, area_graph_y + area_graph_height, x, current_y, color);
        }
        last_y[j] = current_y;
    }

    // ─── STATUS INFO BAR ────────────────────────────────────────────────
    tft.fillRect(SCALE_X(30), ICON_BAR_Y, SCALE_W(130), 16, HALEHOUND_DARK);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setCursor(SCALE_X(35), ICON_BAR_Y + 4);
    tft.print("Ch:");
    tft.print(currentChannel);
    tft.setCursor(SCALE_X(80), ICON_BAR_Y + 4);
    tft.print("Pkt:");
    tft.print(pmDisplayPktCount);

    // Advance waterfall epoch
    const unsigned int waterfall_start = waterfall_y;
    const unsigned int waterfall_height = SCREEN_HEIGHT - waterfall_start;
    epoch++;
    if (epoch >= waterfall_height) {
        epoch = 0;
    }
}

// Legacy single-core function kept for reference but no longer called
// Perform FFT sampling and display - DYNAMIC LAYOUT FOR CYD PORTRAIT
static void doSamplingFFT() {
    unsigned long microseconds = micros();

    for (int i = 0; i < FFT_SAMPLES; i++) {
        vReal[i] = packetCounter * 300;
        vImag[i] = 1;
        while (micros() - microseconds < sampling_period_us) {
            // Busy wait
        }
        microseconds += sampling_period_us;
    }

    // Remove DC offset
    double mean = 0;
    for (uint16_t i = 0; i < FFT_SAMPLES; i++) {
        mean += vReal[i];
    }
    mean /= FFT_SAMPLES;
    for (uint16_t i = 0; i < FFT_SAMPLES; i++) {
        vReal[i] -= mean;
    }

    // Perform FFT (ArduinoFFT v2.x API)
    FFT.windowing(FFTWindow::Hamming, FFTDirection::Forward);
    FFT.compute(FFTDirection::Forward);
    FFT.complexToMagnitude();

    // ═══════════════════════════════════════════════════════════════════════
    // DYNAMIC LAYOUT - Scales to any CYD screen size (2.8" or 3.5")
    // ═══════════════════════════════════════════════════════════════════════

    const unsigned int center_x = SCREEN_WIDTH / 2;
    const unsigned int half_width = min((int)(FFT_SAMPLES >> 1), (int)center_x);  // Clamp to screen edge
    const unsigned int icon_bar_bottom = ICON_BAR_BOTTOM;
    const unsigned int area_graph_y = icon_bar_bottom + 2;
    const unsigned int area_graph_height = SCALE_H(50);
    const unsigned int waterfall_y = area_graph_y + area_graph_height + 3;

    int max_k = 0;

    // Scale factor if FFT samples > available width
    float scale = (float)half_width / (float)(FFT_SAMPLES >> 1);

    // ═══════════════════════════════════════════════════════════════════════
    // WATERFALL - Draw at waterfall_y + epoch, mirrored from center
    // ═══════════════════════════════════════════════════════════════════════

    // Right side waterfall
    for (int j = 0; j < half_width; j++) {
        int fft_idx = (int)(j / scale);
        if (fft_idx >= (FFT_SAMPLES >> 1)) fft_idx = (FFT_SAMPLES >> 1) - 1;

        int k = vReal[fft_idx] / attenuation;
        if (k > max_k) max_k = k;
        if (k > 127) k = 127;
        if (k < 0) k = 0;

        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x + j, epoch + waterfall_y, color);
    }

    // Left side waterfall (mirrored)
    for (int j = 0; j < half_width; j++) {
        int fft_idx = (int)(j / scale);
        if (fft_idx >= (FFT_SAMPLES >> 1)) fft_idx = (FFT_SAMPLES >> 1) - 1;

        int k = vReal[fft_idx] / attenuation;
        if (k > 127) k = 127;
        if (k < 0) k = 0;

        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        tft.drawPixel(center_x - j - 1, epoch + waterfall_y, color);
    }

    // ═══════════════════════════════════════════════════════════════════════
    // AREA GRAPH - RIGHT SIDE
    // ═══════════════════════════════════════════════════════════════════════

    static int last_y[256] = {0};  // Max FFT_SAMPLES >> 1

    // Clear right side area graph region
    tft.fillRect(center_x, area_graph_y, half_width, area_graph_height, HALEHOUND_BLACK);

    for (int j = 0; j < half_width; j++) {
        int fft_idx = (int)(j / scale);
        if (fft_idx >= (FFT_SAMPLES >> 1)) fft_idx = (FFT_SAMPLES >> 1) - 1;

        int k = vReal[fft_idx] / attenuation;
        if (k > 127) k = 127;
        if (k < 0) k = 0;

        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        int current_y = area_graph_height - map(k, 0, 127, 0, area_graph_height) + area_graph_y;
        unsigned int x = center_x + j;

        if (j > 0) {
            tft.fillTriangle(x - 1, area_graph_y + area_graph_height, x, area_graph_y + area_graph_height, x - 1, last_y[j - 1], color);
            tft.fillTriangle(x - 1, last_y[j - 1], x, area_graph_y + area_graph_height, x, current_y, color);
        }
        last_y[j] = current_y;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // AREA GRAPH - LEFT SIDE (mirrored)
    // ═══════════════════════════════════════════════════════════════════════

    // Clear left side area graph region
    tft.fillRect(0, area_graph_y, half_width, area_graph_height, HALEHOUND_BLACK);

    for (int j = 0; j < half_width; j++) {
        int fft_idx = (int)(j / scale);
        if (fft_idx >= (FFT_SAMPLES >> 1)) fft_idx = (FFT_SAMPLES >> 1) - 1;

        int k = vReal[fft_idx] / attenuation;
        if (k > 127) k = 127;
        if (k < 0) k = 0;

        unsigned int color = palette_red[k] << 11 | palette_green[k] << 5 | palette_blue[k];
        int current_y = area_graph_height - map(k, 0, 127, 0, area_graph_height) + area_graph_y;
        unsigned int x = center_x - j - 1;

        if (j > 0 && x > 0) {
            tft.fillTriangle(x + 1, area_graph_y + area_graph_height, x, area_graph_y + area_graph_height, x + 1, last_y[j - 1], color);
            tft.fillTriangle(x + 1, last_y[j - 1], x, area_graph_y + area_graph_height, x, current_y, color);
        }
        last_y[j] = current_y;
    }

    // Auto-scale attenuation
    double tempAttenuation = max_k / 127.0;
    if (tempAttenuation > attenuation) {
        attenuation = tempAttenuation;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // STATUS INFO BAR - Shows CH and Packet count (x=30-160, doesn't touch icons)
    // ═══════════════════════════════════════════════════════════════════════

    tft.fillRect(SCALE_X(30), ICON_BAR_Y, SCALE_W(130), 16, HALEHOUND_DARK);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);

    tft.setCursor(SCALE_X(35), ICON_BAR_Y + 4);
    tft.print("Ch:");
    tft.print(currentChannel);

    tft.setCursor(SCALE_X(80), ICON_BAR_Y + 4);
    tft.print("Pkt:");
    tft.print(packetCounter);

    delay(10);
}

// Draw UI elements - HALEHOUND EDITION with skull watermark
static void drawUI() {
#define PM_ICON_SIZE 16
#define PM_ICON_NUM 3
    static int iconX[PM_ICON_NUM] = {SCALE_X(170), SCALE_X(210), 10};
    static int iconY = ICON_BAR_Y;

    // Icon area background - full width DARK
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_DARK);

    // Draw bitmap icons
    tft.drawBitmap(iconX[0], iconY, bitmap_icon_sort_up_plus, PM_ICON_SIZE, PM_ICON_SIZE, HALEHOUND_MAGENTA);   // CH+
    tft.drawBitmap(iconX[1], iconY, bitmap_icon_sort_down_minus, PM_ICON_SIZE, PM_ICON_SIZE, HALEHOUND_MAGENTA); // CH-
    tft.drawBitmap(iconX[2], iconY, bitmap_icon_go_back, PM_ICON_SIZE, PM_ICON_SIZE, HALEHOUND_MAGENTA);        // Back

    // Separator lines
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
    const unsigned int pm_sep_y = ICON_BAR_BOTTOM + 2 + SCALE_H(50) + 2;
    tft.drawLine(0, pm_sep_y, SCREEN_WIDTH, pm_sep_y, HALEHOUND_MAGENTA);

    // ═══════════════════════════════════════════════════════════════════════
    // SKULL WATERMARK - Draw behind waterfall area
    // Skull is 211x280, center it horizontally, position below separator
    // ═══════════════════════════════════════════════════════════════════════
    // Skull splatter watermark - full screen
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x0041);  // Dark cyan watermark
}

// Glitch title splash - shown on entry, FFT overwrites it during operation
static void drawHeader() {
    drawGlitchText(SCALE_Y(55), "PKT MONITOR", &Nosifer_Regular10pt7b);
}

void setup() {
    #if CYD_DEBUG
    Serial.println("[PKTMON] Initializing Packet Monitor...");
    #endif

    // Always redraw screen on entry
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawUI();
    drawHeader();
    epoch = 0;
    exitRequested = false;

    // Skip hardware init if already done
    if (initialized) return;

    // Heap-allocate FFT k-value buffer (saves DRAM .bss for 3.5" CYD)
    if (!pmKValues) {
        pmKValues = (volatile int*)calloc(PM_HALF_WIDTH, sizeof(int));
    }

    // Initialize FFT parameters
    sampling_period_us = round(1000000 * (1.0 / samplingFrequency));
    initPalette();

    // Load saved channel
    preferences.begin("halehound_pm", false);
    currentChannel = preferences.getUInt("channel", 1);
    preferences.end();

    // Full teardown first — handles ANY prior WiFi state (promiscuous, APSTA, STA, etc.)
    wifiCleanup();

    // Initialize WiFi in promiscuous mode with error checking + retry
    nvs_flash_init();
    esp_err_t err;
    for (int attempt = 0; attempt < 3; attempt++) {
        wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
        err = esp_wifi_init(&cfg);
        if (err != ESP_OK) {
            #if CYD_DEBUG
            Serial.printf("[PKTMON] esp_wifi_init failed (0x%x), retry %d\n", err, attempt);
            #endif
            esp_wifi_deinit();
            delay(100);
            continue;
        }

        esp_wifi_set_storage(WIFI_STORAGE_RAM);
        err = esp_wifi_set_mode(WIFI_MODE_NULL);
        if (err != ESP_OK) {
            #if CYD_DEBUG
            Serial.printf("[PKTMON] set_mode NULL failed (0x%x), retry %d\n", err, attempt);
            #endif
            esp_wifi_deinit();
            delay(100);
            continue;
        }

        err = esp_wifi_start();
        if (err != ESP_OK) {
            #if CYD_DEBUG
            Serial.printf("[PKTMON] esp_wifi_start failed (0x%x), retry %d\n", err, attempt);
            #endif
            esp_wifi_stop();
            esp_wifi_deinit();
            delay(100);
            continue;
        }

        break;  // Success
    }

    if (err != ESP_OK) {
        #if CYD_DEBUG
        Serial.println("[PKTMON] FATAL: WiFi init failed after 3 attempts");
        #endif
        return;
    }

    delay(50);

    // Set initial channel and enable promiscuous capture
    esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous_rx_cb(&wifiPromiscuousCB);
    esp_wifi_set_promiscuous(true);

    initialized = true;

    // Start Core 0 FFT task
    startFftTask();

    #if CYD_DEBUG
    Serial.println("[PKTMON] Ready on channel " + String(currentChannel) + " — Core 0 FFT active");
    #endif
}

void loop() {
    if (!initialized) return;

    // Update touch buttons
    touchButtonsUpdate();

    // Check back button tap
    if (isBackButtonTapped()) {
        exitRequested = true;
        return;
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ICON BAR TOUCH HANDLING - Matches original ESP32-DIV icon positions
    // Icons at: CH+ x=170, CH- x=210, Back x=10 (all 16px wide)
    // ═══════════════════════════════════════════════════════════════════════
    static unsigned long lastChannelChange = 0;
    if (millis() - lastChannelChange > 200) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            // Icon bar area
            if (ty >= ICON_BAR_Y && ty <= ICON_BAR_BOTTOM) {
                // Back icon at x=10
                if (tx > 10 && tx < 10 + PM_ICON_SIZE) {
                    exitRequested = true;
                    consumeTouch();
                    lastChannelChange = millis();
                    return;
                }
                // CH+ icon
                else if (tx > SCALE_X(170) && tx < SCALE_X(170) + PM_ICON_SIZE) {
                    int newChannel = currentChannel + 1;
                    if (newChannel > MAX_CH) newChannel = 1;
                    setChannel(newChannel);
                    consumeTouch();
                    lastChannelChange = millis();
                }
                // CH- icon
                else if (tx > SCALE_X(210) && tx < SCALE_X(210) + PM_ICON_SIZE) {
                    int newChannel = currentChannel - 1;
                    if (newChannel < 1) newChannel = MAX_CH;
                    setChannel(newChannel);
                    consumeTouch();
                    lastChannelChange = millis();
                }
            }
        }
    }

    // Also handle hardware buttons if available
    if (buttonPressed(BTN_LEFT)) {
        int newChannel = currentChannel - 1;
        if (newChannel < 1) newChannel = MAX_CH;
        setChannel(newChannel);
    }

    if (buttonPressed(BTN_RIGHT)) {
        int newChannel = currentChannel + 1;
        if (newChannel > MAX_CH) newChannel = 1;
        setChannel(newChannel);
    }

    // Run UI updates (icon animation, status bar)
    drawStatusBar();

    // ═══════════════════════════════════════════════════════════════════════
    // DUAL-CORE DISPLAY — Core 0 computes FFT, Core 1 draws from buffer
    // No more 51ms blocking — touch stays responsive at all times
    // ═══════════════════════════════════════════════════════════════════════
    if (fftFrameReady) {
        drawFftFrame();         // Draws waterfall + area graph + status from pmKValues[]
        fftFrameReady = false;  // Signal Core 0 to compute next frame
    }
}

void setChannel(int channel) {
    currentChannel = channel;
    if (currentChannel > MAX_CH || currentChannel < 1) {
        currentChannel = 1;
    }

    // Save to preferences
    preferences.begin("halehound_pm", false);
    preferences.putUInt("channel", currentChannel);
    preferences.end();

    // Apply channel change
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_channel(currentChannel, WIFI_SECOND_CHAN_NONE);
    esp_wifi_set_promiscuous_rx_cb(&wifiPromiscuousCB);
    esp_wifi_set_promiscuous(true);

    #if CYD_DEBUG
    Serial.println("[PKTMON] Channel: " + String(currentChannel));
    #endif
}

int getChannel() {
    return currentChannel;
}

uint32_t getPacketCount() {
    return packetCounter;
}

uint32_t getDeauthCount() {
    return deauthCounter;
}

void resetCounters() {
    packetCounter = 0;
    deauthCounter = 0;
    rssiSum = 0;
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    // Stop Core 0 FFT task first
    stopFftTask();

    // ESP-IDF level teardown — stop radio but do NOT deinit the WiFi driver.
    // Deinit desyncs Arduino's lowLevelInitDone flag, breaking WiFi.mode() for
    // any module that runs after PM. Driver stays initialized but stopped —
    // Arduino WiFi.mode(WIFI_STA) can restart it cleanly, and raw ESP-IDF
    // modules handle their own deinit+init in retry loops.
    esp_wifi_set_promiscuous(false);
    esp_wifi_set_promiscuous_rx_cb(NULL);
    esp_wifi_stop();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    delay(50);
    initialized = false;
    exitRequested = false;
    fftFrameReady = false;
    if (pmKValues) { free((void*)pmKValues); pmKValues = nullptr; }

    #if CYD_DEBUG
    Serial.println("[PKTMON] Cleanup complete — Core 0 FFT task terminated");
    #endif
}

}  // namespace PacketMonitor
