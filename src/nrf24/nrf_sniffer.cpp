// ===========================================================================
// HailCat NrfSniffer - split out of nrf24_attacks.cpp (Stage 4).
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
// NRF SNIFFER - Promiscuous 2.4GHz Packet Capture
// Travis Goodspeed technique: SETUP_AW=0x00 for 2-byte illegal address width
// Captures raw packets from wireless keyboards, mice, drones, IoT sensors
// ═══════════════════════════════════════════════════════════════════════════

namespace NrfSniffer {

// ── Captured packet structure ─────────────────────────────────────────────
struct SniffedPacket {
    uint8_t  addr[5];       // Extracted device address (first 3-5 bytes of payload)
    uint8_t  addrLen;       // Address length detected (3 or 5)
    uint8_t  raw[32];       // Full raw payload
    uint8_t  rawLen;        // Bytes captured
    uint8_t  channel;       // Channel captured on
    uint8_t  frameType;     // Detected frame type byte (raw[0] after addr)
    uint16_t hitCount;      // Times this address seen
    bool     rpd;           // Received Power Detector (signal present)
};

#define SN_MAX_PACKETS   16         // Ring buffer size (heap-allocated to save DRAM)
#define SN_DISPLAY_ROWS  5          // Visible rows on screen
#define SN_SKULL_Y       SCALE_Y(282)
#define SN_SKULL_NUM     8
#define SN_HOP_DWELL_US  256        // Microseconds per channel in hop mode

// ── State ─────────────────────────────────────────────────────────────────
static SniffedPacket* snPackets = nullptr;  // Heap-allocated in setup()
static volatile int  snPacketCount = 0;
static volatile uint32_t snTotalFrames = 0;
static volatile uint8_t  snCurrentCh = 0;
static volatile bool snScanning = false;
static bool snExitRequested = false;
static bool snUiDrawn = false;
static int  snScrollOffset = 0;
static int  snSelectedRow = -1;      // -1 = list view, >=0 = detail view
static bool snDetailView = false;
static bool snChannelLock = false;
static uint8_t snLockedChannel = 0;
static unsigned long snLastDisplayUpdate = 0;

// ── Dual-core task ────────────────────────────────────────────────────────
static TaskHandle_t snTaskHandle = NULL;
static volatile bool snTaskRunning = false;
static volatile bool snTaskDone = false;

// ── Find or create packet entry by address ────────────────────────────────
static int findOrCreatePacket(const uint8_t* addr, uint8_t addrLen) {
    // Search existing
    for (int i = 0; i < snPacketCount; i++) {
        if (snPackets[i].addrLen == addrLen &&
            memcmp(snPackets[i].addr, addr, addrLen) == 0) {
            return i;
        }
    }
    // Create new if room
    if (snPacketCount < SN_MAX_PACKETS) {
        int idx = snPacketCount;
        memset(&snPackets[idx], 0, sizeof(SniffedPacket));
        memcpy(snPackets[idx].addr, addr, addrLen);
        snPackets[idx].addrLen = addrLen;
        snPacketCount++;
        return idx;
    }
    // Ring buffer: overwrite oldest (index 0), shift down
    memmove(&snPackets[0], &snPackets[1], sizeof(SniffedPacket) * (SN_MAX_PACKETS - 1));
    int idx = SN_MAX_PACKETS - 1;
    memset(&snPackets[idx], 0, sizeof(SniffedPacket));
    memcpy(snPackets[idx].addr, addr, addrLen);
    snPackets[idx].addrLen = addrLen;
    return idx;
}

// ── Core 0 RX task ────────────────────────────────────────────────────────
static void snRxTask(void* param) {
    // Reinit SPI on Core 0
    SPI.end();
    delay(5);
    SPI.begin(18, 19, 23);
    SPI.setFrequency(8000000);

    // Configure NRF24 for promiscuous mode (raw SPI)
    pinMode(NRF_CE, OUTPUT);
    pinMode(NRF_CSN, OUTPUT);
    digitalWrite(NRF_CE, LOW);
    digitalWrite(NRF_CSN, HIGH);

    // Deselect other SPI devices
    #ifndef NMRF_HAT
    pinMode(CC1101_CS, OUTPUT);
    digitalWrite(CC1101_CS, HIGH);
    #endif
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    delay(10);

    // Power up
    snWriteReg(_NRF24_CONFIG, 0x02);  // PWR_UP
    delayMicroseconds(1500);

    // Promiscuous config
    snWriteReg(_NRF24_SETUP_AW, 0x00);    // 2-byte illegal address width
    snWriteReg(_NRF24_EN_AA, 0x00);        // No auto-ack
    snWriteReg(_NRF24_EN_RXADDR, 0x03);    // Pipes 0+1
    snWriteReg(_NRF24_RF_SETUP, 0x09);     // 2Mbps, -6dBm
    snWriteReg(0x11, 32);                   // RX_PW_P0 = 32
    snWriteReg(0x12, 32);                   // RX_PW_P1 = 32

    // Address patterns for preamble catch
    const uint8_t a0[] = {0xAA, 0x55};
    const uint8_t a1[] = {0x55, 0xAA};
    snWriteRegMulti(_NRF24_RX_ADDR_P0, a0, 2);
    snWriteRegMulti(_NRF24_RX_ADDR_P1, a1, 2);

    snFlushRx();
    snWriteReg(0x07, 0x70);  // Clear IRQ flags

    // RX mode, CRC disabled, power up
    snWriteReg(_NRF24_CONFIG, 0x03);
    delayMicroseconds(1500);
    digitalWrite(NRF_CE, HIGH);
    delayMicroseconds(130);

    #if CYD_DEBUG
    Serial.println("[SNIFFER] Core 0: Promiscuous RX active");
    #endif

    uint8_t rxBuf[32];
    uint8_t ch = 0;
    int yieldCounter = 0;

    while (snTaskRunning) {
        if (!snScanning) {
            vTaskDelay(20);
            continue;
        }

        // Channel hop (or stay locked)
        if (!snChannelLock) {
            ch++;
            if (ch > 125) ch = 0;
        } else {
            ch = snLockedChannel;
        }
        snWriteReg(_NRF24_RF_CH, ch);
        snCurrentCh = ch;
        delayMicroseconds(SN_HOP_DWELL_US);

        // Read all available packets from FIFO
        for (int reads = 0; reads < 3; reads++) {
            int n = snReadPayload(rxBuf, 32);
            if (n == 0) break;

            snTotalFrames++;

            // Noise filter
            if (isNoise(rxBuf, n)) continue;

            // Extract address: first 5 bytes of raw payload
            // In Goodspeed mode, the "address" of the actual transmitter
            // is the first 3-5 bytes after the preamble match
            uint8_t addr[5];
            memcpy(addr, rxBuf, 5);
            uint8_t addrLen = 5;

            // Detect frame type (byte after address area)
            uint8_t frameType = (n > 5) ? rxBuf[5] : 0x00;

            // Find or create entry
            int idx = findOrCreatePacket(addr, addrLen);
            snPackets[idx].channel = ch;
            snPackets[idx].frameType = frameType;
            snPackets[idx].hitCount++;
            snPackets[idx].rpd = (snReadReg(_NRF24_RPD) & 0x01);
            memcpy(snPackets[idx].raw, rxBuf, n);
            snPackets[idx].rawLen = n;
        }

        yieldCounter++;
        if (yieldCounter >= 200) {
            yieldCounter = 0;
            vTaskDelay(1);
        }
    }

    // Cleanup — MUST restore SETUP_AW before exit!
    // Promiscuous mode sets SETUP_AW=0x00 (illegal 2-byte).
    // NRF24 retains register state across ESP32 reset (no power cycle).
    // Boot firmware check reads SETUP_AW → 0x00 → "wrong firmware" warning.
    digitalWrite(NRF_CE, LOW);
    snWriteReg(_NRF24_SETUP_AW, 0x03);  // Restore 5-byte address width (DEFAULT)
    snWriteReg(_NRF24_CONFIG, 0x00);     // Power down
    nrf24ExitPromiscuous();              // Full RF24 library restore

    #if CYD_DEBUG
    Serial.println("[SNIFFER] Core 0: RX task exiting, SETUP_AW restored");
    #endif

    snTaskHandle = NULL;
    snTaskDone = true;
    vTaskDelete(NULL);
}

static void startSnTask() {
    if (snTaskHandle != NULL) return;
    snTaskRunning = true;
    snTaskDone = false;
    xTaskCreatePinnedToCore(snRxTask, "NrfSniff", 6144, NULL, 1, &snTaskHandle, 0);
}

static void stopSnTask() {
    if (snTaskHandle == NULL) return;
    snTaskRunning = false;
    unsigned long start = millis();
    while (!snTaskDone && millis() - start < 500) delay(10);
    snTaskHandle = NULL;
}

// ── Icon bar ──────────────────────────────────────────────────────────────
#define SN_ICON_NUM 4
static const int snIconX[SN_ICON_NUM] = {SCALE_X(90), SCALE_X(130), SCALE_X(170), 10};
static const unsigned char* const snIcons[SN_ICON_NUM] = {
    bitmap_icon_start,     // Start/Stop scan
    bitmap_icon_undo,      // Channel lock toggle
    bitmap_icon_RIGHT,     // Scroll down
    bitmap_icon_go_back    // Back
};
static int snSkullFrame = 0;

static void drawSnIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < SN_ICON_NUM; i++) {
        tft.drawBitmap(snIconX[i], ICON_BAR_Y, snIcons[i], 16, 16, HALEHOUND_MAGENTA);
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

// ── Detect frame type label ───────────────────────────────────────────────
static const char* getFrameLabel(uint8_t ft) {
    switch (ft) {
        case 0x00: return "WAKE";
        case 0xC1: return "KEY ";
        case 0xC2: return "MOUS";
        case 0x0A: return "MS  ";
        case 0x4F: return "PAIR";
        case 0x0F: return "HID ";
        default:   return "RAW ";
    }
}

// ── Skull row references (Jesse's custom 16x16 skulls from icon.h) ────────
static const unsigned char* const snSkulls[SN_SKULL_NUM] = {
    bitmap_icon_skull_wifi, bitmap_icon_skull_bluetooth, bitmap_icon_skull_jammer,
    bitmap_icon_skull_subghz, bitmap_icon_skull_ir, bitmap_icon_skull_tools,
    bitmap_icon_skull_setting, bitmap_icon_skull_about
};

// ── Header (title + status) ──────────────────────────────────────────────
static void drawSnHeader() {
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCALE_Y(50), TFT_BLACK);

    drawGlitchText(SCALE_Y(55), "NRF SNIFFER", &Nosifer_Regular10pt7b);

    if (snScanning) {
        drawGlitchStatus(SCALE_Y(72), "SCANNING", HALEHOUND_HOTPINK);
    } else {
        drawGlitchStatus(SCALE_Y(72), "STANDBY", HALEHOUND_GUNMETAL);
    }

    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(10, SCALE_Y(78));
    tft.printf("CH:%s  DEV:%d",
        snChannelLock ? String(snLockedChannel).c_str() : "ALL",
        (int)snPacketCount);

    tft.drawLine(0, SCALE_Y(88), SCREEN_WIDTH, SCALE_Y(88), HALEHOUND_HOTPINK);
}

