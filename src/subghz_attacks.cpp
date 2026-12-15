// ═══════════════════════════════════════════════════════════════════════════
// HaleHound-CYD SubGHz Attack Modules Implementation
// CC1101 Signal Capture & Replay with RMT Hardware Timing
// Created: 2026-02-06
// ═══════════════════════════════════════════════════════════════════════════

#include "subghz_attacks.h"
#include "shared.h"
#include "touch_buttons.h"
#include "utils.h"
#include "spi_manager.h"
#include "icon.h"
#include "skull_bg.h"
#include <EEPROM.h>
#include <arduinoFFT.h>

#include "subghz/subghz_common.h"
