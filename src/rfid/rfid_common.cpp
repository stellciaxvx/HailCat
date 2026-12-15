#include "rfid_common.h"
#if CYD_HAS_PN532

// ===========================================================================
// HailCat rfid shared preamble - split out of rfid_attacks.cpp (Stage 4).
// Definitions are verbatim; `static` was dropped only on the symbols that
// other modules now link against.
// ===========================================================================

Adafruit_PN532 nfc(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, PN532_CS);

static bool pn532_detected = false;

uint8_t pn532_fw_major = 0;

uint8_t pn532_fw_minor = 0;

const uint8_t defaultKeys[NUM_DEFAULT_KEYS][6] = {
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},  // Factory default
    {0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5},  // MAD key A
    {0xB0, 0xB1, 0xB2, 0xB3, 0xB4, 0xB5},  // MAD key B
    {0xD3, 0xF7, 0xD3, 0xF7, 0xD3, 0xF7},  // NFC Forum
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // Null key
    {0x4D, 0x3A, 0x99, 0xC3, 0x51, 0xDD},  // NDEF key
    {0x1A, 0x98, 0x2C, 0x7E, 0x45, 0x9A},  // Hotel/access systems
    {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF},  // Common test key
};

const char* getCardTypeName(uint8_t sak) {
    switch (sak) {
        case 0x08: return "MIFARE Classic 1K";
        case 0x18: return "MIFARE Classic 4K";
        case 0x09: return "MIFARE Mini";
        case 0x00: return "MIFARE Ultralight/NTAG";
        case 0x01: return "TNP3XXX";
        case 0x10: return "MIFARE Plus 2K";
        case 0x11: return "MIFARE Plus 4K";
        case 0x20: return "MIFARE Plus/DESFire";
        case 0x28: return "SmartMX/JCOP";
        case 0x38: return "SmartMX/JCOP";
        default:   return "Unknown";
    }
}

bool isMifareClassic(uint8_t sak) {
    return (sak == 0x08 || sak == 0x18 || sak == 0x09);
}

int getSectorCount(uint8_t sak) {
    switch (sak) {
        case 0x08: return 16;   // Classic 1K = 16 sectors
        case 0x18: return 40;   // Classic 4K = 40 sectors (32x4block + 8x16block)
        case 0x09: return 5;    // Mini = 5 sectors
        default:   return 0;
    }
}

uint8_t getLastSAK() {
    return pn532_packetbuffer[11];
}

uint16_t rfidGradientColor(float ratio) {
    if (ratio > 1.0f) ratio = 1.0f;
    if (ratio < 0.0f) ratio = 0.0f;
    uint8_t r = (uint8_t)(ratio * 255);
    uint8_t g = 207 - (uint8_t)(ratio * (207 - 28));
    uint8_t b = 255 - (uint8_t)(ratio * (255 - 82));
    return tft.color565(r, g, b);
}

void drawGradientBar(int x, int y, int w, int h, int fillW) {
    // Double border: violet outer, gunmetal inner
    tft.drawRoundRect(x - 2, y - 2, w + 4, h + 4, 3, HALEHOUND_VIOLET);
    tft.drawRoundRect(x - 1, y - 1, w + 2, h + 2, 2, HALEHOUND_GUNMETAL);
    // Dark purple unfilled background
    tft.fillRect(x, y, w, h, tft.color565(12, 4, 18));
    // Per-column gradient fill
    for (int px = 0; px < fillW && px < w; px++) {
        float ratio = (float)px / (float)w;
        uint16_t col = rfidGradientColor(ratio);
        tft.drawFastVLine(x + px, y, h, col);
    }
    // Bright white leading edge for "glow" effect
    if (fillW > 1 && fillW < w) {
        tft.drawFastVLine(x + fillW - 1, y, h, TFT_WHITE);
        tft.drawFastVLine(x + fillW, y, h, tft.color565(180, 120, 200));
    }
}

