#include "nrf24_common.h"

// ===========================================================================
// HailCat nrf24 shared preamble - split out of nrf24_attacks.cpp (Stage 4).
// Definitions are verbatim; `static` was dropped only on the symbols that
// other modules now link against.
// ===========================================================================

static const uint8_t noiseAddr0[] = {0x55, 0x55};

static const uint8_t noiseAddr1[] = {0xAA, 0xAA};

int nrfIconX[NRF_ICON_NUM] = {SCALE_X(170), SCALE_X(210), 10};

static const unsigned char* nrfIcons[NRF_ICON_NUM] = {
    bitmap_icon_undo,      // Calibrate/Reset
    bitmap_icon_start,     // Start/Stop
    bitmap_icon_go_back    // Back
};

int nrfActiveIcon = -1;

int nrfAnimState = 0;

static unsigned long nrfLastAnim = 0;

void drawNrfIconBar() {
    tft.drawLine(0, ICON_BAR_TOP, SCREEN_WIDTH, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, SCREEN_WIDTH, ICON_BAR_H, HALEHOUND_GUNMETAL);
    for (int i = 0; i < NRF_ICON_NUM; i++) {
        if (nrfIcons[i] != NULL) {
            tft.drawBitmap(nrfIconX[i], ICON_BAR_Y, nrfIcons[i], NRF_ICON_SIZE, NRF_ICON_SIZE, HALEHOUND_MAGENTA);
        }
    }
    tft.drawLine(0, ICON_BAR_BOTTOM, SCREEN_WIDTH, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);
}

static int checkNrfIconTouch() {
    uint16_t tx, ty;
    if (getTouchPoint(&tx, &ty)) {
        if (ty >= ICON_BAR_TOUCH_TOP && ty <= ICON_BAR_TOUCH_BOTTOM) {
            for (int i = 0; i < NRF_ICON_NUM; i++) {
                if (tx >= nrfIconX[i] - 5 && tx <= nrfIconX[i] + NRF_ICON_SIZE + 5) {
                    if (nrfAnimState == 0) {
                        tft.drawBitmap(nrfIconX[i], ICON_BAR_Y, nrfIcons[i], NRF_ICON_SIZE, NRF_ICON_SIZE, TFT_BLACK);
                        nrfAnimState = 1;
                        nrfActiveIcon = i;
                        nrfLastAnim = millis();
                    }
                    return i;
                }
            }
        }
    }
    return -1;
}

static int processNrfIconAnim() {
    if (nrfAnimState > 0 && millis() - nrfLastAnim >= 50) {
        if (nrfAnimState == 1) {
            tft.drawBitmap(nrfIconX[nrfActiveIcon], ICON_BAR_Y, nrfIcons[nrfActiveIcon], NRF_ICON_SIZE, NRF_ICON_SIZE, HALEHOUND_MAGENTA);
            nrfAnimState = 2;
            int action = nrfActiveIcon;
            nrfLastAnim = millis();
            return action;
        } else if (nrfAnimState == 2) {
            nrfAnimState = 0;
            nrfActiveIcon = -1;
        }
    }
    return -1;
}

static byte nrfGetRegister(byte r) {
    byte c;
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer(r & 0x1F);
    c = SPI.transfer(0);
    digitalWrite(NRF_CSN, HIGH);
    return c;
}

void nrfSetRegister(byte r, byte v) {
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer((r & 0x1F) | 0x20);
    SPI.transfer(v);
    digitalWrite(NRF_CSN, HIGH);
}

static void nrfSetRegisterMulti(byte r, const byte* data, byte len) {
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer((r & 0x1F) | 0x20);
    for (byte i = 0; i < len; i++) {
        SPI.transfer(data[i]);
    }
    digitalWrite(NRF_CSN, HIGH);
}

void nrfSetChannel(uint8_t channel) {
    nrfSetRegister(_NRF24_RF_CH, channel);
}

void nrfPowerUp() {
    nrfSetRegister(_NRF24_CONFIG, nrfGetRegister(_NRF24_CONFIG) | 0x02);
    delayMicroseconds(130);
}

void nrfPowerDown() {
    nrfSetRegister(_NRF24_CONFIG, nrfGetRegister(_NRF24_CONFIG) & ~0x02);
}

static void nrfEnable() {
    digitalWrite(NRF_CE, HIGH);
}

void nrfDisable() {
    digitalWrite(NRF_CE, LOW);
}

void nrfSetRX() {
    nrfSetRegister(_NRF24_CONFIG, nrfGetRegister(_NRF24_CONFIG) | 0x01);
    nrfEnable();
    delayMicroseconds(100);
}

static void nrfSetTX() {
    // PWR_UP=1, PRIM_RX=0 for TX mode
    nrfSetRegister(_NRF24_CONFIG, (nrfGetRegister(_NRF24_CONFIG) | 0x02) & ~0x01);
    delayMicroseconds(150);
}

bool nrfCarrierDetected() {
    return nrfGetRegister(_NRF24_RPD) & 0x01;
}

