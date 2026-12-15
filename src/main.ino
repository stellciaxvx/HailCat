// ═══════════════════════════════════════════════════════════════════════════
// HailCat Main Firmware
// ESP32 Cheap Yellow Display Edition
// v3.4.0 — Replace CYD 3.5" with E32R35T, fix touch, scale GPS for 320x480
// Created: 2026-02-06
// ═══════════════════════════════════════════════════════════════════════════
//
// Hardware:
//   - CYD ESP32-2432S028 (2.8") or ESP32-3248S035 (3.5")
//   - CC1101 SubGHz Radio (Optional - shows stub if not available)
//   - NRF24L01+PA+LNA 2.4GHz Radio (Optional - shows stub if not available)
//   - LiPo Battery + USB-C Boost Converter
//
// Based on ESP32-DIV HaleHound Edition by Jesse (JesseCHale)
// GitHub: github.com/JesseCHale/ESP32-DIV
//
// ═══════════════════════════════════════════════════════════════════════════

#include <SPI.h>
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include <SD.h>

// HaleHound-CYD modules
#include "cyd_config.h"
#include "shared.h"
#include "ui/ui_state.h"
#include "ui/menu.h"
#include "ui/touch_routing.h"
#include "ui/settings_screens.h"
#include "ui/device_info.h"
#include "ui/hidden_page.h"
#include "utils.h"
#include "touch_buttons.h"
#include "spi_manager.h"
#include "subconfig.h"
#include "nrf24_config.h"
#include "icon.h"
#include "skull_bg.h"

// Attack modules
#include "wifi_attacks.h"
#include "bluetooth_attacks.h"
#include "subghz_attacks.h"
#include "nrf24_attacks.h"
#include "gps_module.h"
#include "serial_monitor.h"
#include "firmware_update.h"
#include "wardriving_screen.h"
#include "eapol_capture.h"
#include "karma_attack.h"
#include "saved_captures.h"
#include "radio_test.h"
#include "iot_recon.h"
#include "loot_manager.h"
#include "rfid_attacks.h"
#include "jam_detect.h"

// ═══════════════════════════════════════════════════════════════════════════
// GLOBAL OBJECTS
// ═══════════════════════════════════════════════════════════════════════════

TFT_eSPI tft = TFT_eSPI();

// Menu state - matches original ESP32-DIV
bool in_sub_menu = false;
bool feature_active = false;
bool submenu_initialized = false;
bool is_main_menu = false;
bool feature_exit_requested = false;

// VALHALLA Protocol — Liability disclaimer + blue team mode
bool disclaimer_accepted = false;   // Legal disclaimer accepted (persisted in EEPROM)
bool blue_team_mode = false;        // VALHALLA blue team mode active (persisted in EEPROM)

// CC1101 PA Module — E07-433M20S support (TX_EN/RX_EN control)
bool cc1101_pa_module = false;      // E07 PA module active (persisted in EEPROM)

// ═══════════════════════════════════════════════════════════════════════════
// PIN LOCK SCREEN - Blocks until correct PIN entered
// ═══════════════════════════════════════════════════════════════════════════

void showPinLockScreen() {
    // Numpad layout: 3 columns x 4 rows — big touch-friendly buttons
    // [1] [2] [3]
    // [4] [5] [6]
    // [7] [8] [9]
    // [CLR] [0] [OK]
    const int btnW = 68;                                        // Wide buttons
    const int btnH = 38;                                        // Tall enough to tap
    const int gapX = 4;                                         // Tight horizontal gaps
    const int gapY = 4;                                         // Tight vertical gaps
    const int padX = (SCREEN_WIDTH - (3 * btnW + 2 * gapX)) / 2;  // Auto-center horizontally
    const int padY = 138;                                       // Below digit boxes
    const char* labels[12] = {"1","2","3","4","5","6","7","8","9","CLR","0","OK"};

    // Digit box layout — 4 individual boxes centered
    const int boxW = 36;
    const int boxH = 40;
    const int boxGap = 10;
    const int boxTotalW = 4 * boxW + 3 * boxGap;
    const int boxStartX = (SCREEN_WIDTH - boxTotalW) / 2;
    const int boxY = 68;

    uint8_t entered[4] = {0, 0, 0, 0};
    int digitCount = 0;

    auto drawDigitBoxes = [&]() {
        for (int d = 0; d < 4; d++) {
            int bx = boxStartX + d * (boxW + boxGap);
            // Clear box interior
            tft.fillRoundRect(bx, boxY, boxW, boxH, 4, HALEHOUND_DARK);
            // Box border — highlight filled ones
            if (d < digitCount) {
                tft.drawRoundRect(bx, boxY, boxW, boxH, 4, HALEHOUND_HOTPINK);
            } else {
                tft.drawRoundRect(bx, boxY, boxW, boxH, 4, HALEHOUND_MAGENTA);
            }
            // Character — star or underscore
            tft.setTextSize(3);
            tft.setTextColor(HALEHOUND_HOTPINK);
            int charW = 18;  // textSize 3 char width
            tft.setCursor(bx + (boxW - charW) / 2, boxY + 10);
            tft.print(d < digitCount ? "*" : "_");
        }
    };

    auto drawPinScreen = [&]() {
        tft.fillScreen(TFT_BLACK);

        // Skull watermark — very dark, subtle
        tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x1841);

        // Double border — HaleHound signature
        tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, HALEHOUND_VIOLET);
        tft.drawRect(4, 4, SCREEN_WIDTH - 8, SCREEN_HEIGHT - 8, HALEHOUND_MAGENTA);

        // LOCKED title — Nosifer glitch
        drawGlitchTitle(48, "LOCKED");

        // Separator line below title
        tft.drawLine(20, 55, SCREEN_WIDTH - 20, 55, HALEHOUND_VIOLET);

        // 4 digit boxes
        drawDigitBoxes();

        // Separator above numpad
        tft.drawLine(20, boxY + boxH + 10, SCREEN_WIDTH - 20, boxY + boxH + 10, HALEHOUND_VIOLET);

        // Draw numpad buttons
        for (int i = 0; i < 12; i++) {
            int col = i % 3;
            int row = i / 3;
            int bx = padX + col * (btnW + gapX);
            int by = padY + row * (btnH + gapY);

            // CLR and OK get different styling
            if (i == 9 || i == 11) {
                tft.fillRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_DARK);
                tft.drawRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_VIOLET);
                tft.setTextSize(1);
                tft.setTextColor(HALEHOUND_MAGENTA);
                int tw = strlen(labels[i]) * 6;
                tft.setCursor(bx + (btnW - tw) / 2, by + 15);
                tft.print(labels[i]);
            } else {
                tft.fillRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_DARK);
                tft.drawRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_MAGENTA);
                // Single digit — center with textSize 2
                tft.setTextSize(2);
                tft.setTextColor(HALEHOUND_HOTPINK);
                int tw = 12;  // One char at textSize 2
                tft.setCursor(bx + (btnW - tw) / 2, by + 11);
                tft.print(labels[i]);
            }
        }
    };

    drawPinScreen();

    while (true) {
        touchButtonsUpdate();

        if (!isTouched()) {
            delay(30);
            continue;
        }

        // Check which button was tapped
        bool tapped = false;
        for (int i = 0; i < 12; i++) {
            int col = i % 3;
            int row = i / 3;
            int bx = padX + col * (btnW + gapX);
            int by = padY + row * (btnH + gapY);

            if (isTouchInArea(bx, by, btnW, btnH)) {
                tapped = true;

                if (i == 9) {
                    // CLR — clear all entered digits
                    digitCount = 0;
                    drawDigitBoxes();
                } else if (i == 11) {
                    // OK — verify PIN
                    if (digitCount == 4) {
                        uint16_t enteredPin = entered[0] * 1000 + entered[1] * 100 + entered[2] * 10 + entered[3];
                        if (enteredPin == device_pin) {
                            // Correct — unlock and return
                            device_locked = false;
                            return;
                        } else {
                            // Wrong PIN — flash red, shake effect
                            for (int flash = 0; flash < 3; flash++) {
                                for (int d = 0; d < 4; d++) {
                                    int fbx = boxStartX + d * (boxW + boxGap);
                                    tft.drawRoundRect(fbx, boxY, boxW, boxH, 4, TFT_RED);
                                }
                                delay(100);
                                for (int d = 0; d < 4; d++) {
                                    int fbx = boxStartX + d * (boxW + boxGap);
                                    tft.drawRoundRect(fbx, boxY, boxW, boxH, 4, HALEHOUND_DARK);
                                }
                                delay(100);
                            }
                            digitCount = 0;
                            drawDigitBoxes();
                        }
                    }
                } else {
                    // Digit button (0-9)
                    if (digitCount < 4) {
                        int digit = (i == 10) ? 0 : (i + 1);
                        entered[digitCount] = digit;
                        digitCount++;
                        // Redraw just the digit boxes
                        drawDigitBoxes();
                    }
                }
                break;
            }
        }

        if (tapped) {
            delay(200);  // Debounce
        }
    }
}

