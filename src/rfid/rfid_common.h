#ifndef RFID_COMMON_H
#define RFID_COMMON_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#if CYD_HAS_PN532

#include "rfid_attacks.h"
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
// HailCat rfid shared preamble - declarations (Stage 4 split).
// ===========================================================================

extern TFT_eSPI tft;

#define RFID_DEMO_MODE 0

extern byte pn532_packetbuffer[];

#define SCROLL_BAR_H      16

#define SCROLL_BAR_Y      (SCREEN_HEIGHT - SCROLL_BAR_H)

#define SCROLL_ROW_H      13

// ── Macros defined inside a namespace but used across modules ──
#define BLOCKS_PER_SECTOR 4
#define BYTES_PER_BLOCK   16
#define MAX_SECTORS   16

// ── Per-TU constants (usable as array bounds) ──
static const uint8_t NUM_DEFAULT_KEYS = 8;

// ── Shared state and helpers (definitions in rfid_common.cpp) ──
extern Adafruit_PN532 nfc;
extern uint8_t pn532_fw_major;
extern uint8_t pn532_fw_minor;
extern const uint8_t defaultKeys[NUM_DEFAULT_KEYS][6];
const char* getCardTypeName(uint8_t sak);
bool isMifareClassic(uint8_t sak);
int getSectorCount(uint8_t sak);
uint8_t getLastSAK();
uint16_t rfidGradientColor(float ratio);
void drawGradientBar(int x, int y, int w, int h, int fillW);
void drawRFIDIconBar(const char* title);
void drawRFIDTitle(int y, const char* text);
void drawRFIDSeparator(int y);
void drawCenteredRFID(int y, const char* text, uint16_t color);
uint16_t rfidPulseColor(unsigned long ms);
void drawCardFlash();
void clearContentArea();
void drawScrollBar(int offset, int total, int visible);
bool handleScrollTouch(int& offset, int total, int visible);
bool pn532Init();
void pn532Cleanup();
bool pn532IsPresent();


#endif // CYD_HAS_PN532
#endif // RFID_COMMON_H
