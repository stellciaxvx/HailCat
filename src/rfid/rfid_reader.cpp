// ===========================================================================
// HailCat RFIDReader - split out of rfid_attacks.cpp (Stage 4).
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

// ═══════════════════════════════════════════════════════════════════════════
// RFID READER — Read all sectors and dump
// ═══════════════════════════════════════════════════════════════════════════

namespace RFIDReader {

static bool exitRequested = false;

// Reader state machine
enum ReaderState {
    READER_WAIT_CARD,
    READER_READING,
    READER_DISPLAY,
    READER_DONE
};

static ReaderState state = READER_WAIT_CARD;
static uint8_t cardUid[7] = {0};
static uint8_t cardUidLen = 0;
static uint8_t cardSak = 0;
static int totalSectors = 0;
static int currentSector = 0;
static int readOkCount = 0;
static int readFailCount = 0;

// Sector data storage: Classic 1K = 16 sectors x 4 blocks x 16 bytes = 1024 bytes
// Classic 4K would be bigger but we cap at 1K for RAM safety
#define MAX_SECTORS   16
#define BLOCKS_PER_SECTOR 4
#define BYTES_PER_BLOCK   16
static uint8_t sectorData[MAX_SECTORS][BLOCKS_PER_SECTOR][BYTES_PER_BLOCK];
static bool sectorReadOk[MAX_SECTORS];
static uint8_t sectorKeyUsed[MAX_SECTORS]; // which key index worked

// Display scroll state
static int displayOffset = 0;

static bool authenticateAndReadSector(int sector) {
    uint8_t keyBuf[6];
    // First block of sector
    int firstBlock = sector * BLOCKS_PER_SECTOR;

    // Try each default key
    for (uint8_t k = 0; k < NUM_DEFAULT_KEYS; k++) {
        memcpy(keyBuf, defaultKeys[k], 6);

        // Try Key A authentication
        if (nfc.mifareclassic_AuthenticateBlock(cardUid, cardUidLen, firstBlock, 0, keyBuf)) {
            // Key A worked — read all 4 blocks in this sector
            bool allOk = true;
            for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
                if (!nfc.mifareclassic_ReadDataBlock(firstBlock + b, sectorData[sector][b])) {
                    allOk = false;
                    memset(sectorData[sector][b], 0, BYTES_PER_BLOCK);
                }
            }
            sectorKeyUsed[sector] = k;
            return allOk;
        }

        // Try Key B authentication
        if (nfc.mifareclassic_AuthenticateBlock(cardUid, cardUidLen, firstBlock, 1, keyBuf)) {
            bool allOk = true;
            for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
                if (!nfc.mifareclassic_ReadDataBlock(firstBlock + b, sectorData[sector][b])) {
                    allOk = false;
                    memset(sectorData[sector][b], 0, BYTES_PER_BLOCK);
                }
            }
            sectorKeyUsed[sector] = k;
            return allOk;
        }
    }

    return false;
}

static void saveDumpToSD() {
    spiDeselect();
    delay(10);

    if (!spiSelectSD()) return;

    // Create /rfid/ directory if needed
    bool sdOk = SD.begin(SD_CS);
    if (!sdOk) {
        SPI.begin(18, 19, 23, SD_CS);
        sdOk = SD.begin(SD_CS, SPI, 4000000);
    }
    if (!sdOk) return;
    if (!SD.exists("/rfid")) {
        SD.mkdir("/rfid");
    }

    // Filename: DUMP_<UID>.txt
    char filename[40];
    snprintf(filename, sizeof(filename), "/rfid/DUMP_");
    int pos = strlen(filename);
    for (int i = 0; i < cardUidLen; i++) {
        pos += snprintf(filename + pos, sizeof(filename) - pos, "%02X", cardUid[i]);
    }
    snprintf(filename + pos, sizeof(filename) - pos, ".txt");

    File f = SD.open(filename, FILE_WRITE);
    if (!f) {
        Serial.printf("[RFID] Failed to open %s\n", filename);
        spiDeselect();
        return;
    }

    // Flipper-compatible format header
    f.println("Filetype: Flipper NFC device");
    f.println("Version: 4");
    f.println("Device type: MIFARE Classic");
    f.printf("UID: ");
    for (int i = 0; i < cardUidLen; i++) {
        if (i > 0) f.print(" ");
        f.printf("%02X", cardUid[i]);
    }
    f.println();
    f.printf("SAK: %02X\n", cardSak);
    f.println();

    // Dump all blocks
    for (int s = 0; s < totalSectors && s < MAX_SECTORS; s++) {
        for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
            int blockNum = s * BLOCKS_PER_SECTOR + b;
            f.printf("Block %d:", blockNum);
            for (int i = 0; i < BYTES_PER_BLOCK; i++) {
                f.printf(" %02X", sectorData[s][b][i]);
            }
            f.println();
        }
    }

    f.close();
    SD.end();
    spiDeselect();

    Serial.printf("[RFID] Dump saved to %s\n", filename);

    // Show save confirmation on screen
    tft.fillRect(10, SCREEN_HEIGHT - 18, SCREEN_WIDTH - 20, 12, TFT_BLACK);
    tft.setTextColor(HALEHOUND_GREEN, TFT_BLACK);
    tft.setCursor(10, SCREEN_HEIGHT - 18);
    tft.print("Saved to SD!");

    // Re-init PN532 after SD used the bus
    delay(50);
    pn532Init();
}

