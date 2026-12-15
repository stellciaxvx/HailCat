// ═══════════════════════════════════════════════════════════════════════════
// HaleHound-CYD NRF24 Attack Modules Implementation
// FULL IMPLEMENTATIONS - Ported from ESP32-DIV v2.5 HaleHound Edition
// Created: 2026-02-06
// Updated: 2026-02-07 - Full implementation port
// ═══════════════════════════════════════════════════════════════════════════
//
// NRF24 PIN CONFIGURATION:
//   Standard CYD: CE=GPIO16, CSN=GPIO4
//   NM-RF-Hat:    CE=GPIO22, CSN=GPIO27 (shared with CC1101 via hat switch)
//   SCK = GPIO18 (shared SPI)
//   MOSI = GPIO23 (shared SPI)
//   MISO = GPIO19 (shared SPI)
//   VCC = 3.3V (add 10uF capacitor!)
//
// ═══════════════════════════════════════════════════════════════════════════

#include "nrf24_attacks.h"
#include "nrf24_config.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "icon.h"
#include <SPI.h>

#include "nrf24/nrf24_common.h"
