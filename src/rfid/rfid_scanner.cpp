// ===========================================================================
// HailCat RFIDScanner - split out of rfid_attacks.cpp (Stage 4).
// Body is verbatim, including the namespace wrapper.
#include "rfid/rfid_common.h"
#include <SPI.h>
#include <TFT_eSPI.h>
#include <Adafruit_PN532.h>
#include <SD.h>
#include "spi_manager.h"
#include "shared.h"
#include "touch_buttons.h"
#include "icon.h"
#include "utils.h"
#include "nosifer_font.h"

// ===========================================================================

#if CYD_HAS_PN532

// File-local: used by RFIDScanner only (Stage 4, per-symbol rule)
static uint16_t getLastATQA() {
    uint16_t atqa = pn532_packetbuffer[9];
    atqa <<= 8;
    atqa |= pn532_packetbuffer[10];
    return atqa;
}

static void drawScanSweep(int frame) {
    int barY = SCREEN_HEIGHT - 6;
    int sweepX = (frame * 3) % (SCREEN_WIDTH + 40);
    // Clear old sweep
    tft.fillRect(0, barY, SCREEN_WIDTH, 4, TFT_BLACK);
    // Draw sweep with fading trail
    for (int i = 0; i < 40; i++) {
        int x = sweepX - i;
        if (x < 0 || x >= SCREEN_WIDTH) continue;
        float fade = 1.0f - (float)i / 40.0f;
        uint16_t col = rfidGradientColor(fade);
        tft.drawFastVLine(x, barY, 3, col);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// RFID SCANNER — Detect and identify cards
// ═══════════════════════════════════════════════════════════════════════════

namespace RFIDScanner {

static bool exitRequested = false;
static bool scannerReady = false;

// Last detected card info
static uint8_t lastUid[7] = {0};
static uint8_t lastUidLen = 0;
static uint8_t lastSak = 0;
static uint16_t lastAtqa = 0;
static uint32_t cardCount = 0;
static bool cardPresent = false;
static unsigned long lastScanTime = 0;
static int scanFrame = 0;

// Y positions for Scanner layout
#define SCAN_TITLE_Y      55
#define SCAN_SEP_Y        68
#define SCAN_FW_Y         74
#define SCAN_STATUS_Y     88
#define SCAN_DATA_Y       104
#define SCAN_DATA_SPACING 16
#define SCAN_BOTTOM_Y     (SCREEN_HEIGHT - 18)

void setup() {
    exitRequested = false;
    scannerReady = false;
    cardCount = 0;
    cardPresent = false;
    scanFrame = 0;
    memset(lastUid, 0, sizeof(lastUid));
    lastUidLen = 0;
    lastSak = 0;
    lastAtqa = 0;

    tft.fillScreen(TFT_BLACK);
    drawRFIDIconBar("RFID Scanner");

    // Nosifer glitch title
    drawRFIDTitle(SCAN_TITLE_Y, "CARD SCANNER");
    drawRFIDSeparator(SCAN_SEP_Y);

    tft.setTextSize(TEXT_SIZE_BODY);
    drawCenteredRFID(SCAN_FW_Y, "Initializing PN532...", HALEHOUND_MAGENTA);

    if (!pn532Init()) {
        clearContentArea();
        drawRFIDTitle(SCAN_TITLE_Y, "CARD SCANNER");
        drawRFIDSeparator(SCAN_SEP_Y);

        int y = SCAN_FW_Y;
        drawCenteredRFID(y, "PN532 NOT FOUND!", HALEHOUND_HOTPINK);
        y += 18;
        drawCenteredRFID(y, "Check wiring:", HALEHOUND_MAGENTA);
        y += 16;
        tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
        tft.setCursor(15, y); tft.print("SCK=18  MOSI=23  MISO=19");
        y += 14;
        tft.setCursor(15, y); tft.print("SS=17   VCC=3.3V  GND=GND");
        y += 14;
        tft.setCursor(15, y); tft.print("DIP: CH1=OFF  CH2=ON (SPI)");
        y += 22;
        drawCenteredRFID(y, "Tap BACK to exit", HALEHOUND_GUNMETAL);
        return;
    }

    scannerReady = true;

    // Redraw with FW info
    clearContentArea();
    drawRFIDTitle(SCAN_TITLE_Y, "CARD SCANNER");
    drawRFIDSeparator(SCAN_SEP_Y);

    tft.setTextSize(TEXT_SIZE_BODY);
    tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
    tft.setCursor(10, SCAN_FW_Y);
    tft.printf("PN532 FW: %d.%d", pn532_fw_major, pn532_fw_minor);

    drawCenteredRFID(SCAN_STATUS_Y, "Hold card to reader...", HALEHOUND_MAGENTA);

    // Draw field labels with gradient coloring
    int y = SCAN_DATA_Y;
    tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setCursor(10, y);                         tft.print("UID:");
    tft.setCursor(10, y + SCAN_DATA_SPACING);     tft.print("SAK:");
    tft.setCursor(10, y + SCAN_DATA_SPACING * 2); tft.print("ATQA:");
    tft.setCursor(10, y + SCAN_DATA_SPACING * 3); tft.print("Type:");
    tft.setCursor(10, y + SCAN_DATA_SPACING * 4); tft.print("Cards:");

    tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setCursor(10, SCAN_BOTTOM_Y);
    tft.print("Scanning...");
}

void loop() {
    if (!scannerReady || exitRequested) return;

    // Rate limit scans
    if (millis() - lastScanTime < 100) return;
    lastScanTime = millis();
    scanFrame++;

    // Animated sweep line while scanning
    if (!cardPresent) {
        drawScanSweep(scanFrame);
    }

    uint8_t uid[7] = {0};
    uint8_t uidLen = 0;
    bool success = false;

#if RFID_DEMO_MODE
    // Demo: simulate a card appearing after 2s, new card every 4s
    static unsigned long demoStart = 0;
    static uint8_t demoCardIdx = 0;
    if (demoStart == 0) demoStart = millis();

    unsigned long elapsed = millis() - demoStart;
    if (elapsed > 2000 && ((elapsed / 4000) != demoCardIdx || demoCardIdx == 0)) {
        demoCardIdx = elapsed / 4000;
        static const uint8_t demoUids[][4] = {
            {0xA1, 0xB2, 0xC3, 0xD4},
            {0xDE, 0xAD, 0xBE, 0xEF},
            {0x04, 0x7A, 0x9E, 0x22},
        };
        static const uint8_t demoSaks[] = {0x08, 0x18, 0x00};
        static const uint16_t demoAtqas[] = {0x0004, 0x0002, 0x0044};
        int idx = demoCardIdx % 3;
        memcpy(uid, demoUids[idx], 4);
        uidLen = 4;
        lastSak = demoSaks[idx];
        lastAtqa = demoAtqas[idx];
        success = true;
    }
#else
    success = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLen, 100);
#endif

    if (success) {
        bool isNew = (uidLen != lastUidLen || memcmp(uid, lastUid, uidLen) != 0);

        if (isNew) {
            cardCount++;
            memcpy(lastUid, uid, uidLen);
            lastUidLen = uidLen;

            #if !RFID_DEMO_MODE
            lastSak = getLastSAK();
            lastAtqa = getLastATQA();
            #endif

            // Flash effect on new card
            drawCardFlash();

            // Clear card data area (values column only)
            int y = SCAN_DATA_Y;
            tft.fillRect(52, y, SCREEN_WIDTH - 57, SCAN_DATA_SPACING * 5, TFT_BLACK);

            // Clear the sweep line area
            tft.fillRect(0, SCREEN_HEIGHT - 6, SCREEN_WIDTH, 6, TFT_BLACK);

            // UID — bright hotpink
            tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
            tft.setCursor(52, y);
            for (uint8_t i = 0; i < uidLen; i++) {
                tft.printf("%02X", uid[i]);
                if (i < uidLen - 1) tft.print(":");
            }

            // SAK
            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.setCursor(52, y + SCAN_DATA_SPACING);
            tft.printf("0x%02X          ", lastSak);

            // ATQA
            tft.setCursor(52, y + SCAN_DATA_SPACING * 2);
            tft.printf("0x%04X        ", lastAtqa);

            // Card type — bright white
            tft.setTextColor(HALEHOUND_BRIGHT, TFT_BLACK);
            tft.setCursor(52, y + SCAN_DATA_SPACING * 3);
            char typeBuf[24];
            snprintf(typeBuf, sizeof(typeBuf), "%-22s", getCardTypeName(lastSak));
            tft.print(typeBuf);

            // Card count with gradient color based on count
            float countRatio = (float)(cardCount % 10) / 10.0f;
            tft.setTextColor(rfidGradientColor(countRatio), TFT_BLACK);
            tft.setCursor(52, y + SCAN_DATA_SPACING * 4);
            tft.printf("%d    ", cardCount);

            // Update status line
            tft.fillRect(0, SCAN_BOTTOM_Y, SCREEN_WIDTH, 14, TFT_BLACK);
            tft.setTextColor(HALEHOUND_GREEN, TFT_BLACK);
            tft.setCursor(10, SCAN_BOTTOM_Y);
            tft.print("Card detected!");

            Serial.printf("[RFID] Card: UID=");
            for (uint8_t i = 0; i < uidLen; i++) Serial.printf("%02X", uid[i]);
            Serial.printf(" SAK=0x%02X ATQA=0x%04X %s\n", lastSak, lastAtqa, getCardTypeName(lastSak));
        }
        cardPresent = true;
    } else {
        if (cardPresent) {
            // Card was removed — resume sweep animation
            tft.fillRect(0, SCAN_BOTTOM_Y, SCREEN_WIDTH, 14, TFT_BLACK);
            tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
            tft.setCursor(10, SCAN_BOTTOM_Y);
            tft.print("Scanning...");
            cardPresent = false;
        }
    }
}

void cleanup() {
    pn532Cleanup();
    scannerReady = false;
    exitRequested = false;
}

bool isExitRequested() {
    return exitRequested;
}

} // namespace RFIDScanner

#endif // CYD_HAS_PN532