// ── Draw skull row ───────────────────────────────────────────────────────
static void drawSnSkulls() {
    int skullStartX = 10;
    int skullSpacing = SCALE_X(28);

    for (int i = 0; i < SN_SKULL_NUM; i++) {
        int x = skullStartX + (i * skullSpacing);
        tft.fillRect(x, SN_SKULL_Y, 16, 16, TFT_BLACK);

        uint16_t color;
        if (snScanning) {
            int phase = (snSkullFrame + i) % 8;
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
            color = HALEHOUND_GUNMETAL;
        }
        tft.drawBitmap(x, SN_SKULL_Y, snSkulls[i], 16, 16, color);
    }

    int labelX = skullStartX + (SN_SKULL_NUM * skullSpacing) + 5;
    tft.fillRect(labelX, SN_SKULL_Y, 50, 16, TFT_BLACK);
    tft.setTextColor(snScanning ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(labelX, SN_SKULL_Y + 4);
    tft.print(snScanning ? "RX!" : "OFF");

    snSkullFrame++;
}

// ── Draw packet list ──────────────────────────────────────────────────────
static void drawPacketList() {
    int tableTop = SCALE_Y(92);
    int rowH = SCALE_Y(22);

    // Table header
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(10, tableTop);
    tft.print("ADDR              CH TYPE  #");
    tft.drawLine(10, tableTop + 10, SCREEN_WIDTH - 10, tableTop + 10, HALEHOUND_HOTPINK);

    int startY = tableTop + 14;

    // Packet rows
    for (int i = 0; i < SN_DISPLAY_ROWS; i++) {
        int pktIdx = snScrollOffset + i;
        int y = startY + (i * rowH);

        tft.fillRect(5, y, SCREEN_WIDTH - 10, rowH - 1, TFT_BLACK);

        if (pktIdx >= snPacketCount) continue;

        SniffedPacket& pkt = snPackets[pktIdx];

        // Highlight selected row
        if (i == snSelectedRow) {
            tft.fillRect(5, y, SCREEN_WIDTH - 10, rowH - 1, HALEHOUND_DARK);
        }

        // Address
        tft.setTextColor(HALEHOUND_BRIGHT, (i == snSelectedRow) ? HALEHOUND_DARK : TFT_BLACK);
        tft.setCursor(8, y + 3);
        for (int b = 0; b < pkt.addrLen; b++) {
            tft.printf("%02X", pkt.addr[b]);
            if (b < pkt.addrLen - 1) tft.print(":");
        }

        // Channel
        uint16_t bg = (i == snSelectedRow) ? HALEHOUND_DARK : TFT_BLACK;
        tft.setTextColor(HALEHOUND_CYAN, bg);
        tft.setCursor(SCALE_X(148), y + 3);
        tft.printf("%3d", pkt.channel);

        // Frame type
        tft.setTextColor(HALEHOUND_HOTPINK, bg);
        tft.setCursor(SCALE_X(172), y + 3);
        tft.print(getFrameLabel(pkt.frameType));

        // Hit count
        tft.setTextColor(HALEHOUND_MAGENTA, bg);
        tft.setCursor(SCALE_X(208), y + 3);
        tft.printf("%d", pkt.hitCount);

        // RPD indicator
        if (pkt.rpd) {
            tft.fillCircle(SCALE_X(232), y + 6, 2, HALEHOUND_HOTPINK);
        }
    }

    // Status bar below table
    int statusY = startY + (SN_DISPLAY_ROWS * rowH) + 2;
    tft.drawLine(5, statusY, SCREEN_WIDTH - 5, statusY, HALEHOUND_VIOLET);
    statusY += 4;
    tft.fillRect(0, statusY, SCREEN_WIDTH, 12, TFT_BLACK);
    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(10, statusY);
    tft.printf("DEV:%d  FRAMES:%lu  CH:%s",
        (int)snPacketCount, snTotalFrames,
        snChannelLock ? String(snLockedChannel).c_str() : "ALL");

    if (snScanning) {
        tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
        tft.setCursor(SCALE_X(195), statusY);
        tft.print("SCAN");
    }

    // Skull row
    drawSnSkulls();
}

// ── Draw detail view (hex dump + USE FOR MOUSEJACK) ───────────────────────
static void drawDetailView() {
    if (snSelectedRow < 0 || snScrollOffset + snSelectedRow >= snPacketCount) return;

    SniffedPacket& pkt = snPackets[snScrollOffset + snSelectedRow];

    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCREEN_HEIGHT - CONTENT_Y_START, TFT_BLACK);

    int y = CONTENT_Y_START + 4;

    // Title
    drawGlitchText(SCALE_Y(55), "PACKET DETAIL", &Nosifer_Regular10pt7b);
    y = SCALE_Y(64);

    // Rounded frame for address info
    int frameY = y;
    int frameH = SCALE_H(52);
    tft.drawRoundRect(10, frameY, CONTENT_INNER_W, frameH, 6, HALEHOUND_VIOLET);
    tft.drawRoundRect(11, frameY + 1, CONTENT_INNER_W - 2, frameH - 2, 5, HALEHOUND_GUNMETAL);

    y = frameY + 8;
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setTextSize(1);
    tft.setCursor(18, y);
    tft.print("ADDR: ");
    tft.setTextColor(HALEHOUND_BRIGHT, TFT_BLACK);
    for (int b = 0; b < pkt.addrLen; b++) {
        tft.printf("%02X", pkt.addr[b]);
        if (b < pkt.addrLen - 1) tft.print(":");
    }
    y += 14;

    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
    tft.setCursor(18, y);
    tft.printf("CH:%d  TYPE:%s  HITS:%d  RPD:%s",
        pkt.channel, getFrameLabel(pkt.frameType),
        pkt.hitCount, pkt.rpd ? "Y" : "N");
    y += 14;

    y = frameY + frameH + 6;
    tft.drawLine(10, y, SCREEN_WIDTH - 10, y, HALEHOUND_HOTPINK);
    y += 6;

    // Hex dump
    tft.setTextColor(HALEHOUND_CYAN, TFT_BLACK);
    tft.setCursor(10, y);
    tft.print("RAW HEX:");
    y += 12;

    for (int row = 0; row < 4 && row * 8 < pkt.rawLen; row++) {
        tft.setCursor(10, y);
        tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
        tft.printf("%02X: ", row * 8);
        for (int col = 0; col < 8; col++) {
            int idx = row * 8 + col;
            if (idx < pkt.rawLen) {
                tft.setTextColor(HALEHOUND_BRIGHT, TFT_BLACK);
                tft.printf("%02X ", pkt.raw[idx]);
            }
        }
        y += 11;
    }

    y += 6;
    tft.drawLine(10, y, SCREEN_WIDTH - 10, y, HALEHOUND_HOTPINK);
    y += 6;

    // USE FOR MOUSEJACK button
    int btnX = 20;
    int btnW = SCREEN_WIDTH - 40;
    int btnH = SCALE_H(24);
    tft.fillRoundRect(btnX, y, btnW, btnH, 5, HALEHOUND_DARK);
    tft.drawRoundRect(btnX, y, btnW, btnH, 5, HALEHOUND_HOTPINK);
    tft.setTextColor(HALEHOUND_HOTPINK, HALEHOUND_DARK);
    tft.setTextSize(1);
    int textW = 19 * 6;
    tft.setCursor(btnX + (btnW - textW) / 2, y + (btnH - 8) / 2);
    tft.print("USE FOR MOUSEJACK");

    // BACK button
    y += btnH + 6;
    tft.fillRoundRect(btnX, y, btnW, btnH, 5, HALEHOUND_DARK);
    tft.drawRoundRect(btnX, y, btnW, btnH, 5, HALEHOUND_GUNMETAL);
    tft.setTextColor(HALEHOUND_GUNMETAL, HALEHOUND_DARK);
    int backW = 4 * 6;
    tft.setCursor(btnX + (btnW - backW) / 2, y + (btnH - 8) / 2);
    tft.print("BACK");
}

