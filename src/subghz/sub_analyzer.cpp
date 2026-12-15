// ===========================================================================
// HailCat SubAnalyzer - split out of subghz_attacks.cpp (Stage 4).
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
// SUBGHZ SPECTRUM ANALYZER IMPLEMENTATION
// ═══════════════════════════════════════════════════════════════════════════

namespace SubAnalyzer {

// ═══════════════════════════════════════════════════════════════════════════
// ICON BAR — MATCHES HALEHOUND STANDARD
// ═══════════════════════════════════════════════════════════════════════════

#define SA_ICON_SIZE 16
#define SA_ICON_NUM 4
static int saIconX[SA_ICON_NUM] = {SCALE_X(130), SCALE_X(170), SCALE_X(210), 10};
static const unsigned char* saIcons[SA_ICON_NUM] = {
    bitmap_icon_power,             // 0: Start/Stop
    bitmap_icon_undo,              // 1: Clear/Reset
    bitmap_icon_antenna,           // 2: (reserved)
    bitmap_icon_go_back            // 3: Back
};

// Draw icon bar
static void drawAnalyzerUI() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < SA_ICON_NUM; i++) {
        tft.drawBitmap(saIconX[i], ICON_BAR_Y, saIcons[i], SA_ICON_SIZE, SA_ICON_SIZE, HALEHOUND_MAGENTA);
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

// ═══════════════════════════════════════════════════════════════════════════
// FREQUENCY LIST — 33 SubGHz channels across CC1101 bands
// ═══════════════════════════════════════════════════════════════════════════

static const float frequencyListMHz[] = {
    // 300-348 MHz band (US garage/auto remotes)
    300.000, 302.000, 303.875, 304.250, 306.000, 310.000,
    313.000, 315.000, 318.000, 330.000, 345.000,
    // 387-464 MHz ISM band (most active SubGHz)
    390.000, 400.000, 418.000, 426.000, 430.000,
    433.075, 433.420, 433.920, 434.420, 434.775, 438.900,
    // 779-928 MHz (EU/US ISM, LoRa)
    779.000, 868.000, 868.350, 900.000, 903.000,
    906.000, 910.000, 915.000, 920.000, 925.000, 928.000
};
static const int frequencyCount = sizeof(frequencyListMHz) / sizeof(frequencyListMHz[0]);
#define SA_MAX_FREQ 64  // Max array size for frequency data

// ═══════════════════════════════════════════════════════════════════════════
// SDR-STYLE DISPLAY LAYOUT
// ═══════════════════════════════════════════════════════════════════════════
//
// ┌──────────────────────────────────────┐ y=0
// │ Status Bar                           │
// ├──────────────────────────────────────┤ y=20
// │ Icon Bar (Start/Stop, Clear, Back)   │
// ╞══════════════════════════════════════╡ y=37
// │                                      │
// │  SPECTRUM BARS (33 LED VU meters)    │
// │  (6px wide, heat palette per bar)    │
// │  Peak hold dots in hot pink          │
// │                                      │
// ├──── hot pink separator ──────────────┤ y=188
// │                                      │
// │  WAVEFORM LINE GRAPH                 │
// │  (current signal levels)             │
// │  Teal → Hot Pink gradient line       │
// │                                      │
// ├──────────────────────────────────────┤ y=268
// │ ─axis─  300      434      925  MHz   │
// ├──────────────────────────────────────┤ y=284
// │ Peak: 433.9MHz Lv:85  SCANNING       │
// │ Row: 42/150                          │
// └──────────────────────────────────────┘ y=319
//
// ═══════════════════════════════════════════════════════════════════════════

#define WF_X        2           // Left margin for drawing area
#define WF_Y        CONTENT_Y_START    // Waterfall top (below icon bar + 1px gap)
#define WF_WIDTH_MAX 316               // Max drawing width for arrays (320 - 4 for landscape)
#define WF_WIDTH    (tft.width() - 4)  // Runtime drawing width (screen - 4px margins)
#define WF_HEIGHT   SCALE_Y(150)       // Waterfall rows of history

#define SEP_Y       (WF_Y + WF_HEIGHT) // Hot pink separator line

#define LG_Y        (SEP_Y + 2)        // Line graph top
#define LG_HEIGHT   SCALE_Y(78)        // Line graph height

#define AXIS_Y      (LG_Y + LG_HEIGHT) // X axis line position
#define LABEL_Y     (AXIS_Y + 3)       // Frequency label text Y

#define STATUS_Y    (LABEL_Y + 13)     // Status text area

// ═══════════════════════════════════════════════════════════════════════════
// DATA ARRAYS
// ═══════════════════════════════════════════════════════════════════════════

static uint8_t rssiLevels[SA_MAX_FREQ];     // Raw RSSI per freq (0-125)
static uint8_t peakLevels[SA_MAX_FREQ];     // Smoothed for display (0-125)

// Spectrum bars (LED VU meter style — 33 bars, 6px wide, 1px gap)
#define BAR_WIDTH   6
#define BAR_GAP     1
#define BAR_STRIDE  (BAR_WIDTH + BAR_GAP)   // 7px per bar — 33*7-1 = 230px
#define SEG_HEIGHT  4
#define SEG_GAP     1
#define SEG_STRIDE  (SEG_HEIGHT + SEG_GAP)  // 5px per segment
#define SEG_COUNT   (WF_HEIGHT / SEG_STRIDE) // 30 segments

static uint8_t peakHoldSeg[SA_MAX_FREQ];        // Peak hold segment index per bar (falling dot)
static unsigned long peakHoldTime[SA_MAX_FREQ];  // Timestamp of last peak hit
static uint8_t prevBarSegs[SA_MAX_FREQ];         // Previous frame's lit segment count (flicker-free)

// Line graph (flicker-free erase/redraw)
static int16_t prevLineY[WF_WIDTH_MAX]; // Previous frame's Y positions (max size for any rotation)
static bool prevLineValid = false;       // False until first frame drawn

// Heat map palette (128 pre-computed 16-bit colors)
static uint16_t heatPalette[128];

// State
static bool initialized = false;
static volatile bool exitRequested = false;
static volatile bool scanning = true;
static unsigned long lastStatusDraw = 0;

// ═══════════════════════════════════════════════════════════════════════════
// DUAL-CORE ENGINE — Core 0 does CC1101 scanning, Core 1 draws
// 17-channel scan takes ~18.7ms — moved off Core 1 for responsive UI
// ═══════════════════════════════════════════════════════════════════════════

static TaskHandle_t saScanTaskHandle = NULL;
static volatile bool saScanTaskRunning = false;
static volatile bool saScanTaskDone = false;
static volatile bool saFrameReady = false;

// RSSI range for CC1101 — TIGHT range for SubGHz sensitivity
// Noise floor is ~-85dBm, strong close-range signal is ~-25dBm
// Wider range (-100 to -30) wastes 15dB below noise floor = dead display
static const int RSSI_FLOOR = -85;
static const int RSSI_CEIL = -25;

// ═══════════════════════════════════════════════════════════════════════════
// RSSI TO DISPLAY LEVEL (0-125)
// ═══════════════════════════════════════════════════════════════════════════

static uint8_t rssiToLevel(int rssi) {
    int clamped = constrain(rssi, RSSI_FLOOR, RSSI_CEIL);
    return (uint8_t)map(clamped, RSSI_FLOOR, RSSI_CEIL, 0, 125);
}

// ═══════════════════════════════════════════════════════════════════════════
// HEAT MAP PALETTE — HALEHOUND CYBERPUNK
// Black → Deep Purple → Electric Blue → Hot Pink → White
// Same color progression as PacketMonitor FFT waterfall
// ═══════════════════════════════════════════════════════════════════════════

static void initHeatPalette() {
    // Stage 1 (0-31): Black → Deep Purple (emerging from darkness)
    for (int i = 0; i < 32; i++) {
        byte r = (i * 15) / 31;     // 0 → 15
        byte g = 0;                  // Stay dark
        byte b = (i * 20) / 31;     // 0 → 20
        heatPalette[i] = (r << 11) | (g << 5) | b;
    }
    // Stage 2 (32-63): Deep Purple → Electric Blue (the glow begins)
    for (int i = 32; i < 64; i++) {
        int t = i - 32;
        byte r = 15 - (t * 15) / 31;    // 15 → 0 (fade red)
        byte g = (t * 31) / 31;          // 0 → 31 (cyan glow)
        byte b = 20 + (t * 11) / 31;    // 20 → 31 (max blue)
        heatPalette[i] = (r << 11) | (g << 5) | b;
    }
    // Stage 3 (64-95): Electric Blue → Hot Pink (MAXIMUM POP)
    for (int i = 64; i < 96; i++) {
        int t = i - 64;
        byte r = (t * 31) / 31;         // 0 → 31 (blast red)
        byte g = 31 - (t * 31) / 31;    // 31 → 0 (kill green)
        byte b = 31;                     // Stay max blue
        heatPalette[i] = (r << 11) | (g << 5) | b;
    }
    // Stage 4 (96-127): Hot Pink → White (blowout at peak intensity)
    for (int i = 96; i < 128; i++) {
        int t = i - 96;
        byte r = 31;                     // Max red
        byte g = (t * 63) / 31;         // 0 → 63 (add green for white)
        byte b = 31;                     // Max blue
        heatPalette[i] = (r << 11) | (g << 5) | b;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// DISPLAY BOOST — Noise gate + sqrt amplification for visual contrast
// Raw levels below 8 = noise floor → crushed to black
// Signals above 8 get sqrt boost: level 18→42, 50→82, 80→108
// ═══════════════════════════════════════════════════════════════════════════

#define NOISE_GATE 15       // Raw levels below this = hard cutoff
#define DISPLAY_THRESH 40   // Boosted levels below this = still black (kills noise floor color)

// Pre-computed cube root lookup table — replaces powf() per pixel
static uint8_t displayLUT[126];  // displayLevel(0..125)
static bool displayLUTReady = false;

static void initDisplayLUT() {
    displayLUT[0] = 0;
    for (int i = 1; i <= 125; i++) {
        if (i < NOISE_GATE) { displayLUT[i] = 0; continue; }
        float normalized = (float)(i - NOISE_GATE) / (float)(125 - NOISE_GATE);
        uint8_t boosted = (uint8_t)(powf(normalized, 0.33f) * 125.0f);
        displayLUT[i] = (boosted < DISPLAY_THRESH) ? 0 : boosted;
    }
    displayLUTReady = true;
}

static uint8_t displayLevel(uint8_t raw) {
    if (raw > 125) raw = 125;
    return displayLUT[raw];
}

// ═══════════════════════════════════════════════════════════════════════════
// INTERPOLATION — Smooth 17 discrete frequencies to WF_WIDTH pixels
// ═══════════════════════════════════════════════════════════════════════════

static uint8_t interpolateLevel(int pixelX) {
    float freqPos = (float)pixelX * (frequencyCount - 1) / (float)(WF_WIDTH - 1);
    int idx = (int)freqPos;
    float frac = freqPos - idx;
    uint8_t raw;
    if (idx >= frequencyCount - 1) {
        raw = peakLevels[frequencyCount - 1];
    } else {
        raw = (uint8_t)((1.0f - frac) * peakLevels[idx] + frac * peakLevels[idx + 1]);
    }
    return displayLevel(raw);  // Noise gate + sqrt boost
}

// ═══════════════════════════════════════════════════════════════════════════
// SPECTRUM BARS — LED VU meter style (17 bars, 30 segments each)
// Each bar = one frequency. Segments light bottom-to-top with heat palette.
// Peak hold dots in hot pink fall slowly after signal drops.
// Only changed segments are redrawn — zero flicker.
// ═══════════════════════════════════════════════════════════════════════════

static void drawSpectrumBars() {
    for (int ch = 0; ch < frequencyCount; ch++) {
        int barX = WF_X + ch * BAR_STRIDE;
        uint8_t level = displayLevel(peakLevels[ch]);

        // How many segments to light (0 to SEG_COUNT)
        int litSegs = ((int)level * SEG_COUNT) / 125;
        if (litSegs > SEG_COUNT) litSegs = SEG_COUNT;

        // ── Peak hold tracking ──────────────────────────────────────────
        if (litSegs > (int)peakHoldSeg[ch]) {
            peakHoldSeg[ch] = litSegs;
            peakHoldTime[ch] = millis();
        } else if (millis() - peakHoldTime[ch] > 400) {
            // Slow fall after 400ms hold
            if (peakHoldSeg[ch] > 0) peakHoldSeg[ch]--;
        }

        int prev = prevBarSegs[ch];

        // ── Draw only changed segments (incremental update) ─────────────
        if (litSegs > prev) {
            // New segments lighting up (draw from prev to litSegs)
            for (int s = prev; s < litSegs; s++) {
                int segY = WF_Y + WF_HEIGHT - (s + 1) * SEG_STRIDE;
                // Color based on segment POSITION — bottom=purple, top=white
                int palIdx = (s * 127) / (SEG_COUNT - 1);
                tft.fillRect(barX, segY, BAR_WIDTH, SEG_HEIGHT, heatPalette[palIdx]);
            }
        } else if (litSegs < prev) {
            // Segments turning off (erase from litSegs to prev)
            for (int s = litSegs; s < prev; s++) {
                int segY = WF_Y + WF_HEIGHT - (s + 1) * SEG_STRIDE;
                tft.fillRect(barX, segY, BAR_WIDTH, SEG_HEIGHT, TFT_BLACK);
            }
        }

        // ── Peak hold dot ───────────────────────────────────────────────
        // Erase old peak position if it moved
        int peakSeg = (int)peakHoldSeg[ch];
        // Always redraw peak dot area (may have been erased by bar change)
        if (peakSeg > litSegs && peakSeg > 0) {
            int peakY = WF_Y + WF_HEIGHT - (peakSeg) * SEG_STRIDE;
            // Erase segment above peak (in case peak fell)
            if (peakSeg + 1 <= SEG_COUNT) {
                int aboveY = WF_Y + WF_HEIGHT - (peakSeg + 1) * SEG_STRIDE;
                tft.fillRect(barX, aboveY, BAR_WIDTH, SEG_HEIGHT, TFT_BLACK);
            }
            tft.fillRect(barX, peakY, BAR_WIDTH, SEG_HEIGHT, HALEHOUND_HOTPINK);
        }

        prevBarSegs[ch] = litSegs;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// LINE GRAPH — Waveform display (teal→hot pink gradient, flicker-free)
//
// Uses erase-old/draw-new technique:
// 1. Draw over previous line segments in black (erase)
// 2. Compute new line Y positions from current signal levels
// 3. Draw new line segments with gradient color
// 4. Redraw axes (may have been partially erased)
//
// This avoids fillRect entirely — zero flicker on the line graph.
// ═══════════════════════════════════════════════════════════════════════════

static void drawLineGraph() {
    int16_t newLineY[WF_WIDTH_MAX];
    uint8_t newLevels[WF_WIDTH_MAX];  // Store display levels for color lookup

    // Phase 1: Erase previous line (draw over in black)
    if (prevLineValid) {
        for (int x = 1; x < WF_WIDTH; x++) {
            tft.drawLine(WF_X + x - 1, prevLineY[x - 1],
                         WF_X + x,     prevLineY[x], TFT_BLACK);
        }
    }

    // Phase 2: Compute new line Y positions + store levels
    for (int x = 0; x < WF_WIDTH; x++) {
        uint8_t level = interpolateLevel(x);
        newLevels[x] = level;
        int barH = ((int)level * (LG_HEIGHT - 1)) / 125;
        if (barH < 0) barH = 0;
        if (barH > LG_HEIGHT - 1) barH = LG_HEIGHT - 1;
        newLineY[x] = LG_Y + (LG_HEIGHT - 1) - barH;
    }

    // Phase 3: Draw new line — HEAT MAP PALETTE (matches waterfall colors)
    // No signal = dim gunmetal baseline, spikes light up purple→blue→pink→white
    for (int x = 1; x < WF_WIDTH; x++) {
        // Average the display levels of both endpoints for segment color
        int avgLevel = ((int)newLevels[x - 1] + (int)newLevels[x]) / 2;
        uint16_t color;
        if (avgLevel <= 0) {
            color = HALEHOUND_GUNMETAL;  // Dim baseline when no signal
        } else {
            int palIdx = (avgLevel * 127) / 125;
            if (palIdx > 127) palIdx = 127;
            color = heatPalette[palIdx];
        }
        tft.drawLine(WF_X + x - 1, newLineY[x - 1],
                     WF_X + x,     newLineY[x], color);
    }

    // Phase 4: Redraw axes (may have been partially erased by line)
    tft.drawFastHLine(WF_X, AXIS_Y, WF_WIDTH, HALEHOUND_MAGENTA);
    tft.drawFastVLine(WF_X - 1, LG_Y, LG_HEIGHT + 1, HALEHOUND_MAGENTA);

    // Save for next frame's erase
    memcpy(prevLineY, newLineY, sizeof(prevLineY));
    prevLineValid = true;
}

// ═══════════════════════════════════════════════════════════════════════════
// STATIC ELEMENTS — Drawn once on setup (axes, labels, separators)
// ═══════════════════════════════════════════════════════════════════════════

static void drawStaticElements() {
    // Hot pink separator between bars and line graph
    tft.drawFastHLine(0, SEP_Y, SCREEN_WIDTH, HALEHOUND_HOTPINK);

    // Line graph axes
    tft.drawFastHLine(WF_X, AXIS_Y, WF_WIDTH, HALEHOUND_MAGENTA);            // X axis
    tft.drawFastVLine(WF_X - 1, LG_Y, LG_HEIGHT + 1, HALEHOUND_MAGENTA);    // Y axis

    // Frequency labels below line graph X axis
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(WF_X, LABEL_Y);
    tft.print("300");
    tft.setCursor(WF_X + WF_WIDTH / 2 - 10, LABEL_Y);
    tft.print("434");
    tft.setCursor(WF_X + WF_WIDTH - 20, LABEL_Y);
    tft.print("925");

    // Key frequency markers under spectrum bars (gunmetal, subtle)
    tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
    // Bar 0 = 300MHz, Bar 16 = 433MHz, Bar 23 = 868MHz, Bar 30 = 915MHz
    tft.setCursor(WF_X, SEP_Y - 9);
    tft.print("300");
    tft.setCursor(WF_X + 16 * BAR_STRIDE, SEP_Y - 9);
    tft.print("433");
    tft.setCursor(WF_X + 23 * BAR_STRIDE - 2, SEP_Y - 9);
    tft.print("868");
    tft.setCursor(WF_X + 30 * BAR_STRIDE - 2, SEP_Y - 9);
    tft.print("915");
}

// ═══════════════════════════════════════════════════════════════════════════
// BATCH SCAN — All 33 frequencies in one pass (~20ms total, ~50 FPS)
// ═══════════════════════════════════════════════════════════════════════════

static void scanAllFrequencies() {
    for (int ch = 0; ch < frequencyCount && scanning && !exitRequested; ch++) {
        ELECHOUSE_cc1101.setMHZ(frequencyListMHz[ch]);
        cc1101PaSetRx();
        delayMicroseconds(250);  // 250us settle — CC1101 PLL locks in ~75us, extra margin for RSSI

        // Double RSSI read — OOK remotes pulse on/off, one read often catches "off"
        int rssi1 = ELECHOUSE_cc1101.getRssi();
        delayMicroseconds(50);
        int rssi2 = ELECHOUSE_cc1101.getRssi();
        int rssi = max(rssi1, rssi2);  // Take the stronger reading

        uint8_t level = rssiToLevel(rssi);
        rssiLevels[ch] = level;

        // Asymmetric smoothing — fast attack (75% new), slower decay (50% old)
        // Bars snap up instantly on signal, fade down smoothly
        if (level > peakLevels[ch]) {
            peakLevels[ch] = (peakLevels[ch] + 3 * level) / 4;  // Fast rise
        } else {
            peakLevels[ch] = (peakLevels[ch] + level) / 2;      // Smooth fall
        }
    }

}

// ═══════════════════════════════════════════════════════════════════════════
// CORE 0 SCAN TASK — Continuous CC1101 scanning, stores RSSI in shared arrays
// ═══════════════════════════════════════════════════════════════════════════

static void saScanTask(void* param) {
    #if CYD_DEBUG
    Serial.println("[ANALYZER] Core 0: Scan task started");
    #endif

    while (saScanTaskRunning) {
        // Wait for Core 1 to consume previous frame
        if (saFrameReady) {
            vTaskDelay(1);
            continue;
        }

        // Only scan when not paused
        if (scanning) {
            scanAllFrequencies();
            saFrameReady = true;  // Signal Core 1 to draw
        } else {
            vTaskDelay(pdMS_TO_TICKS(20));  // Idle when paused
        }
    }

    #if CYD_DEBUG
    Serial.println("[ANALYZER] Core 0: Scan task exiting");
    #endif
    saScanTaskHandle = NULL;
    saScanTaskDone = true;
    vTaskDelete(NULL);
}

static void startScanTask() {
    if (saScanTaskHandle) return;
    saScanTaskRunning = true;
    saScanTaskDone = false;
    saFrameReady = false;
    xTaskCreatePinnedToCore(saScanTask, "SubAnalyze", 4096, NULL, 1, &saScanTaskHandle, 0);
}

static void stopScanTask() {
    saScanTaskRunning = false;
    if (saScanTaskHandle) {
        // Wait for task to self-delete (sets saScanTaskDone before vTaskDelete(NULL))
        unsigned long t0 = millis();
        while (!saScanTaskDone && (millis() - t0 < 500)) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        saScanTaskHandle = NULL;
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// STATUS AREA — Peak frequency + scan state
// ═══════════════════════════════════════════════════════════════════════════

static void drawStatusArea() {
    tft.fillRect(0, STATUS_Y, SCREEN_WIDTH, 36, TFT_BLACK);

    // Find peak frequency
    int peakIdx = 0;
    uint8_t peakVal = 0;
    for (int i = 0; i < frequencyCount; i++) {
        if (rssiLevels[i] > peakVal) {
            peakVal = rssiLevels[i];
            peakIdx = i;
        }
    }

    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(5, STATUS_Y + 2);
    tft.printf("Peak: %.1f MHz  Lv:%d", frequencyListMHz[peakIdx], peakVal);

    tft.setCursor(5, STATUS_Y + 14);
    tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
    int activeCount = 0;
    for (int i = 0; i < frequencyCount; i++) {
        if (displayLevel(peakLevels[i]) > 0) activeCount++;
    }
    tft.printf("Active:%d/%d  %s", activeCount, frequencyCount,
        scanning ? "SCANNING" : "PAUSED");
}

// ═══════════════════════════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    if (initialized) return;

    #if CYD_DEBUG
    Serial.println("[ANALYZER] SubGHz SDR Display initializing...");
    #endif

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawAnalyzerUI();

    // Deselect other SPI devices
    pinMode(NRF24_CSN, OUTPUT);
    digitalWrite(NRF24_CSN, HIGH);
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    // Reset SPI bus for CC1101
    SPI.end();
    delay(5);

    // Safe check — ELECHOUSE has blocking MISO loops that freeze with no CC1101
    if (!cc1101SafeCheck()) {
        #if CYD_DEBUG
        Serial.println("[ANALYZER] CC1101 not detected (safe check)");
        #endif
        return;
    }

    // Configure CC1101
    ELECHOUSE_cc1101.setSpiPin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, CC1101_CS);
    ELECHOUSE_cc1101.setGDO(CC1101_GDO0, CC1101_GDO2);

    if (ELECHOUSE_cc1101.getCC1101()) {
        ELECHOUSE_cc1101.Init();
        ELECHOUSE_cc1101.setRxBW(812.5);  // Wide bandwidth for scanning
        cc1101PaSetRx();

        #if CYD_DEBUG
        Serial.println("[ANALYZER] CC1101 ready");
        #endif
    } else {
        #if CYD_DEBUG
        Serial.println("[ANALYZER] CC1101 not found!");
        #endif
        tft.setTextColor(TFT_RED);
        tft.setCursor(10, 100);
        tft.print("ERROR: CC1101 not found!");
        tft.setCursor(10, 115);
        tft.print("Check SPI wiring!");
        delay(2000);
    }

    // Initialize data arrays
    memset(rssiLevels, 0, sizeof(rssiLevels));
    memset(peakLevels, 0, sizeof(peakLevels));
    memset(peakHoldSeg, 0, sizeof(peakHoldSeg));
    memset(peakHoldTime, 0, sizeof(peakHoldTime));
    memset(prevBarSegs, 0, sizeof(prevBarSegs));
    memset(prevLineY, 0, sizeof(prevLineY));
    prevLineValid = false;
    lastStatusDraw = 0;

    // Build heat map palette + display boost LUT
    initHeatPalette();
    initDisplayLUT();

    // Reset state
    scanning = true;
    exitRequested = false;

    // Draw static UI elements
    drawStaticElements();

    initialized = true;

    // Start Core 0 scanning task
    startScanTask();

    #if CYD_DEBUG
    Serial.println("[ANALYZER] SDR display ready - 17 frequencies, dual-core");
    #endif
}

// ═══════════════════════════════════════════════════════════════════════════
// LOOP
// ═══════════════════════════════════════════════════════════════════════════

void loop() {
    if (!initialized) return;

    // Update touch
    touchButtonsUpdate();

    // Icon bar touch handling
    static unsigned long lastIconTap = 0;
    if (millis() - lastIconTap > 200) {
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
                for (int i = 0; i < SA_ICON_NUM; i++) {
                    if (tx >= saIconX[i] && tx < saIconX[i] + SA_ICON_SIZE) {
                        lastIconTap = millis();
                        switch (i) {
                            case 0:  // Start/Stop scanning
                                if (scanning) stopScan();
                                else startScan();
                                break;
                            case 1:  // Clear / reset display
                                memset(peakLevels, 0, sizeof(peakLevels));
                                memset(rssiLevels, 0, sizeof(rssiLevels));
                                memset(peakHoldSeg, 0, sizeof(peakHoldSeg));
                                memset(peakHoldTime, 0, sizeof(peakHoldTime));
                                memset(prevBarSegs, 0, sizeof(prevBarSegs));
                                prevLineValid = false;
                                tft.fillRect(WF_X, WF_Y, WF_WIDTH, WF_HEIGHT, TFT_BLACK);
                                tft.fillRect(0, LG_Y, SCREEN_WIDTH, LG_HEIGHT, TFT_BLACK);
                                drawStaticElements();
                                break;
                            case 2:  // Reserved
                                break;
                            case 3:  // Back / exit
                                exitRequested = true;
                                return;
                        }
                        break;
                    }
                }
            }
        }
    }

    // Hardware button handling
    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        exitRequested = true;
        return;
    }

    if (buttonPressed(BTN_SELECT)) {
        if (scanning) stopScan();
        else startScan();
        delay(200);
    }

    if (buttonPressed(BTN_DOWN)) {
        memset(peakLevels, 0, sizeof(peakLevels));
        memset(rssiLevels, 0, sizeof(rssiLevels));
        memset(peakHoldSeg, 0, sizeof(peakHoldSeg));
        memset(peakHoldTime, 0, sizeof(peakHoldTime));
        memset(prevBarSegs, 0, sizeof(prevBarSegs));
        prevLineValid = false;
        tft.fillRect(WF_X, WF_Y, WF_WIDTH, WF_HEIGHT, TFT_BLACK);
        tft.fillRect(0, LG_Y, SCREEN_WIDTH, LG_HEIGHT, TFT_BLACK);
        drawStaticElements();
        delay(200);
    }

    // Draw when Core 0 has a new scan frame ready
    if (saFrameReady && scanning) {
        drawSpectrumBars();      // ~3ms — incremental LED VU meter bars
        drawLineGraph();         // ~7ms — erase old + draw new waveform
        saFrameReady = false;    // Signal Core 0 to scan next frame
    }

    // Status area refresh every 200ms
    if (millis() - lastStatusDraw >= 200) {
        drawStatusArea();
        lastStatusDraw = millis();
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SCAN CONTROL
// ═══════════════════════════════════════════════════════════════════════════

void startScan() {
    scanning = true;
    cc1101PaSetRx();

    #if CYD_DEBUG
    Serial.println("[ANALYZER] Scanning started");
    #endif
}

void stopScan() {
    scanning = false;
    cc1101PaSetIdle();

    #if CYD_DEBUG
    Serial.println("[ANALYZER] Scanning stopped");
    #endif
}

bool isScanning() {
    return scanning;
}

bool isExitRequested() {
    return exitRequested;
}

void cleanup() {
    stopScanTask();
    scanning = false;
    cc1101PaSetIdle();
    spiDeselect();

    initialized = false;
    exitRequested = false;

    #if CYD_DEBUG
    Serial.println("[ANALYZER] Cleanup complete");
    #endif
}

}  // namespace SubAnalyzer
