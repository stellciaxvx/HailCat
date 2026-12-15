#ifndef NRF24_COMMON_H
#define NRF24_COMMON_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "nrf24_attacks.h"
#include "nrf24_config.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include <SPI.h>

// ===========================================================================
// HailCat nrf24 shared preamble - declarations (Stage 4 split).
// ===========================================================================

#define NRF_CE   NRF24_CE

#define NRF_CSN  NRF24_CSN

#define _NRF24_CONFIG      0x00

#define _NRF24_EN_AA       0x01

#define _NRF24_EN_RXADDR   0x02

#define _NRF24_SETUP_AW    0x03

#define _NRF24_RF_CH       0x05

#define _NRF24_RF_SETUP    0x06

#define _NRF24_STATUS      0x07

#define _NRF24_RPD         0x09

#define _NRF24_RX_ADDR_P0  0x0A

#define _NRF24_RX_ADDR_P1  0x0B

#define _NRF24_RX_ADDR_P2  0x0C

#define _NRF24_RX_ADDR_P3  0x0D

#define _NRF24_RX_ADDR_P4  0x0E

#define _NRF24_RX_ADDR_P5  0x0F

#define NRF_ICON_SIZE 16

#define NRF_ICON_NUM 3

// ── Per-TU constants (usable as array bounds) ──
static const uint8_t noiseAddr2 = 0xA0;
static const uint8_t noiseAddr3 = 0xAB;
static const uint8_t noiseAddr4 = 0xAC;
static const uint8_t noiseAddr5 = 0xAD;

// ── Shared state and helpers (definitions in nrf24_common.cpp) ──
extern int nrfIconX[NRF_ICON_NUM];
extern int nrfActiveIcon;
extern int nrfAnimState;
void drawNrfIconBar();
void nrfSetRegister(byte r, byte v);
void nrfSetChannel(uint8_t channel);
void nrfPowerUp();
void nrfPowerDown();
void nrfDisable();
void nrfSetRX();
bool nrfCarrierDetected();
bool nrfInit();
void snWriteReg(uint8_t reg, uint8_t val);
uint8_t snReadReg(uint8_t reg);
void snWriteRegMulti(uint8_t reg, const uint8_t* data, uint8_t len);
void snFlushRx();
int snReadPayload(uint8_t* buf, uint8_t len);
bool isNoise(const uint8_t* buf, int len);

#endif // NRF24_COMMON_H