// ── Setup ─────────────────────────────────────────────────────────────────
void setup() {
    snExitRequested = false;
    snScanning = false;
    snUiDrawn = false;
    snScrollOffset = 0;
    snSelectedRow = -1;
    snDetailView = false;
    snChannelLock = false;
    snLockedChannel = 0;
    snPacketCount = 0;
    snTotalFrames = 0;

    // Heap-allocate packet buffer to save DRAM (.bss)
    if (snPackets) { free(snPackets); snPackets = nullptr; }
    snPackets = (SniffedPacket*)calloc(SN_MAX_PACKETS, sizeof(SniffedPacket));
    if (!snPackets) {
        tft.fillScreen(TFT_BLACK);
        drawCenteredText(120, "HEAP ALLOC FAILED", HALEHOUND_HOTPINK, 2);
        return;
    }

    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawSnIconBar();

    // NRF24 init check
    if (!nrfInit()) {
        drawGlitchText(SCALE_Y(55), "NRF SNIFFER", &Nosifer_Regular10pt7b);
        drawCenteredText(100, "NRF24 NOT FOUND", HALEHOUND_HOTPINK, 2);
        drawCenteredText(130, "Check wiring:", HALEHOUND_MAGENTA, 1);
        drawCenteredText(145, ("CE=GPIO" + String(NRF24_CE) + " CSN=GPIO" + String(NRF24_CSN)).c_str(), HALEHOUND_MAGENTA, 1);
        return;
    }

    snScanning = true;
    snSkullFrame = 0;
    startSnTask();

    drawSnHeader();
    drawPacketList();

    snUiDrawn = true;

    #if CYD_DEBUG
    Serial.println("[SNIFFER] Setup complete, Core 0 task launched");
    #endif
}