// Helper: PIN entry screen used by pinSetupLoop — returns entered 4-digit PIN, or -1 if cancelled
int pinEntryScreen(const char* title) {
    // Layout: icon bar (0-36) → title → digit boxes → numpad → bottom
    // All auto-centered on 240px width

    // Numpad buttons — readable digits, good touch targets
    const int btnW = 66;
    const int btnH = 40;
    const int gapX = 6;
    const int gapY = 4;
    const int padX = (SCREEN_WIDTH - (3 * btnW + 2 * gapX)) / 2;
    const int padY = 128;
    const char* labels[12] = {"1","2","3","4","5","6","7","8","9","CLR","0","OK"};

    // 4 digit boxes
    const int boxW = 32;
    const int boxH = 34;
    const int boxGap = 10;
    const int boxTotalW = 4 * boxW + 3 * boxGap;
    const int boxStartX = (SCREEN_WIDTH - boxTotalW) / 2;
    const int boxY = 76;

    uint8_t entered[4] = {0, 0, 0, 0};
    int digitCount = 0;

    auto drawDigitBoxes = [&]() {
        for (int d = 0; d < 4; d++) {
            int bx = boxStartX + d * (boxW + boxGap);
            tft.fillRoundRect(bx, boxY, boxW, boxH, 4, HALEHOUND_DARK);
            tft.drawRoundRect(bx, boxY, boxW, boxH, 4,
                d < digitCount ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA);
            // Star or underscore — textSize 2, centered in box
            tft.setTextSize(2);
            tft.setTextColor(HALEHOUND_HOTPINK);
            tft.setCursor(bx + (boxW - 12) / 2, boxY + 9);
            tft.print(d < digitCount ? "*" : "_");
        }
    };

    auto drawScreen = [&]() {
        tft.fillScreen(TFT_BLACK);
        drawInoIconBar();

        // Title — plain text, centered, clean
        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_HOTPINK);
        int tw = strlen(title) * 6;
        tft.setCursor((SCREEN_WIDTH - tw) / 2, 44);
        tft.print(title);

        // Separator below title
        tft.drawLine(30, 56, SCREEN_WIDTH - 30, 56, HALEHOUND_VIOLET);

        // Hint text
        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_GUNMETAL);
        const char* hint = "Enter 4-digit PIN";
        int hw = strlen(hint) * 6;
        tft.setCursor((SCREEN_WIDTH - hw) / 2, 62);
        tft.print(hint);

        // 4 digit boxes
        drawDigitBoxes();

        // Separator above numpad
        tft.drawLine(30, boxY + boxH + 6, SCREEN_WIDTH - 30, boxY + boxH + 6, HALEHOUND_VIOLET);

        // Numpad buttons
        for (int i = 0; i < 12; i++) {
            int col = i % 3;
            int row = i / 3;
            int bx = padX + col * (btnW + gapX);
            int by = padY + row * (btnH + gapY);

            if (i == 9 || i == 11) {
                // CLR / OK — violet accent, textSize 1
                tft.fillRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_DARK);
                tft.drawRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_VIOLET);
                tft.setTextSize(1);
                tft.setTextColor(HALEHOUND_MAGENTA);
                int ltw = strlen(labels[i]) * 6;
                tft.setCursor(bx + (btnW - ltw) / 2, by + 16);
                tft.print(labels[i]);
            } else {
                // Digit buttons — textSize 2 for readable numbers
                tft.fillRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_DARK);
                tft.drawRoundRect(bx, by, btnW, btnH, 5, HALEHOUND_MAGENTA);
                tft.setTextSize(2);
                tft.setTextColor(HALEHOUND_HOTPINK);
                tft.setCursor(bx + (btnW - 12) / 2, by + 12);
                tft.print(labels[i]);
            }
        }
    };

    drawScreen();

    while (true) {
        touchButtonsUpdate();

        // Back button — cancel
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            return -1;
        }

        if (!isTouched()) {
            delay(30);
            continue;
        }

        bool tapped = false;
        for (int i = 0; i < 12; i++) {
            int col = i % 3;
            int row = i / 3;
            int bx = padX + col * (btnW + gapX);
            int by = padY + row * (btnH + gapY);

            if (isTouchInArea(bx, by, btnW, btnH)) {
                tapped = true;

                if (i == 9) {
                    digitCount = 0;
                    drawDigitBoxes();
                } else if (i == 11) {
                    if (digitCount == 4) {
                        return entered[0] * 1000 + entered[1] * 100 + entered[2] * 10 + entered[3];
                    }
                } else {
                    if (digitCount < 4) {
                        int digit = (i == 10) ? 0 : (i + 1);
                        entered[digitCount] = digit;
                        digitCount++;
                        drawDigitBoxes();
                    }
                }
                break;
            }
        }

        if (tapped) {
            delay(200);
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// PIN SETUP LOOP - Settings menu handler for Set PIN
// ═══════════════════════════════════════════════════════════════════════════

void pinSetupLoop() {
    auto drawPinMenu = [&]() {
        tft.fillScreen(TFT_BLACK);
        drawStatusBar();
        drawInoIconBar();

        drawGlitchTitle(65, "SET PIN");

        // Separator
        tft.drawLine(20, 72, SCREEN_WIDTH - 20, 72, HALEHOUND_VIOLET);

        // Current status — small text, centered
        tft.setTextSize(1);
        tft.setTextColor(pin_enabled ? HALEHOUND_HOTPINK : HALEHOUND_GUNMETAL);
        const char* statusText = pin_enabled ? "PIN LOCK: ENABLED" : "PIN LOCK: DISABLED";
        int sw = strlen(statusText) * 6;
        tft.setCursor((SCREEN_WIDTH - sw) / 2, 82);
        tft.print(statusText);

        // Toggle button
        int btnY = 105;
        int btnW2 = SCREEN_WIDTH - 60;
        int btnX = 30;
        tft.fillRoundRect(btnX, btnY, btnW2, 32, 5, HALEHOUND_DARK);
        tft.drawRoundRect(btnX, btnY, btnW2, 32, 5, HALEHOUND_MAGENTA);
        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_HOTPINK);
        const char* toggleText = pin_enabled ? "DISABLE PIN" : "ENABLE PIN";
        int tw = strlen(toggleText) * 6;
        tft.setCursor(btnX + (btnW2 - tw) / 2, btnY + 12);
        tft.print(toggleText);

        // Change PIN button (only if enabled)
        if (pin_enabled) {
            int btn2Y = 150;
            tft.fillRoundRect(btnX, btn2Y, btnW2, 32, 5, HALEHOUND_DARK);
            tft.drawRoundRect(btnX, btn2Y, btnW2, 32, 5, HALEHOUND_MAGENTA);
            tft.setTextSize(1);
            tft.setTextColor(HALEHOUND_HOTPINK);
            const char* changeText = "CHANGE PIN";
            tw = strlen(changeText) * 6;
            tft.setCursor(btnX + (btnW2 - tw) / 2, btn2Y + 12);
            tft.print(changeText);
        }
    };

    drawPinMenu();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            break;
        }

        int btnW2 = SCREEN_WIDTH - 60;

        // Toggle button
        if (isTouchInArea(30, 105, btnW2, 32)) {
            delay(200);

            if (pin_enabled) {
                // Disabling — verify current PIN first
                int entered = pinEntryScreen("VERIFY");
                if (entered == -1) {
                    drawPinMenu();
                    continue;
                }
                if ((uint16_t)entered == device_pin) {
                    pin_enabled = false;
                    device_pin = 0;
                    device_locked = false;
                    saveSettings();
                    drawPinMenu();
                } else {
                    tft.fillScreen(TFT_RED);
                    drawCenteredText(150, "WRONG PIN", TFT_WHITE, 1);
                    delay(600);
                    drawPinMenu();
                }
            } else {
                // Enabling — enter new PIN
                int newPin = pinEntryScreen("NEW PIN");
                if (newPin == -1) {
                    drawPinMenu();
                    continue;
                }

                // Confirm PIN
                int confirm = pinEntryScreen("CONFIRM");
                if (confirm == -1) {
                    drawPinMenu();
                    continue;
                }

                if (newPin == confirm) {
                    device_pin = (uint16_t)newPin;
                    pin_enabled = true;
                    saveSettings();
                    drawPinMenu();
                } else {
                    tft.fillScreen(TFT_RED);
                    drawCenteredText(150, "MISMATCH", TFT_WHITE, 1);
                    delay(600);
                    drawPinMenu();
                }
            }
            continue;
        }

        // Change PIN button (only active when enabled)
        if (pin_enabled && isTouchInArea(30, 150, btnW2, 32)) {
            delay(200);

            // Verify current PIN
            int current = pinEntryScreen("CURRENT");
            if (current == -1) {
                drawPinMenu();
                continue;
            }
            if ((uint16_t)current != device_pin) {
                tft.fillScreen(TFT_RED);
                drawCenteredText(150, "WRONG PIN", TFT_WHITE, 2);
                delay(600);
                drawPinMenu();
                continue;
            }

            // Enter new PIN
            int newPin = pinEntryScreen("NEW PIN");
            if (newPin == -1) {
                drawPinMenu();
                continue;
            }

            // Confirm
            int confirm = pinEntryScreen("CONFIRM");
            if (confirm == -1) {
                drawPinMenu();
                continue;
            }

            if (newPin == confirm) {
                device_pin = (uint16_t)newPin;
                saveSettings();
                drawPinMenu();
            } else {
                tft.fillScreen(TFT_RED);
                drawCenteredText(150, "MISMATCH", TFT_WHITE, 2);
                delay(600);
                drawPinMenu();
            }
            continue;
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// VALHALLA PROTOCOL — Legal Disclaimer + Blue Team Mode + Panic Button
// ═══════════════════════════════════════════════════════════════════════════

// Check if offensive functions are allowed
bool isOffensiveAllowed() {
    if (blue_team_mode) return false;
    return disclaimer_accepted;
}

// ─── Blue Team Blocked Screen (2-second overlay) ────────────────────────
void showBlueTeamBlockedScreen() {
    tft.fillScreen(TFT_BLACK);

    // Skull watermark — very dark
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x1841);

    // Double border
    tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, VALHALLA_BLUE);
    tft.drawRect(4, 4, SCREEN_WIDTH - 8, SCREEN_HEIGHT - 8, HALEHOUND_VIOLET);

    // Title — glitch in electric blue
    drawGlitchTitle(SCALE_Y(100), "BLUE TEAM");
    drawGlitchStatus(SCALE_Y(125), "MODE ACTIVE", HALEHOUND_VIOLET);

    // Info text
    drawCenteredText(SCALE_Y(160), "Offensive functions disabled", HALEHOUND_MAGENTA, 1);
    drawCenteredText(SCALE_Y(180), "VALHALLA protocol engaged", HALEHOUND_GUNMETAL, 1);

    // Hint to unlock
    drawCenteredText(SCALE_Y(220), "Tap offensive tool to unlock", HALEHOUND_GUNMETAL, 1);
    drawCenteredText(SCALE_Y(235), "via disclaimer acceptance", HALEHOUND_GUNMETAL, 1);

    delay(2000);
}

