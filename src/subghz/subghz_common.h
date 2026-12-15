#ifndef SUBGHZ_COMMON_H
#define SUBGHZ_COMMON_H

#include <Arduino.h>
#include "cyd_config.h"
#include "shared.h"
#include "subghz_attacks.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "spi_manager.h"
#include "icon.h"
#include "skull_bg.h"
#include <EEPROM.h>
#include <arduinoFFT.h>

// ===========================================================================
// HailCat subghz shared preamble - declarations (Stage 4 split).
// ===========================================================================

// ── Shared state and helpers (definitions in subghz_common.cpp) ──
void cc1101PaSetTx();
void cc1101PaSetRx();
void cc1101PaSetIdle();
void cc1101Init();
void cc1101Cleanup();

#endif // SUBGHZ_COMMON_H