// Y positions for Reader layout
#define RDR_TITLE_Y      55
#define RDR_SEP_Y        68
#define RDR_INFO_Y       76
#define RDR_BAR_Y        106
#define RDR_BAR_H        12
#define RDR_STATUS_Y     124
#define RDR_DUMP_TITLE_Y 142
#define RDR_DUMP_DATA_Y  156

static void drawReaderPage() {
    int maxVisible = (SCROLL_BAR_Y - RDR_DUMP_DATA_Y) / SCROLL_ROW_H;
    tft.fillRect(0, RDR_DUMP_DATA_Y, SCREEN_WIDTH, SCROLL_BAR_Y - RDR_DUMP_DATA_Y, TFT_BLACK);
    tft.setTextSize(TEXT_SIZE_BODY);
    int ry = RDR_DUMP_DATA_Y;
    for (int i = 0; i < maxVisible && (displayOffset + i) < totalSectors; i++) {
        int s = displayOffset + i;
        tft.setTextColor(sectorReadOk[s] ? rfidGradientColor((float)s / totalSectors) : HALEHOUND_HOTPINK, TFT_BLACK);
        tft.setCursor(2, ry);
        tft.printf("S%02d:", s);
        tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
        tft.setCursor(28, ry);
        for (int j = 0; j < 8; j++) {
            tft.printf("%02X", sectorData[s][0][j]);
        }
        tft.setTextColor(tft.color565(40, 40, 60), TFT_BLACK);
        tft.print("..");
        ry += SCROLL_ROW_H;
    }
    drawScrollBar(displayOffset, totalSectors, maxVisible);
}

void setup() {
    exitRequested = false;
    state = READER_WAIT_CARD;
    currentSector = 0;
    readOkCount = 0;
    readFailCount = 0;
    displayOffset = 0;
    memset(sectorData, 0, sizeof(sectorData));
    memset(sectorReadOk, 0, sizeof(sectorReadOk));
    memset(sectorKeyUsed, 0xFF, sizeof(sectorKeyUsed));

    tft.fillScreen(TFT_BLACK);
    drawRFIDIconBar("Card Reader");
    drawRFIDTitle(RDR_TITLE_Y, "CARD READER");
    drawRFIDSeparator(RDR_SEP_Y);

    tft.setTextSize(TEXT_SIZE_BODY);

    if (!pn532Init()) {
        drawCenteredRFID(RDR_INFO_Y, "PN532 NOT FOUND!", HALEHOUND_HOTPINK);
        drawCenteredRFID(RDR_INFO_Y + 18, "Check wiring & retry", HALEHOUND_GUNMETAL);
        drawCenteredRFID(RDR_INFO_Y + 36, "Tap BACK to exit", HALEHOUND_GUNMETAL);
        return;
    }

    drawCenteredRFID(RDR_INFO_Y + 6, "Hold MIFARE card to reader", HALEHOUND_MAGENTA);
    drawCenteredRFID(RDR_INFO_Y + 22, "to read all sectors", HALEHOUND_GUNMETAL);
}