// ─── Legal Disclaimer Screen ────────────────────────────────────────────
// Returns true if user accepted, false if declined
bool showDisclaimerScreen() {
    // Disclaimer text lines
    const char* disclaimerLines[] = {
        "This device contains offensive",
        "security tools. By proceeding",
        "you accept FULL personal",
        "liability for all actions.",
        "",
        "Unauthorized use of jamming,",
        "deauth, replay, and exploit",
        "tools violates federal law.",
        "",
        "Use ONLY on systems you own",
        "or have written permission",
        "to test.",
        "",
        "47 U.S.C. 333 - Jamming",
        "18 U.S.C. 1030 - CFAA",
        "",
        "YOU HAVE BEEN WARNED."
    };
    const int numLines = 17;
    const int visibleLines = 5;
    const int lineHeight = 12;
    int scrollOffset = 0;
    int maxScroll = numLines - visibleLines;
    if (maxScroll < 0) maxScroll = 0;

    // Text area Y bounds
    const int textAreaY = SCALE_Y(210);
    const int textAreaH = visibleLines * lineHeight;

    auto drawDisclaimerPage = [&]() {
        tft.fillScreen(TFT_BLACK);

        // Skull watermark — very dark
        tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x1841);

        // Double border — violet outer, magenta inner
        tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, HALEHOUND_VIOLET);
        tft.drawRect(4, 4, SCREEN_WIDTH - 8, SCREEN_HEIGHT - 8, HALEHOUND_MAGENTA);

        // Disclaimer skull centered at top
        int skullX = (SCREEN_WIDTH - 120) / 2;
        tft.drawBitmap(skullX, SCALE_Y(10), bitmap_disclaimer_skull, 120, 160, VALHALLA_BLUE);

        // Title — glitch Nosifer
        drawGlitchTitle(SCALE_Y(175), "LIABILITY");
        drawGlitchStatus(SCALE_Y(195), "DISCLAIMER", HALEHOUND_VIOLET);

        // Separator line
        tft.drawLine(20, SCALE_Y(205), SCREEN_WIDTH - 20, SCALE_Y(205), HALEHOUND_VIOLET);
    };

    auto drawTextArea = [&]() {
        // Clear text area
        tft.fillRect(8, textAreaY, SCREEN_WIDTH - 16, textAreaH, TFT_BLACK);

        tft.setTextSize(1);
        for (int i = 0; i < visibleLines && (scrollOffset + i) < numLines; i++) {
            int lineIdx = scrollOffset + i;
            const char* line = disclaimerLines[lineIdx];

            // Legal citations in violet, rest in magenta
            bool isCitation = (strstr(line, "U.S.C.") != NULL);
            bool isWarning = (strcmp(line, "YOU HAVE BEEN WARNED.") == 0);

            if (isCitation) {
                tft.setTextColor(HALEHOUND_VIOLET, TFT_BLACK);
            } else if (isWarning) {
                tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
            } else {
                tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            }

            // Center each line
            int tw = strlen(line) * 6;
            int tx = (SCREEN_WIDTH - tw) / 2;
            if (tx < 8) tx = 8;
            tft.setCursor(tx, textAreaY + i * lineHeight);
            tft.print(line);
        }

        // Scroll indicator
        if (maxScroll > 0) {
            tft.setTextSize(1);
            tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
            if (scrollOffset < maxScroll) {
                tft.setCursor(SCREEN_WIDTH - 20, textAreaY + textAreaH - 10);
                tft.print("v");
            }
            if (scrollOffset > 0) {
                tft.setCursor(SCREEN_WIDTH - 20, textAreaY);
                tft.print("^");
            }
        }
    };

    // Button dimensions (shared between draw and touch)
    const int dBtnW = SCALE_W(95);
    const int dBtnH = SCALE_H(32);
    const int dBtnY = SCALE_Y(282);
    const int dAcceptX = SCALE_X(15);
    const int dDeclineX = SCREEN_WIDTH - dBtnW - SCALE_X(15);

    auto drawButtons = [&]() {
        // Separator above buttons
        tft.drawLine(20, SCALE_Y(275), SCREEN_WIDTH - 20, SCALE_Y(275), HALEHOUND_VIOLET);

        // ACCEPT button — left side
        tft.fillRoundRect(dAcceptX, dBtnY, dBtnW, dBtnH, 5, HALEHOUND_DARK);
        tft.drawRoundRect(dAcceptX, dBtnY, dBtnW, dBtnH, 5, VALHALLA_PURPLE);
        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setCursor(dAcceptX + 20, dBtnY + (dBtnH - 8) / 2);
        tft.print("ACCEPT");

        // DECLINE button — right side
        tft.fillRoundRect(dDeclineX, dBtnY, dBtnW, dBtnH, 5, HALEHOUND_DARK);
        tft.drawRoundRect(dDeclineX, dBtnY, dBtnW, dBtnH, 5, HALEHOUND_GUNMETAL);
        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_GUNMETAL);
        tft.setCursor(dDeclineX + 15, dBtnY + (dBtnH - 8) / 2);
        tft.print("DECLINE");
    };

    drawDisclaimerPage();
    drawTextArea();
    drawButtons();

    // Auto-scroll timer
    unsigned long lastAutoScroll = millis();
    const unsigned long autoScrollInterval = 3000;  // 3 seconds per scroll

    while (true) {
        touchButtonsUpdate();

        // BOOT button = decline
        if (buttonPressed(BTN_BOOT)) {
            delay(200);
            return false;
        }

        // Auto-scroll
        if (maxScroll > 0 && scrollOffset < maxScroll) {
            if (millis() - lastAutoScroll > autoScrollInterval) {
                scrollOffset++;
                drawTextArea();
                lastAutoScroll = millis();
            }
        }

        // Touch handling
        uint16_t tx, ty;
        if (getTouchPoint(&tx, &ty)) {
            consumeTouch();

            // ACCEPT button
            if (tx >= dAcceptX && tx <= dAcceptX + dBtnW && ty >= dBtnY && ty <= dBtnY + dBtnH) {
                // Flash button
                tft.fillRoundRect(dAcceptX, dBtnY, dBtnW, dBtnH, 5, VALHALLA_PURPLE);
                tft.setTextColor(TFT_WHITE);
                tft.setCursor(dAcceptX + 20, dBtnY + (dBtnH - 8) / 2);
                tft.print("ACCEPT");
                delay(300);

                disclaimer_accepted = true;
                if (blue_team_mode) {
                    blue_team_mode = false;
                }
                saveSettings();
                return true;
            }

            // DECLINE button
            if (tx >= dDeclineX && tx <= dDeclineX + dBtnW && ty >= dBtnY && ty <= dBtnY + dBtnH) {
                delay(200);
                return false;
            }

            // Scroll down — tap bottom half of text area
            if (ty >= textAreaY && ty <= textAreaY + textAreaH) {
                if (ty > textAreaY + textAreaH / 2 && scrollOffset < maxScroll) {
                    scrollOffset++;
                    drawTextArea();
                    lastAutoScroll = millis();
                } else if (ty <= textAreaY + textAreaH / 2 && scrollOffset > 0) {
                    scrollOffset--;
                    drawTextArea();
                    lastAutoScroll = millis();
                }
                delay(200);
            }
        }

        delay(30);
    }
}

