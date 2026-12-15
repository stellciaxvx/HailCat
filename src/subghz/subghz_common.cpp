#include "subghz_common.h"

// ===========================================================================
// HailCat subghz shared preamble - split out of subghz_attacks.cpp (Stage 4).
// Definitions are verbatim; `static` was dropped only on the symbols that
// other modules now link against.
// ===========================================================================

void cc1101PaSetTx() {
    #if defined(CC1101_TX_EN) && defined(CC1101_RX_EN)
    if (cc1101_pa_module) {
        digitalWrite(CC1101_RX_EN, LOW);
        delayMicroseconds(2);
        digitalWrite(CC1101_TX_EN, HIGH);
    }
    #endif
    ELECHOUSE_cc1101.SetTx();
}

void cc1101PaSetRx() {
    #if defined(CC1101_TX_EN) && defined(CC1101_RX_EN)
    if (cc1101_pa_module) {
        digitalWrite(CC1101_TX_EN, LOW);
        delayMicroseconds(2);
        digitalWrite(CC1101_RX_EN, HIGH);
    }
    #endif
    ELECHOUSE_cc1101.SetRx();
}

void cc1101PaSetIdle() {
    ELECHOUSE_cc1101.setSidle();
    #if defined(CC1101_TX_EN) && defined(CC1101_RX_EN)
    if (cc1101_pa_module) {
        digitalWrite(CC1101_TX_EN, LOW);
        digitalWrite(CC1101_RX_EN, LOW);
    }
    #endif
}

void cc1101Init() {
    // Deselect other SPI devices
    pinMode(NRF24_CSN, OUTPUT);
    digitalWrite(NRF24_CSN, HIGH);
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    // Reset SPI bus so ELECHOUSE can configure fresh
    SPI.end();
    delay(5);

    // Safe check — ELECHOUSE has blocking MISO loops that freeze with no CC1101
    if (!cc1101SafeCheck()) {
        #if CYD_DEBUG
        Serial.println("[CC1101] Not detected (safe check)");
        #endif
        return;
    }

    // Configure CC1101 SPI and GDO pins
    ELECHOUSE_cc1101.setSpiPin(RADIO_SPI_SCK, RADIO_SPI_MISO, RADIO_SPI_MOSI, CC1101_CS);
    ELECHOUSE_cc1101.setGDO(CC1101_GDO0, CC1101_GDO2);

    if (ELECHOUSE_cc1101.getCC1101()) {
        ELECHOUSE_cc1101.Init();
        ELECHOUSE_cc1101.setMHZ(433.92);
        cc1101PaSetRx();
        #if CYD_DEBUG
        Serial.println("[CC1101] Init complete - SPI18/19/23 CS27 GDO0=22 GDO2=35");
        #endif
    } else {
        #if CYD_DEBUG
        Serial.println("[CC1101] ERROR: Not detected!");
        #endif
    }
}

void cc1101Cleanup() {
    cc1101PaSetIdle();
    spiDeselect();
}
