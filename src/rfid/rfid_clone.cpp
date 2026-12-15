// ===========================================================================
// HailCat RFIDClone - split out of rfid_attacks.cpp (Stage 4).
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
// RFID CLONE — Read source, write to blank
// ═══════════════════════════════════════════════════════════════════════════

namespace RFIDClone {

static bool exitRequested = false;

enum CloneState {
    CLONE_WAIT_SOURCE,
    CLONE_READ_SOURCE,
    CLONE_WAIT_BLANK,
    CLONE_WRITING,
    CLONE_DONE
};

static CloneState state = CLONE_WAIT_SOURCE;
static uint8_t sourceUid[7] = {0};
static uint8_t sourceUidLen = 0;
static uint8_t sourceSak = 0;
static int totalSectors = 0;
static uint8_t sourceData[MAX_SECTORS][BLOCKS_PER_SECTOR][BYTES_PER_BLOCK];
static bool sourceSectorOk[MAX_SECTORS];

static bool writeToBlank(uint8_t* blankUid, uint8_t blankUidLen) {
    uint8_t keyBuf[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    int writeOk = 0;
    int writeFail = 0;

    for (int s = 0; s < totalSectors && s < MAX_SECTORS; s++) {
        if (!sourceSectorOk[s]) continue; // Skip unreadable sectors

        int firstBlock = s * BLOCKS_PER_SECTOR;

        // Authenticate with factory key
        if (!nfc.mifareclassic_AuthenticateBlock(blankUid, blankUidLen, firstBlock, 0, keyBuf)) {
            writeFail++;
            continue;
        }

        for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
            int blockNum = firstBlock + b;

            // Skip Block 0 (UID block) on standard cards — can't write it
            if (blockNum == 0) continue;

            // Skip sector trailer if writing would lock us out
            // Sector trailer = last block of sector (block 3, 7, 11, etc.)
            if (b == BLOCKS_PER_SECTOR - 1) {
                // Write sector trailer carefully — preserve access bits, set keys
                // For safety, only write if source sector trailer has factory defaults
                uint8_t* trailer = sourceData[s][BLOCKS_PER_SECTOR - 1];
                // Check if access bits are default (FF 07 80 69)
                if (trailer[6] == 0xFF && trailer[7] == 0x07 && trailer[8] == 0x80) {
                    if (!nfc.mifareclassic_WriteDataBlock(blockNum, sourceData[s][b])) {
                        writeFail++;
                    } else {
                        writeOk++;
                    }
                }
                continue;
            }

            // Write data block
            if (!nfc.mifareclassic_WriteDataBlock(blockNum, sourceData[s][b])) {
                writeFail++;
            } else {
                writeOk++;
            }
        }
    }

    Serial.printf("[RFID] Clone complete: %d written, %d failed\n", writeOk, writeFail);
    return (writeFail == 0);
}

// Y positions for Clone layout
#define CLN_TITLE_Y      55
#define CLN_SEP_Y        68
#define CLN_INFO_Y       76
#define CLN_BAR_Y        120
#define CLN_BAR_H        12
#define CLN_MSG_Y        140

void setup() {
    exitRequested = false;
    state = CLONE_WAIT_SOURCE;
    totalSectors = 0;
    memset(sourceData, 0, sizeof(sourceData));
    memset(sourceSectorOk, 0, sizeof(sourceSectorOk));

    tft.fillScreen(TFT_BLACK);
    drawRFIDIconBar("Card Clone");
    drawRFIDTitle(CLN_TITLE_Y, "CARD CLONE");
    drawRFIDSeparator(CLN_SEP_Y);

    tft.setTextSize(TEXT_SIZE_BODY);

    if (!pn532Init()) {
        drawCenteredRFID(CLN_INFO_Y, "PN532 NOT FOUND!", HALEHOUND_HOTPINK);
        drawCenteredRFID(CLN_INFO_Y + 18, "Tap BACK to exit", HALEHOUND_GUNMETAL);
        return;
    }

    // Step indicator
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setCursor(10, CLN_INFO_Y);
    tft.print("[Step 1/3]");

    drawCenteredRFID(CLN_INFO_Y + 18, "Hold SOURCE card to reader", HALEHOUND_MAGENTA);
    drawCenteredRFID(CLN_INFO_Y + 34, "(card to copy FROM)", HALEHOUND_GUNMETAL);
}

void loop() {
    if (exitRequested) return;

    switch (state) {
        case CLONE_WAIT_SOURCE: {
            uint8_t uid[7] = {0};
            uint8_t uidLen = 0;
            bool detected = false;
#if RFID_DEMO_MODE
            static unsigned long cloneDemoStart = 0;
            if (cloneDemoStart == 0) cloneDemoStart = millis();
            if (millis() - cloneDemoStart > 2000) {
                uid[0] = 0xCA; uid[1] = 0xFE; uid[2] = 0xBA; uid[3] = 0xBE;
                uidLen = 4;
                detected = true;
                cloneDemoStart = 0;
            }
#else
            detected = nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLen, 100);
#endif
            if (detected) {
                memcpy(sourceUid, uid, uidLen);
                sourceUidLen = uidLen;
#if RFID_DEMO_MODE
                sourceSak = 0x08;
#else
                sourceSak = getLastSAK();
#endif
                if (!isMifareClassic(sourceSak)) {
                    clearContentArea();
                    drawRFIDTitle(CLN_TITLE_Y, "CARD CLONE");
                    drawRFIDSeparator(CLN_SEP_Y);
                    drawCenteredRFID(CLN_INFO_Y, "Not MIFARE Classic!", HALEHOUND_HOTPINK);
                    drawCenteredRFID(CLN_INFO_Y + 18, "Tap BACK to exit", HALEHOUND_GUNMETAL);
                    state = CLONE_DONE;
                    break;
                }

                totalSectors = getSectorCount(sourceSak);
                if (totalSectors > MAX_SECTORS) totalSectors = MAX_SECTORS;

                drawCardFlash();
                clearContentArea();
                drawRFIDTitle(CLN_TITLE_Y, "CARD CLONE");
                drawRFIDSeparator(CLN_SEP_Y);

                tft.setTextSize(TEXT_SIZE_BODY);
                tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
                tft.setCursor(10, CLN_INFO_Y);
                tft.print("[Step 2/3]  Reading source...");

                tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
                tft.setCursor(10, CLN_INFO_Y + 16);
                tft.print("UID: ");
                for (int i = 0; i < sourceUidLen; i++) tft.printf("%02X", sourceUid[i]);

                tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
                tft.setCursor(10, CLN_INFO_Y + 30);
                tft.printf("%s  (%d sectors)", getCardTypeName(sourceSak), totalSectors);

                state = CLONE_READ_SOURCE;
            }
            break;
        }

        case CLONE_READ_SOURCE: {
            int readOk = 0;
#if RFID_DEMO_MODE
            for (int s = 0; s < totalSectors; s++) {
                for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
                    for (int i = 0; i < BYTES_PER_BLOCK; i++) {
                        sourceData[s][b][i] = (uint8_t)((s * 16 + b * 4 + i) & 0xFF);
                    }
                }
                sourceSectorOk[s] = true;
                readOk++;
            }
            delay(500);
#else
            for (int s = 0; s < totalSectors; s++) {
                int firstBlock = s * BLOCKS_PER_SECTOR;
                uint8_t keyBuf[6];
                bool found = false;

                for (uint8_t k = 0; k < NUM_DEFAULT_KEYS && !found; k++) {
                    memcpy(keyBuf, defaultKeys[k], 6);
                    if (nfc.mifareclassic_AuthenticateBlock(sourceUid, sourceUidLen, firstBlock, 0, keyBuf)) {
                        bool allOk = true;
                        for (int b = 0; b < BLOCKS_PER_SECTOR; b++) {
                            if (!nfc.mifareclassic_ReadDataBlock(firstBlock + b, sourceData[s][b])) {
                                allOk = false;
                                memset(sourceData[s][b], 0, BYTES_PER_BLOCK);
                            }
                        }
                        sourceSectorOk[s] = allOk;
                        if (allOk) readOk++;
                        found = true;
                    }
                }
            }
#endif
            // Show read result with gradient bar
            int barW = SCREEN_WIDTH - 40;
            drawGradientBar(20, CLN_BAR_Y, barW, CLN_BAR_H, barW);

            tft.setTextColor(HALEHOUND_GREEN, TFT_BLACK);
            tft.setCursor(10, CLN_BAR_Y + 20);
            tft.printf("Read %d/%d sectors OK", readOk, totalSectors);

            drawRFIDSeparator(CLN_MSG_Y + 16);

            tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
            tft.setCursor(10, CLN_MSG_Y + 24);
            tft.print("[Step 3/3]");

            drawCenteredRFID(CLN_MSG_Y + 40, "Remove source card", HALEHOUND_MAGENTA);
            drawCenteredRFID(CLN_MSG_Y + 56, "then hold BLANK card", HALEHOUND_MAGENTA);
            drawCenteredRFID(CLN_MSG_Y + 74, "(Magic Gen1a for UID clone)", HALEHOUND_GUNMETAL);

            delay(2000);
            state = CLONE_WAIT_BLANK;
            break;
        }