// ─── SD Card Recursive Wipe ─────────────────────────────────────────────
void recursiveDeleteSD(File dir) {
    while (true) {
        File entry = dir.openNextFile();
        if (!entry) break;

        if (entry.isDirectory()) {
            recursiveDeleteSD(entry);
            SD.rmdir(entry.path());   // path() = full path; name() = filename only (broken!)
        } else {
            SD.remove(entry.path());  // path() = full path; name() = filename only (broken!)
        }
        entry.close();
    }
}

// ─── VALHALLA Protocol Activation ───────────────────────────────────────
void activateValhalla() {
    // Phase 1: Confirmation screen
    tft.fillScreen(TFT_BLACK);

    // Skull watermark — dark red
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x1841);

    // Double border — violet + electric blue
    tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, HALEHOUND_VIOLET);
    tft.drawRect(4, 4, SCREEN_WIDTH - 8, SCREEN_HEIGHT - 8, VALHALLA_BLUE);

    // Disclaimer skull centered — pulsing red
    int skullX = (SCREEN_WIDTH - 120) / 2;
    tft.drawBitmap(skullX, SCALE_Y(10), bitmap_disclaimer_skull, 120, 160, TFT_RED);

    // Title
    drawGlitchTitle(SCALE_Y(175), "VALHALLA");
    drawGlitchStatus(SCALE_Y(195), "PROTOCOL", HALEHOUND_VIOLET);

    // Separator
    tft.drawLine(20, SCALE_Y(207), SCREEN_WIDTH - 20, SCALE_Y(207), TFT_RED);

    // Warning text
    drawCenteredText(SCALE_Y(215), "ACTIVATE SCORCHED EARTH?", HALEHOUND_HOTPINK, 1);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(SCALE_X(30), SCALE_Y(232));
    tft.print("- Wipe SD card");
    tft.setCursor(SCALE_X(30), SCALE_Y(244));
    tft.print("- Lock all offensive tools");
    tft.setCursor(SCALE_X(30), SCALE_Y(256));
    tft.print("- Enter Blue Team mode");

    // Separator
    tft.drawLine(20, SCALE_Y(268), SCREEN_WIDTH - 20, SCALE_Y(268), HALEHOUND_VIOLET);

    // HOLD TO CONFIRM button (left)
    int confirmX = SCALE_X(10);
    int confirmW = SCALE_W(130);
    int confirmH = SCALE_H(32);
    int confirmY = SCALE_Y(275);
    tft.fillRoundRect(confirmX, confirmY, confirmW, confirmH, 5, HALEHOUND_DARK);
    tft.drawRoundRect(confirmX, confirmY, confirmW, confirmH, 5, TFT_RED);
    tft.setTextSize(1);
    tft.setTextColor(TFT_RED);
    tft.setCursor(confirmX + 8, confirmY + (confirmH - 8) / 2);
    tft.print("HOLD 3s CONFIRM");

    // CANCEL button (right)
    int cancelX = SCALE_X(150);
    int cancelW = SCALE_W(80);
    int cancelH = SCALE_H(32);
    int cancelY = SCALE_Y(275);
    tft.fillRoundRect(cancelX, cancelY, cancelW, cancelH, 5, HALEHOUND_DARK);
    tft.drawRoundRect(cancelX, cancelY, cancelW, cancelH, 5, HALEHOUND_GUNMETAL);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(cancelX + 15, cancelY + (cancelH - 8) / 2);
    tft.print("CANCEL");

    // Hold-to-confirm logic
    // Use getTouchPoint() for initial detection, isStillTouched() during hold.
    unsigned long holdStart = 0;
    bool holding = false;
    const unsigned long holdDuration = 3000;  // 3 seconds

    while (true) {
        // BOOT button = cancel (direct GPIO — no touchButtonsUpdate needed)
        if (IS_BOOT_PRESSED()) {
            delay(200);
            return;
        }

        if (!holding) {
            // Waiting for initial touch — edge-triggered getTouchPoint()
            uint16_t tx, ty;
            bool touched = getTouchPoint(&tx, &ty);

            // Check CANCEL button
            if (touched && tx >= cancelX && tx <= cancelX + cancelW &&
                ty >= cancelY && ty <= cancelY + cancelH) {
                consumeTouch();
                delay(200);
                return;
            }

            // Check CONFIRM button — start hold
            if (touched && tx >= confirmX && tx <= confirmX + confirmW &&
                ty >= confirmY && ty <= confirmY + confirmH) {
                holdStart = millis();
                holding = true;
            }
        } else {
            // Holding — use level-triggered isStillTouched() to track finger
            if (!isStillTouched()) {
                // Finger lifted — reset hold
                holding = false;
                tft.fillRoundRect(confirmX, confirmY, confirmW, confirmH, 5, HALEHOUND_DARK);
                tft.drawRoundRect(confirmX, confirmY, confirmW, confirmH, 5, TFT_RED);
                tft.setTextSize(1);
                tft.setTextColor(TFT_RED);
                tft.setCursor(confirmX + 8, confirmY + (confirmH - 8) / 2);
                tft.print("HOLD 3s CONFIRM");
            } else {
                // Still touching — draw progress bar inside button
                unsigned long elapsed = millis() - holdStart;
                int progress = map(min(elapsed, holdDuration), 0, holdDuration, 0, confirmW - 4);
                tft.fillRect(confirmX + 2, confirmY + 2, progress, confirmH - 4, TFT_RED);

                // Re-draw text on top of progress
                tft.setTextSize(1);
                tft.setTextColor(TFT_WHITE);
                tft.setCursor(confirmX + 8, confirmY + (confirmH - 8) / 2);
                tft.print("HOLD 3s CONFIRM");

                if (elapsed >= holdDuration) {
                    // Confirmed! Flash white
                    tft.fillRoundRect(confirmX, confirmY, confirmW, confirmH, 5, TFT_WHITE);
                    delay(200);
                    break;  // Proceed to Phase 2
                }
            }
        }

        delay(30);
    }

    // Phase 2: Execution
    tft.fillScreen(TFT_BLACK);
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x4000);  // Dark red watermark
    tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, TFT_RED);

    drawGlitchTitle(SCALE_Y(60), "VALHALLA");

    // Progress bar
    int barX = 20;
    int barY = SCALE_Y(140);
    int barW = SCREEN_WIDTH - 40;
    int barH = SCALE_H(20);

    auto updateProgress = [&](int percent, const char* status) {
        // Status text
        tft.fillRect(barX, barY - SCALE_H(20), barW, SCALE_H(18), TFT_BLACK);
        tft.setTextSize(1);
        tft.setTextColor(HALEHOUND_HOTPINK);
        tft.setCursor(barX, barY - SCALE_H(18));
        tft.print(status);

        // Progress bar
        tft.drawRect(barX, barY, barW, barH, TFT_RED);
        int fillW = map(percent, 0, 100, 0, barW - 2);
        tft.fillRect(barX + 1, barY + 1, fillW, barH - 2, TFT_RED);
    };

    // Step 1: Wipe SD card
    updateProgress(10, "WIPING SD CARD...");
    if (SD.begin(SD_CS)) {
        File root = SD.open("/");
        if (root) {
            recursiveDeleteSD(root);
            root.close();
        }
        SD.end();
    }
    updateProgress(40, "SD CARD WIPED");
    delay(500);

    // Step 2: Clear disclaimer
    updateProgress(60, "LOCKING TOOLS...");
    disclaimer_accepted = false;
    delay(300);

    // Step 3: Set blue team mode
    updateProgress(80, "ENTERING BLUE TEAM...");
    blue_team_mode = true;
    delay(300);

    // Step 4: Save to EEPROM
    updateProgress(90, "SAVING STATE...");
    saveSettings();
    delay(300);

    updateProgress(100, "VALHALLA COMPLETE");
    delay(1000);

    // Step 5: Reboot
    drawCenteredText(SCALE_Y(200), "REBOOTING...", TFT_RED, 1);
    delay(500);
    ESP.restart();
}