bool nrfInit() {
    #if CYD_DEBUG
    Serial.printf("[NRF24] nrfInit() — heap=%d\n", ESP.getFreeHeap());
    #endif

    // Configure NRF24 pins
    pinMode(NRF_CE, OUTPUT);
    pinMode(NRF_CSN, OUTPUT);
    digitalWrite(NRF_CE, LOW);
    digitalWrite(NRF_CSN, HIGH);

    // ALWAYS deselect other SPI devices (CS HIGH) before NRF24 operations
    #ifndef NMRF_HAT
    // Standard CYD: CC1101 CS (GPIO 27) is separate from NRF24 CSN (GPIO 4)
    pinMode(CC1101_CS, OUTPUT);
    digitalWrite(CC1101_CS, HIGH);  // Deselect CC1101
    #endif
    // Hat: CC1101_CS == NRF24_CSN == GPIO 27 — already deselected above via NRF_CSN
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);   // Deselect SD card
    // Also deselect PN532 in case RFID module left it active
    pinMode(PN532_CS, OUTPUT);
    digitalWrite(PN532_CS, HIGH);

    // Reset SPI bus with proper settle time between end/begin
    SPI.end();
    delay(10);
    SPI.begin(18, 19, 23);  // NO CS pin - manual control with digitalWrite
    SPI.setDataMode(SPI_MODE0);
    SPI.setFrequency(4000000);  // 4MHz — conservative for reliable detection
    SPI.setBitOrder(MSBFIRST);
    delay(10);

    // Try up to 3 times with increasing delays — some boards need longer settle
    bool found = false;
    for (int attempt = 0; attempt < 3; attempt++) {
        if (attempt > 0) delay(attempt * 100);  // 0ms, 100ms, 200ms

        nrfDisable();
        nrfPowerUp();
        nrfSetRegister(_NRF24_EN_AA, 0x00);       // Disable auto-ack
        nrfSetRegister(_NRF24_RF_SETUP, 0x0F);    // 2Mbps, max power

        byte status = nrfGetRegister(_NRF24_STATUS);
        #if CYD_DEBUG
        Serial.printf("[NRF24] Attempt %d: STATUS=0x%02X\n", attempt, status);
        #endif
        if (status != 0x00 && status != 0xFF) {
            found = true;
            // Bump to full speed now that we know the chip is alive
            SPI.setFrequency(8000000);
            break;
        }
    }

    #if CYD_DEBUG
    Serial.printf("[NRF24] nrfInit() %s\n", found ? "OK" : "FAILED — NRF24 not responding");
    #endif
    return found;
}

void snWriteReg(uint8_t reg, uint8_t val) {
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer((reg & 0x1F) | 0x20);
    SPI.transfer(val);
    digitalWrite(NRF_CSN, HIGH);
}

uint8_t snReadReg(uint8_t reg) {
    uint8_t val;
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer(reg & 0x1F);
    val = SPI.transfer(0);
    digitalWrite(NRF_CSN, HIGH);
    return val;
}

void snWriteRegMulti(uint8_t reg, const uint8_t* data, uint8_t len) {
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer((reg & 0x1F) | 0x20);
    for (uint8_t i = 0; i < len; i++) SPI.transfer(data[i]);
    digitalWrite(NRF_CSN, HIGH);
}

void snFlushRx() {
    digitalWrite(NRF_CSN, LOW);
    SPI.transfer(0xE2);  // FLUSH_RX
    digitalWrite(NRF_CSN, HIGH);
}

int snReadPayload(uint8_t* buf, uint8_t len) {
    uint8_t fifoStatus = snReadReg(0x17);  // FIFO_STATUS
    if (fifoStatus & 0x01) return 0;       // RX FIFO empty

    digitalWrite(NRF_CSN, LOW);
    SPI.transfer(0x61);  // R_RX_PAYLOAD
    for (uint8_t i = 0; i < len; i++) buf[i] = SPI.transfer(0);
    digitalWrite(NRF_CSN, HIGH);

    // Clear RX_DR flag
    snWriteReg(0x07, 0x40);
    return len;
}

bool isNoise(const uint8_t* buf, int len) {
    // Reject all-zero
    bool allZero = true;
    for (int i = 0; i < len; i++) { if (buf[i] != 0x00) { allZero = false; break; } }
    if (allZero) return true;

    // Reject all-0xFF
    bool allFF = true;
    for (int i = 0; i < len; i++) { if (buf[i] != 0xFF) { allFF = false; break; } }
    if (allFF) return true;

    // Reject repeated single byte (0xAA, 0x55 artifacts)
    bool allSame = true;
    for (int i = 1; i < len; i++) { if (buf[i] != buf[0]) { allSame = false; break; } }
    if (allSame) return true;

    // Reject if first 8 bytes are all alternating 0xAA/0x55 pattern (preamble leak)
    int altCount = 0;
    for (int i = 0; i < 8 && i < len; i++) {
        if (buf[i] == 0xAA || buf[i] == 0x55) altCount++;
    }
    if (altCount >= 7) return true;

    return false;
}