void loop() {
    if (exitRequested) return;

    switch (state) {
        case READER_WAIT_CARD: {
            uint8_t uid[7] = {0};
            uint8_t uidLen = 0;
            bool detected = false;
#if RFID_DEMO_MODE
            static unsigned long readerDemoStart = 0;
            if (readerDemoStart == 0) readerDemoStart = millis();
            if (millis() - readerDemoStart > 2000) {
                uid[0] = 0xA1; uid[1] = 0xB2; uid[2] = 0xC3; uid[3] = 0xD4;
                uidLen = 4;
                detected = true;
                readerDemoStart = 0;
            }
#else
            detected = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLen, 100);
#endif
            if (detected) {
                memcpy(cardUid, uid, uidLen);
                cardUidLen = uidLen;
#if RFID_DEMO_MODE
                cardSak = 0x08;
#else
                cardSak = getLastSAK();
#endif
                if (!isMifareClassic(cardSak)) {
                    clearContentArea();
                    drawRFIDTitle(RDR_TITLE_Y, "CARD READER");
                    drawRFIDSeparator(RDR_SEP_Y);
                    drawCenteredRFID(RDR_INFO_Y, "Not a MIFARE Classic!", HALEHOUND_HOTPINK);
                    tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
                    tft.setCursor(10, RDR_INFO_Y + 18);
                    tft.printf("SAK: 0x%02X  %s", cardSak, getCardTypeName(cardSak));
                    drawCenteredRFID(RDR_INFO_Y + 38, "Only Classic 1K/4K supported", HALEHOUND_GUNMETAL);
                    state = READER_DONE;
                    break;
                }

                totalSectors = getSectorCount(cardSak);
                if (totalSectors > MAX_SECTORS) totalSectors = MAX_SECTORS;

                // Flash + redraw for reading phase
                drawCardFlash();
                clearContentArea();
                drawRFIDTitle(RDR_TITLE_Y, "CARD READER");
                drawRFIDSeparator(RDR_SEP_Y);

                tft.setTextSize(TEXT_SIZE_BODY);
                tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
                tft.setCursor(10, RDR_INFO_Y);
                tft.print("UID: ");
                for (int i = 0; i < cardUidLen; i++) tft.printf("%02X", cardUid[i]);

                tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
                tft.setCursor(10, RDR_INFO_Y + 14);
                tft.printf("%s  (%d sectors)", getCardTypeName(cardSak), totalSectors);

                state = READER_READING;
                currentSector = 0;
            }
            break;
        }

        case READER_READING: {
            if (currentSector >= totalSectors) {
                state = READER_DISPLAY;
                break;
            }

            // Gradient progress bar
            int barW = SCREEN_WIDTH - 40;
            int fillW = (currentSector * barW) / totalSectors;
            drawGradientBar(20, RDR_BAR_Y, barW, RDR_BAR_H, fillW);

            // Status text below bar
            tft.fillRect(10, RDR_STATUS_Y, SCREEN_WIDTH - 20, 12, TFT_BLACK);
            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.setCursor(10, RDR_STATUS_Y);
            tft.printf("Sector %d/%d  OK:%d  Fail:%d", currentSector + 1, totalSectors, readOkCount, readFailCount);

#if RFID_DEMO_MODE
            for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
                for (int i = 0; i < BYTES_PER_BLOCK; i++) {
                    sectorData[currentSector][b][i] = (uint8_t)((currentSector * 16 + b * 4 + i) & 0xFF);
                }
            }
            sectorReadOk[currentSector] = true;
            delay(100);
#else
            sectorReadOk[currentSector] = authenticateAndReadSector(currentSector);
#endif
            if (sectorReadOk[currentSector]) {
                readOkCount++;
            } else {
                readFailCount++;
            }

            currentSector++;

            if (currentSector >= totalSectors) {
                // Complete — full gradient bar
                drawGradientBar(20, RDR_BAR_Y, barW, RDR_BAR_H, barW);

                tft.fillRect(10, RDR_STATUS_Y, SCREEN_WIDTH - 20, 12, TFT_BLACK);
                tft.setTextColor(HALEHOUND_GREEN, TFT_BLACK);
                tft.setCursor(10, RDR_STATUS_Y);
                tft.printf("Done! %d/%d sectors read", readOkCount, totalSectors);

#if !RFID_DEMO_MODE
                saveDumpToSD();
#endif

                state = READER_DISPLAY;

                // Hex dump section
                drawRFIDSeparator(RDR_DUMP_TITLE_Y - 4);
                tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
                tft.setCursor(10, RDR_DUMP_TITLE_Y);
                tft.print("Sector data:");

                displayOffset = 0;
                drawReaderPage();
            }
            break;
        }

        case READER_DISPLAY: {
            int maxVisible = (SCROLL_BAR_Y - RDR_DUMP_DATA_Y) / SCROLL_ROW_H;
            if (handleScrollTouch(displayOffset, totalSectors, maxVisible)) {
                drawReaderPage();
            }
            delay(30);
            break;
        }

        case READER_DONE:
            break;
    }
}

void cleanup() {
    pn532Cleanup();
    state = READER_WAIT_CARD;
    exitRequested = false;
}

bool isExitRequested() {
    return exitRequested;
}

} // namespace RFIDReader

#endif // CYD_HAS_PN532