// ═══════════════════════════════════════════════════════════════════════════
// MAIN BUTTON/TOUCH HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void handleButtons() {
    // Screen sleep check — disabled while a feature is active (jammers, attacks, etc.)
    if (screen_timeout_seconds > 0 && !screen_asleep && !feature_active) {
        if (millis() - last_interaction_time > (unsigned long)screen_timeout_seconds * 1000) {
            ledcWrite(0, 0);
            screen_asleep = true;
            if (pin_enabled) device_locked = true;
        }
    }

    // Wake on any touch or button press — eat the input
    if (screen_asleep) {
        touchButtonsUpdate();
        if (isTouched() || isBootButtonPressed()) {
            screen_asleep = false;
            ledcWrite(0, brightness_level);
            last_interaction_time = millis();
            if (device_locked) {
                showPinLockScreen();
                // Restore correct screen based on navigation state
                if (in_sub_menu) {
                    submenu_initialized = false;
                    displaySubmenu();
                } else {
                    menu_initialized = false;
                    displayMenu();
                }
            }
            delay(300);
        }
        return;
    }

    if (in_sub_menu) {
        switch (current_menu_index) {
            case 0: handleWiFiSubmenuTouch(); break;
            case 1: handleBluetoothSubmenuTouch(); break;
            case 2: handleNRFSubmenuTouch(); break;
            case 3: handleSubGHzSubmenuTouch(); break;
            case 4: handleRFIDSubmenuTouch(); break;
            case 5: handleJamDetectSubmenuTouch(); break;
            case 6: handleSIGINTSubmenuTouch(); break;
            case 7: handleToolsSubmenuTouch(); break;
            case 8: handleSettingsSubmenuTouch(); break;
            case 9: handleAboutPage(); break;
            default: break;
        }
    } else {
        // Main menu touch handling
        touchButtonsUpdate();

        // VALHALLA / BLUE TEAM banner tap — bottom bar
        {
            int barY = SCREEN_HEIGHT - 22;
            if (isTouchInArea(2, barY, SCREEN_WIDTH - 4, 20)) {
                consumeTouch();
                // Flash border to hotpink on tap
                tft.drawRect(2, barY, SCREEN_WIDTH - 4, 20, HALEHOUND_HOTPINK);
                tft.drawRect(4, barY + 2, SCREEN_WIDTH - 8, 16, HALEHOUND_HOTPINK);
                delay(150);
                activateValhalla();
                // If cancelled, redraw menu
                menu_initialized = false;
                displayMenu();
                delay(200);
                return;
            }
        }

        // Lock icon tap — manual lock (top-right corner)
        if (pin_enabled && isTouchInArea(SCREEN_WIDTH - 28, 0, 28, 22)) {
            device_locked = true;
            ledcWrite(0, 0);
            screen_asleep = true;
            last_interaction_time = millis();
            delay(200);
            return;
        }

        // Check touch on menu items
        for (int i = 0; i < NUM_MENU_ITEMS; i++) {
            int column = (i < 5) ? 0 : 1;
            int row = (i < 5) ? i : (i - 5);
            int x_position = (column == 0) ? X_OFFSET_LEFT : X_OFFSET_RIGHT;
            int y_position = Y_START + row * Y_SPACING;

            if (isTouchInArea(x_position, y_position, 100, 60)) {
                current_menu_index = i;
                last_interaction_time = millis();
                displayMenu();
                delay(150);

                // Enter submenu
                updateActiveSubmenu();
                if (active_submenu_items && active_submenu_size > 0) {
                    current_submenu_index = 0;
                    in_sub_menu = true;
                    submenu_initialized = false;
                    displaySubmenu();
                }
                break;
            }
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SPLASH SCREEN
// ═══════════════════════════════════════════════════════════════════════════

void showSplash() {
    tft.fillScreen(HALEHOUND_BLACK);

    // Draw border
    tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, HALEHOUND_VIOLET);
    tft.drawRect(4, 4, SCREEN_WIDTH - 8, SCREEN_HEIGHT - 8, HALEHOUND_MAGENTA);

    // Skull splatter watermark - full screen
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x2945);  // Dark cyan watermark (brightened for all panel variants)

#ifdef CYD_35
    // Title — glitch effect (scaled for 480px height)
    drawGlitchTitle(120, "HALEHOUND");

    // Subtitle — shows CYD or CYD-HAT so user knows which firmware they flashed
    drawGlitchStatus(170, FW_EDITION, HALEHOUND_MAGENTA);

    // Version
    tft.setTextSize(1);
    drawCenteredText(200, FW_VERSION, HALEHOUND_HOTPINK, 1);

    // Board info
    drawCenteredText(215, CYD_BOARD_NAME, HALEHOUND_HOTPINK, 1);
#else
    // Title — glitch effect
    drawGlitchTitle(80, "HALEHOUND");

    // Subtitle — shows CYD or CYD-HAT so user knows which firmware they flashed
    drawGlitchStatus(110, FW_EDITION, HALEHOUND_MAGENTA);

    // Version
    tft.setTextSize(1);
    drawCenteredText(130, FW_VERSION, HALEHOUND_HOTPINK, 1);

    // Board info
    drawCenteredText(140, CYD_BOARD_NAME, HALEHOUND_HOTPINK, 1);
#endif

    // Credits
    drawCenteredText(SCREEN_HEIGHT - 40, "by JesseCHale", HALEHOUND_VIOLET, 1);
    drawCenteredText(SCREEN_HEIGHT - 25, "github.com/JesseCHale", HALEHOUND_VIOLET, 1);
}