void drawRFIDIconBar(const char* title) {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    tft.drawBitmap(10, ICON_BAR_Y, bitmap_icon_go_back, 16, 16, HALEHOUND_MAGENTA);
    tft.setTextSize(TEXT_SIZE_BODY);
    tft.setTextColor(HALEHOUND_MAGENTA, HALEHOUND_GUNMETAL);
    tft.setCursor(30, ICON_BAR_Y + 2);
    tft.print(title);
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

void drawRFIDTitle(int y, const char* text) {
    drawGlitchText(y, text, &Nosifer_Regular10pt7b);
}

void drawRFIDSeparator(int y) {
    for (int x = 5; x < SCREEN_WIDTH - 5; x++) {
        float edge = 1.0f;
        if (x < 20) edge = (float)(x - 5) / 15.0f;
        else if (x > SCREEN_WIDTH - 20) edge = (float)(SCREEN_WIDTH - 5 - x) / 15.0f;
        uint16_t col = rfidGradientColor(edge * 0.5f);
        tft.drawPixel(x, y, col);
    }
}

void drawCenteredRFID(int y, const char* text, uint16_t color) {
    tft.setTextColor(color, TFT_BLACK);
    int textWidth = TEXT_CHAR_W * strlen(text);
    int textX = (SCREEN_WIDTH - textWidth) / 2;
    if (textX < 0) textX = 0;
    tft.setCursor(textX, y);
    tft.print(text);
}

static void drawHexByte(int x, int y, uint8_t val, uint16_t color) {
    tft.setTextColor(color, TFT_BLACK);
    tft.setCursor(x, y);
    tft.printf("%02X", val);
}

uint16_t rfidPulseColor(unsigned long ms) {
    float t = (sinf(ms * 0.004f) + 1.0f) / 2.0f;
    return rfidGradientColor(t);
}

void drawCardFlash() {
    for (int f = 0; f < 2; f++) {
        uint16_t col = (f == 0) ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA;
        tft.drawRect(1, CONTENT_Y_START + 1, SCREEN_WIDTH - 2, SCREEN_HEIGHT - CONTENT_Y_START - 2, col);
        tft.drawRect(2, CONTENT_Y_START + 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - CONTENT_Y_START - 4, col);
    }
    delay(80);
    tft.drawRect(1, CONTENT_Y_START + 1, SCREEN_WIDTH - 2, SCREEN_HEIGHT - CONTENT_Y_START - 2, TFT_BLACK);
    tft.drawRect(2, CONTENT_Y_START + 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - CONTENT_Y_START - 4, TFT_BLACK);
}

void clearContentArea() {
    tft.fillRect(0, CONTENT_Y_START, SCREEN_WIDTH, SCREEN_HEIGHT - CONTENT_Y_START, TFT_BLACK);
}

void drawScrollBar(int offset, int total, int visible) {
    tft.fillRect(0, SCROLL_BAR_Y, SCREEN_WIDTH, SCROLL_BAR_H, TFT_BLACK);

    if (total <= visible) {
        drawCenteredRFID(SCROLL_BAR_Y + 3, "BACK to exit", HALEHOUND_GUNMETAL);
        return;
    }

    if (offset > 0) {
        tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
        tft.setCursor(6, SCROLL_BAR_Y + 3);
        tft.print("[UP]");
    }

    char buf[16];
    int endIdx = offset + visible;
    if (endIdx > total) endIdx = total;
    snprintf(buf, sizeof(buf), "%d-%d / %d", offset + 1, endIdx, total);
    drawCenteredRFID(SCROLL_BAR_Y + 3, buf, HALEHOUND_GUNMETAL);

    if (offset + visible < total) {
        tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
        tft.setCursor(SCREEN_WIDTH - 30, SCROLL_BAR_Y + 3);
        tft.print("[DN]");
    }
}

bool handleScrollTouch(int& offset, int total, int visible) {
    if (total <= visible) return false;
    if (!isTouched()) return false;

    int tx = getTouchX();
    int ty = getTouchY();
    if (tx < 0 || ty < 0) return false;
    if (ty < SCROLL_BAR_Y - 4) return false;

    if (tx < SCREEN_WIDTH / 3 && offset > 0) {
        offset -= visible;
        if (offset < 0) offset = 0;
        waitForTouchRelease();
        return true;
    }

    if (tx > SCREEN_WIDTH * 2 / 3 && offset + visible < total) {
        offset += visible;
        if (offset > total - visible) offset = total - visible;
        if (offset < 0) offset = 0;
        waitForTouchRelease();
        return true;
    }

    return false;
}

bool pn532Init() {
#if RFID_DEMO_MODE
    // Demo mode — fake successful init for UI testing without hardware
    pn532_fw_major = 1;
    pn532_fw_minor = 6;
    pn532_detected = true;
    Serial.println("[PN532] DEMO MODE — no hardware, UI testing only");
    return true;
#else
    Serial.println("[PN532] Starting init (software SPI)...");

    // Deselect all hardware SPI devices so their CS pins don't interfere
    spiDeselect();
    delay(10);

    // Manual PN532 wakeup — toggle CS to exit low-power mode
    // Software SPI constructor set PN532_CS as output already, but be safe
    pinMode(PN532_CS, OUTPUT);
    for (int i = 0; i < 3; i++) {
        digitalWrite(PN532_CS, LOW);
        delay(5);
        digitalWrite(PN532_CS, HIGH);
        delay(5);
    }
    delay(100);

    // Library init — software SPI bit-bangs LSBFIRST correctly, no hardware quirks
    nfc.begin();
    delay(250);

    // Try getFirmwareVersion with retries
    uint32_t versionData = 0;
    for (int attempt = 0; attempt < 5; attempt++) {
        versionData = nfc.getFirmwareVersion();
        if (versionData) {
            Serial.printf("[PN532] Found on attempt %d\n", attempt + 1);
            break;
        }
        Serial.printf("[PN532] Attempt %d failed, retrying...\n", attempt + 1);
        // Re-wake and retry with increasing delays
        digitalWrite(PN532_CS, LOW);
        delay(10);
        digitalWrite(PN532_CS, HIGH);
        delay(100 + (attempt * 50));
    }

    if (!versionData) {
        Serial.println("[PN532] Not found after 5 attempts");
        Serial.printf("[PN532] Pins: SCK=%d MOSI=%d MISO=%d CS=%d\n",
                      RADIO_SPI_SCK, RADIO_SPI_MOSI, RADIO_SPI_MISO, PN532_CS);
        Serial.println("[PN532] Check: DIP CH1=OFF CH2=ON, power cycle after DIP change");
        pn532_detected = false;
        return false;
    }

    pn532_fw_major = (versionData >> 16) & 0xFF;
    pn532_fw_minor = (versionData >> 8) & 0xFF;
    Serial.printf("[PN532] Found chip PN5%02X  FW: %d.%d\n",
                  (uint8_t)(versionData >> 24), pn532_fw_major, pn532_fw_minor);

    // Configure PN532 for reading cards
    nfc.SAMConfig();
    pn532_detected = true;
    return true;
#endif
}

void pn532Cleanup() {
    // Deselect PN532, release bus
    spiDeselect();
    pn532_detected = false;

    // Re-init hardware SPI for other radios (NRF24/CC1101)
    // Software SPI bit-banged GPIO 18/19/23 — need to reclaim for hardware SPI
    SPI.begin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI);
}

bool pn532IsPresent() {
    return pn532_detected;
}

#endif // CYD_HAS_PN532