// ── Loop ──────────────────────────────────────────────────────────────────
void loop() {
    if (!snUiDrawn) {
        touchButtonsUpdate();
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty) || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            snExitRequested = true;
        }
        return;
    }

    touchButtonsUpdate();

    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (snDetailView) {
            // Detail view touch handling
            SniffedPacket& pkt = snPackets[snScrollOffset + snSelectedRow];

            // "USE FOR MOUSEJACK" button region
            // Layout: title(64) + frame(52+6) + sep(12) + hexLabel(12) + 4 rows(44) + sep(12)
            int frameH = SCALE_H(52);
            int btnY1 = SCALE_Y(64) + frameH + 6 + 6 + 12 + (4 * 11) + 6 + 6;
            int btnH = SCALE_H(24);
            int btnX = 20;
            int btnW = SCREEN_WIDTH - 40;

            if (tx >= btnX && tx <= btnX + btnW && ty >= btnY1 && ty <= btnY1 + btnH) {
                // Copy address to MouseJack target
                memset(mouseJackerTarget, 0, 5);
                memcpy(mouseJackerTarget, pkt.addr, min((int)pkt.addrLen, 5));
                mouseJackerChannel = pkt.channel;
                mouseJackerDeviceType = pkt.frameType;
                waitForTouchRelease();
                delay(200);

                // Flash confirmation
                tft.fillRoundRect(btnX, btnY1, btnW, btnH, 5, HALEHOUND_HOTPINK);
                tft.setTextColor(TFT_BLACK, HALEHOUND_HOTPINK);
                tft.setTextSize(1);
                tft.setCursor(btnX + 30, btnY1 + (btnH - 8) / 2);
                tft.print("ADDRESS COPIED!");
                delay(800);

                // Return to list
                snDetailView = false;
                snSelectedRow = -1;
                tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCREEN_HEIGHT - CONTENT_Y_START, TFT_BLACK);
                return;
            }

            // BACK button
            int btnY2 = btnY1 + btnH + 8;
            if (tx >= btnX && tx <= btnX + btnW && ty >= btnY2 && ty <= btnY2 + btnH) {
                waitForTouchRelease();
                delay(200);
                snDetailView = false;
                snSelectedRow = -1;
                tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCREEN_HEIGHT - CONTENT_Y_START, TFT_BLACK);
                return;
            }
            return;
        }

        // Icon bar touch
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            // Back
            if (tx < 40) {
                snExitRequested = true;
                return;
            }
            // Start/Stop
            if (tx >= snIconX[0] - 10 && tx < snIconX[0] + 25) {
                waitForTouchRelease();
                delay(200);
                snScanning = !snScanning;
                if (snScanning) startSnTask(); else stopSnTask();
                drawSnHeader();
                return;
            }
            // Channel lock toggle
            if (tx >= snIconX[1] - 10 && tx < snIconX[1] + 25) {
                waitForTouchRelease();
                delay(200);
                snChannelLock = !snChannelLock;
                if (snChannelLock) snLockedChannel = snCurrentCh;
                drawSnHeader();
                return;
            }
            // Scroll down
            if (tx >= snIconX[2] - 10 && tx < snIconX[2] + 25) {
                waitForTouchRelease();
                delay(150);
                if (snScrollOffset + SN_DISPLAY_ROWS < snPacketCount) {
                    snScrollOffset++;
                }
                return;
            }
        }

        // Tap on packet row → detail view
        int listStartY = SCALE_Y(92) + 14;  // tableTop + header height
        int rowH = SCALE_Y(22);
        if (ty >= listStartY && ty < listStartY + (SN_DISPLAY_ROWS * rowH)) {
            int tappedRow = (ty - listStartY) / rowH;
            int pktIdx = snScrollOffset + tappedRow;
            if (pktIdx < snPacketCount) {
                waitForTouchRelease();
                delay(200);
                snSelectedRow = tappedRow;
                snDetailView = true;
                drawDetailView();
                return;
            }
        }
    }

    if (buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
        snExitRequested = true;
        return;
    }

    // Update display at 5 Hz
    if (!snDetailView && millis() - snLastDisplayUpdate >= 200) {
        drawPacketList();
        snLastDisplayUpdate = millis();
    }
}

bool isExitRequested() {
    return snExitRequested;
}

void cleanup() {
    snScanning = false;
    stopSnTask();
    if (snPackets) { free(snPackets); snPackets = nullptr; }
    snExitRequested = false;
    snUiDrawn = false;
    snPacketCount = 0;
    snTotalFrames = 0;
}

}  // namespace NrfSniffer