// ═══════════════════════════════════════════════════════════════════════════
// BOOT DIAGNOSTICS — Shows radio/SPI status on TFT (works without serial)
// ═══════════════════════════════════════════════════════════════════════════

void runBootDiagnostics() {
    tft.fillScreen(TFT_BLACK);
    tft.setTextSize(1);
    int y = 5;

    // Title
    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.setCursor(30, y);
    tft.print("=== BOOT DIAGNOSTICS ===");
    y += 18;

    // SPI bus info
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setCursor(5, y);
    tft.printf("SPI Bus: SCK=%d MISO=%d MOSI=%d", VSPI_SCK, VSPI_MISO, VSPI_MOSI);
    y += 16;

    // ── NRF24 TEST ──────────────────────────────────────────────
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(5, y);
    tft.printf("NRF24: CE=%d CSN=%d", NRF24_CE, NRF24_CSN);
    y += 12;

    // Deselect all CS pins
    pinMode(SD_CS, OUTPUT);       digitalWrite(SD_CS, HIGH);
    pinMode(CC1101_CS, OUTPUT);   digitalWrite(CC1101_CS, HIGH);
    pinMode(NRF24_CSN, OUTPUT);   digitalWrite(NRF24_CSN, HIGH);
    pinMode(NRF24_CE, OUTPUT);    digitalWrite(NRF24_CE, LOW);

    // Fresh SPI init
    SPI.end();
    delay(10);
    SPI.begin(VSPI_SCK, VSPI_MISO, VSPI_MOSI);
    SPI.setFrequency(4000000);
    delay(10);

    // Try NRF24 STATUS register read — 3 attempts with increasing delays
    bool nrfFound = false;
    byte nrfStatus[3] = {0, 0, 0};
    int nrfDelays[] = {10, 100, 500};

    for (int attempt = 0; attempt < 3; attempt++) {
        delay(nrfDelays[attempt]);

        // NRF24 returns STATUS byte on first SPI transfer of any command
        digitalWrite(NRF24_CSN, LOW);
        delayMicroseconds(5);
        nrfStatus[attempt] = SPI.transfer(0x07);
        SPI.transfer(0xFF);
        digitalWrite(NRF24_CSN, HIGH);

        if (nrfStatus[attempt] != 0x00 && nrfStatus[attempt] != 0xFF) {
            nrfFound = true;
        }
    }

    // Show raw STATUS bytes from all 3 attempts
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setCursor(5, y);
    tft.printf("  RAW: 0x%02X  0x%02X  0x%02X", nrfStatus[0], nrfStatus[1], nrfStatus[2]);
    y += 12;

    tft.setCursor(5, y);
    if (nrfFound) {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.print("  >> NRF24 DETECTED");
        for (int i = 0; i < 3; i++) {
            if (nrfStatus[i] != 0x00 && nrfStatus[i] != 0xFF) {
                tft.printf(" (try %d +%dms)", i + 1, nrfDelays[i]);
                break;
            }
        }
    } else {
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.print("  >> NRF24 NOT FOUND");
    }
    y += 18;

    // ── CC1101 TEST ─────────────────────────────────────────────
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(5, y);
    tft.printf("CC1101: CS=%d GDO0=%d GDO2=%d", CC1101_CS, CC1101_GDO0, CC1101_GDO2);
    y += 12;

    // Reset SPI for ELECHOUSE library
    SPI.end();
    delay(10);

    // Deselect NRF24 before CC1101 test
    pinMode(NRF24_CSN, OUTPUT);
    digitalWrite(NRF24_CSN, HIGH);
    pinMode(SD_CS, OUTPUT);
    digitalWrite(SD_CS, HIGH);

    // Safe CC1101 check — ELECHOUSE library has blocking while(MISO)
    // loops that freeze forever if no CC1101 is connected
    bool cc1101Found = false;
    if (cc1101SafeCheck()) {
        ELECHOUSE_cc1101.setSpiPin(VSPI_SCK, VSPI_MISO, VSPI_MOSI, CC1101_CS);
        ELECHOUSE_cc1101.setGDO(CC1101_GDO0, CC1101_GDO2);
        cc1101Found = ELECHOUSE_cc1101.getCC1101();
    }

    tft.setCursor(5, y);
    if (cc1101Found) {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.print("  >> CC1101 DETECTED");
    } else {
        tft.setTextColor(TFT_RED, TFT_BLACK);
        tft.print("  >> CC1101 NOT FOUND");
    }
    y += 18;

    // ── SD CARD TEST ────────────────────────────────────────────
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.setCursor(5, y);
    tft.printf("SD Card: CS=%d", SD_CS);
    y += 12;

    SPI.end();
    delay(5);
    SPI.begin(VSPI_SCK, VSPI_MISO, VSPI_MOSI);
    pinMode(NRF24_CSN, OUTPUT);   digitalWrite(NRF24_CSN, HIGH);
    pinMode(CC1101_CS, OUTPUT);   digitalWrite(CC1101_CS, HIGH);

    // Send CMD0 (GO_IDLE) — card present returns 0x01
    digitalWrite(SD_CS, LOW);
    delayMicroseconds(5);
    for (int i = 0; i < 10; i++) SPI.transfer(0xFF);
    SPI.transfer(0x40);
    SPI.transfer(0x00);
    SPI.transfer(0x00);
    SPI.transfer(0x00);
    SPI.transfer(0x00);
    SPI.transfer(0x95);
    byte sdResp = SPI.transfer(0xFF);
    byte sdResp2 = SPI.transfer(0xFF);
    digitalWrite(SD_CS, HIGH);

    tft.setCursor(5, y);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.printf("  RESP: 0x%02X 0x%02X", sdResp, sdResp2);
    if (sdResp == 0x01) {
        tft.setTextColor(TFT_GREEN, TFT_BLACK);
        tft.print(" (card OK)");
    }
    y += 18;

    // ── SYSTEM INFO ─────────────────────────────────────────────
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setCursor(5, y);
    tft.printf("Heap:%d  CPU:%dMHz  Flash:%dMB",
        ESP.getFreeHeap(), ESP.getCpuFreqMHz(),
        ESP.getFlashChipSize() / 1024 / 1024);
    y += 12;

    uint64_t mac = ESP.getEfuseMac();
    tft.setCursor(5, y);
    tft.printf("MAC: %02X:%02X:%02X:%02X:%02X:%02X",
        (uint8_t)(mac), (uint8_t)(mac >> 8), (uint8_t)(mac >> 16),
        (uint8_t)(mac >> 24), (uint8_t)(mac >> 32), (uint8_t)(mac >> 40));
    y += 18;

    // ── COUNTDOWN ───────────────────────────────────────────────
    bool hasError = !nrfFound || !cc1101Found;
    int waitTime = hasError ? 8 : 3;

    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    for (int i = waitTime; i > 0; i--) {
        tft.fillRect(5, y, 230, 12, TFT_BLACK);
        tft.setCursor(5, y);
        if (hasError) {
            tft.printf("CHECK WIRING! Continuing in %d...", i);
        } else {
            tft.printf("All radios OK! Continuing in %d...", i);
        }
        delay(1000);
    }

    // Restore SPI bus to clean state for spiManager
    SPI.end();
    delay(5);
    SPI.begin(VSPI_SCK, VSPI_MISO, VSPI_MOSI);
    pinMode(SD_CS, OUTPUT);       digitalWrite(SD_CS, HIGH);
    pinMode(CC1101_CS, OUTPUT);   digitalWrite(CC1101_CS, HIGH);
    pinMode(NRF24_CSN, OUTPUT);   digitalWrite(NRF24_CSN, HIGH);
}