        case CLONE_WAIT_BLANK: {
            uint8_t uid[7] = {0};
            uint8_t uidLen = 0;
            bool blankDetected = false;
#if RFID_DEMO_MODE
            static unsigned long blankDemoStart = 0;
            if (blankDemoStart == 0) blankDemoStart = millis();
            if (millis() - blankDemoStart > 3000) {
                uid[0] = 0x00; uid[1] = 0x11; uid[2] = 0x22; uid[3] = 0x33;
                uidLen = 4;
                blankDetected = true;
                blankDemoStart = 0;
            }
#else
            if (nfc.readPassiveTargetID(PN532_MIFARE_ISO14443A, uid, &uidLen, 100)) {
                if (memcmp(uid, sourceUid, uidLen) == 0 && uidLen == sourceUidLen) {
                    break;
                }
                blankDetected = true;
            }
#endif
            if (blankDetected) {
                clearContentArea();
                drawRFIDTitle(CLN_TITLE_Y, "CARD CLONE");
                drawRFIDSeparator(CLN_SEP_Y);

                tft.setTextSize(TEXT_SIZE_BODY);
                tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
                tft.setCursor(10, CLN_INFO_Y);
                tft.print("Writing to: ");
                for (int i = 0; i < uidLen; i++) tft.printf("%02X", uid[i]);

                tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
                tft.setCursor(10, CLN_INFO_Y + 18);
                tft.print("DO NOT REMOVE CARD!");

                state = CLONE_WRITING;

                // Animated writing progress bar
                int barW = SCREEN_WIDTH - 40;
#if RFID_DEMO_MODE
                for (int p = 0; p <= barW; p += 4) {
                    drawGradientBar(20, CLN_BAR_Y, barW, CLN_BAR_H, p);
                    delay(15);
                }
                bool ok = true;
#else
                bool ok = writeToBlank(uid, uidLen);
                drawGradientBar(20, CLN_BAR_Y, barW, CLN_BAR_H, barW);
#endif

                int y = CLN_BAR_Y + 22;
                if (ok) {
                    drawCenteredRFID(y, "CLONE SUCCESSFUL!", HALEHOUND_GREEN);
                } else {
                    drawCenteredRFID(y, "Clone had errors", HALEHOUND_HOTPINK);
                    y += 16;
                    drawCenteredRFID(y, "Some sectors may not match", HALEHOUND_GUNMETAL);
                }

                y += 22;
                drawRFIDSeparator(y);
                y += 8;
                drawCenteredRFID(y, "NOTE: UID unchanged unless", HALEHOUND_GUNMETAL);
                y += 14;
                drawCenteredRFID(y, "using Magic Gen1a card", HALEHOUND_GUNMETAL);

                state = CLONE_DONE;
            }
            break;
        }

        case CLONE_WRITING:
            break;

        case CLONE_DONE:
            break;
    }
}

void cleanup() {
    pn532Cleanup();
    state = CLONE_WAIT_SOURCE;
    exitRequested = false;
}

bool isExitRequested() {
    return exitRequested;
}

} // namespace RFIDClone

#endif // CYD_HAS_PN532