// ═══════════════════════════════════════════════════════════════════════════
// SETUP
// ═══════════════════════════════════════════════════════════════════════════

void setup() {
    // Initialize Serial
    Serial.begin(CYD_DEBUG_BAUD);
    delay(500);

    Serial.println();
    Serial.println("===============================================");
    Serial.println("        " FW_DEVICE " " FW_VERSION);
    Serial.println("        " CYD_BOARD_NAME);
    Serial.println("===============================================");
    Serial.println();

    // Initialize display
    tft.init();
    tft.setRotation(0);  // Portrait mode — keeps 240x320 coordinate space
#ifdef CYD_35
    tft.invertDisplay(false);  // ST7796 panel has native inversion — OFF for correct colors
#else
    tft.invertDisplay(false);  // ILI9341 needs inversion OFF
#endif
    tft.fillScreen(HALEHOUND_BLACK);

    // Turn on backlight with PWM
    ledcSetup(0, 5000, 8);
    ledcAttachPin(CYD_TFT_BL, 0);
    ledcWrite(0, brightness_level);

    // Show splash screen
    showSplash();

    // Initialize subsystems
    Serial.println("[INIT] Initializing subsystems...");

    // SPI bus manager
    spiManagerSetup();
    Serial.println("[INIT] SPI Manager OK");

    // Touch buttons — init early so touch is ready before NRF24 check
    // XPT2046 uses software SPI (2.8") or shared HSPI (E32R35T) — neither conflicts with VSPI radios
    initButtons();
    Serial.println("[INIT] Touch buttons OK");

    // ═══════════════════════════════════════════════════════════════════════
    // WRONG FIRMWARE DETECTION — NRF24 SPI probe catches pin mismatches
    // Covers: CYD vs E32R28T (swapped CSN pins), CYD vs CYD-HAT, missing NRF24
    // ═══════════════════════════════════════════════════════════════════════
    {
        // Properly claim SPI for NRF24 check
        SPI.end();
        delay(10);
        pinMode(NRF24_CE, OUTPUT);
        digitalWrite(NRF24_CE, LOW);
        digitalWrite(NRF24_CSN, HIGH);
        digitalWrite(CC1101_CS, HIGH);
        digitalWrite(SD_CS, HIGH);
        digitalWrite(PN532_CS, HIGH);

        SPI.begin(VSPI_SCK, VSPI_MISO, VSPI_MOSI);
        delay(150);  // PA+LNA settling time

        // Reset SETUP_AW to default first — promiscuous sniffer leaves it at 0x00
        // NRF24 retains registers across ESP32 reset (no power cycle on USB)
        SPI.beginTransaction(SPISettings(4000000, MSBFIRST, SPI_MODE0));
        digitalWrite(NRF24_CSN, LOW);
        delayMicroseconds(5);
        SPI.transfer(0x20 | 0x03);  // Write register 0x03 (SETUP_AW)
        SPI.transfer(0x03);         // 5-byte address width (default)
        digitalWrite(NRF24_CSN, HIGH);
        delayMicroseconds(5);

        // Now read it back to verify NRF24 is responding
        digitalWrite(NRF24_CSN, LOW);
        delayMicroseconds(5);
        uint8_t nrfStatus = SPI.transfer(0x03);  // Read register 0x03
        uint8_t nrfSetupAw = SPI.transfer(0xFF);
        digitalWrite(NRF24_CSN, HIGH);
        SPI.endTransaction();

        bool nrfFound = (nrfSetupAw >= 0x01 && nrfSetupAw <= 0x03);
        Serial.printf("[INIT] NRF24 check: STATUS=0x%02X SETUP_AW=0x%02X → %s\n",
                      nrfStatus, nrfSetupAw, nrfFound ? "OK" : "NOT FOUND");

        // Clean up — restore SPI to spiManager state
        SPI.end();
        SPI.begin(VSPI_SCK, VSPI_MISO, VSPI_MOSI);
        digitalWrite(NRF24_CSN, HIGH);
        digitalWrite(CC1101_CS, HIGH);
        digitalWrite(SD_CS, HIGH);
        digitalWrite(PN532_CS, HIGH);

        if (!nrfFound) {
            // NRF24 not responding on compiled pin config — likely wrong firmware
            Serial.println("[INIT] WARNING: NRF24 not found on compiled pins!");
            Serial.printf("[INIT] Compiled for: %s (CE=%d, CSN=%d)\n", FW_DEVICE, NRF24_CE, NRF24_CSN);

            tft.fillScreen(TFT_BLACK);
            tft.drawRect(5, 5, SCREEN_WIDTH - 10, SCREEN_HEIGHT - 10, TFT_RED);
            tft.drawRect(7, 7, SCREEN_WIDTH - 14, SCREEN_HEIGHT - 14, TFT_RED);

            drawGlitchTitle(60, "WARNING");

            tft.setTextSize(1);
            drawCenteredText(85, "NRF24 NOT DETECTED", TFT_RED, 1);
            drawCenteredText(100, "Wrong firmware for this board?", HALEHOUND_MAGENTA, 1);

            tft.setTextColor(HALEHOUND_MAGENTA, TFT_BLACK);
            tft.setCursor(15, 120);
            tft.printf("Flashed: %s", FW_EDITION);
            tft.setCursor(15, 135);
            tft.printf("NRF24 pins: CE=%d CSN=%d", NRF24_CE, NRF24_CSN);

            drawCenteredText(160, "Flash the correct binary:", HALEHOUND_HOTPINK, 1);

            #ifdef NMRF_HAT
            drawCenteredText(180, "HaleHound-CYD.bin", HALEHOUND_BRIGHT, 1);
            drawCenteredText(195, "(standard CYD without hat)", HALEHOUND_MAGENTA, 1);
            #elif defined(CYD_E32R28T)
            drawCenteredText(180, "HaleHound-CYD.bin", HALEHOUND_BRIGHT, 1);
            drawCenteredText(195, "(if you have a standard CYD)", HALEHOUND_MAGENTA, 1);
            #else
            drawCenteredText(180, "HaleHound-E32R28T.bin", HALEHOUND_BRIGHT, 1);
            drawCenteredText(195, "(if you have a QDtech E32R28T)", HALEHOUND_MAGENTA, 1);
            drawCenteredText(215, "HaleHound-CYD-HAT.bin", HALEHOUND_BRIGHT, 1);
            drawCenteredText(230, "(if you have the NM-RF-Hat)", HALEHOUND_MAGENTA, 1);
            #endif

            drawCenteredText(255, "Or: no NRF24 wired yet", HALEHOUND_GUNMETAL, 1);
            drawCenteredText(275, "Touch screen to continue", HALEHOUND_GUNMETAL, 1);

            // Wait for touch to continue — don't brick the device, just warn
            while (true) {
                uint16_t wx, wy;
                if (getTouchPoint(&wx, &wy)) break;
                if (Serial.available()) break;
                delay(50);
            }
            // Brief debounce
            delay(300);

            // Re-show splash and continue boot
            showSplash();
        }
    }

    // Boot diagnostics disabled for normal boot — function kept for second board debugging
    // runBootDiagnostics();

    // Touch test available via runTouchTest() if needed for recalibration

    // Load settings from EEPROM (brightness, timeout, color order, rotation, touch cal, color mode, PIN)
    loadSettings();

    ledcWrite(0, brightness_level);
    applyColorMode(color_mode);

    // Apply saved rotation — must happen before applyColorOrder (which needs correct MADCTL base)
    if (screen_rotation != 0) {
        tft.setRotation(screen_rotation);
        Serial.printf("[INIT] Rotation set to %d\n", screen_rotation);
    }
    applyColorOrder();
    if (display_inverted) {
        tft.invertDisplay(true);
    }
    Serial.println("[INIT] Settings loaded");

    // E32R28T: Shut down SC8002B amp immediately (GPIO 4 = amp enable)
    // Must happen BEFORE PA init — prevents 6.5mA quiescent draw from floating pin
    #if CYD_HAS_AMP
    pinMode(CC1101_TX_EN, OUTPUT);
    digitalWrite(CC1101_TX_EN, LOW);   // LOW = amp shutdown
    Serial.println("[INIT] E32R28T SC8002B amp shut down (GPIO 4 LOW)");
    #endif

    // Initialize CC1101 PA pins if E07 module enabled
    #if defined(CC1101_TX_EN) && defined(CC1101_RX_EN)
    if (cc1101_pa_module) {
        pinMode(CC1101_TX_EN, OUTPUT);
        pinMode(CC1101_RX_EN, OUTPUT);
        digitalWrite(CC1101_TX_EN, LOW);
        digitalWrite(CC1101_RX_EN, HIGH);  // RX mode default — keeps GPIO0 HIGH (BOOT safe)
        Serial.println("[INIT] CC1101 PA module — TX_EN/RX_EN pins initialized (RX mode)");
    }
    #endif

    // Auto-trigger touch calibration on first boot (uncalibrated board)
    {
        extern bool touch_calibrated;
        if (!touch_calibrated) {
            Serial.println("[INIT] No touch calibration found — running first-time calibration");
            runTouchCalibration();
        }
    }

    // Print system info
    Serial.printf("[INFO] Free Heap: %d\n", ESP.getFreeHeap());
    Serial.printf("[INFO] CPU Freq: %d MHz\n", ESP.getCpuFreqMHz());
    Serial.printf("[INFO] Flash Size: %d MB\n", ESP.getFlashChipSize() / 1024 / 1024);

    // Small delay to show splash
    delay(2000);

    // Show main menu
    is_main_menu = true;
    menu_initialized = false;
    displayMenu();
    last_interaction_time = millis();

    Serial.println("[INIT] Setup complete - entering main loop");
}

// ═══════════════════════════════════════════════════════════════════════════
// MAIN LOOP
// ═══════════════════════════════════════════════════════════════════════════

void loop() {
    handleButtons();
    delay(20);
}
