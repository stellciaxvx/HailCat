#include "device_info.h"
#include "menu.h"
#include "utils.h"
#include "touch_buttons.h"
#include "icon.h"
#include "skull_bg.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat device info screens - moved verbatim from main.ino (Stage 2)
// ═══════════════════════════════════════════════════════════════════════════

void displayDeviceInfo() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(70, "DEV INFO");

    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    int y = 75;

    tft.setCursor(10, y); tft.print("Device: " FW_DEVICE);
    y += 18;
    tft.setCursor(10, y); tft.print("Version: " FW_FULL_VERSION);
    y += 18;
    // LAYOUT NOTE: this screen's lines run y=75..278 on a 240x320 display.
    // Only ~42px of headroom remains. If you add a line or increase the text
    // size, verify the last line still fits above y=320.
    tft.setCursor(10, y); tft.print("By: Stella (HailCat)");
    y += 18;
    tft.setCursor(10, y); tft.print("Based on HaleHound-CYD");
    y += 18;
    tft.setCursor(10, y); tft.print("  by Jesse C. Hale (JMFH)");
    y += 18;
    tft.setCursor(10, y); tft.print("and ESP32-DIV by CiferTech");
    y += 18;
    tft.setCursor(10, y); tft.printf("Free Heap: %d", ESP.getFreeHeap());
    y += 18;
    tft.setCursor(10, y); tft.printf("CPU Freq: %dMHz", ESP.getCpuFreqMHz());
    y += 18;
    tft.setCursor(10, y); tft.printf("Flash: %dMB", ESP.getFlashChipSize() / 1024 / 1024);
    y += 18;
    tft.setCursor(10, y); tft.print("Board: " CYD_BOARD_NAME);
    y += 18;

    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setCursor(10, y + 15);
    tft.print("GitHub: github.com/stellciaxvx");

    while (!feature_exit_requested) {
        touchButtonsUpdate();
        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            break;
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// CC1101 MODULE TYPE (Standard HW-863 / E07-433M20S PA)
// ═══════════════════════════════════════════════════════════════════════════

void displayCC1101ModuleScreen() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(60, "CC1101");

    // Current mode display
    tft.drawRoundRect(20, 95, 200, 50, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    if (cc1101_pa_module) {
        tft.setCursor(32, 108);
        tft.print("E07 PA *");
    } else {
        tft.setCursor(28, 108);
        tft.print("STANDARD");
    }

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    if (cc1101_pa_module) {
        tft.setCursor(20, 160);
        tft.print("E07-433M20S (20dBm PA)");
        tft.setCursor(20, 172);
        tft.print("TX_EN=GPIO26  RX_EN=GPIO0");
        tft.setCursor(20, 192);
        tft.print("* = PA control pins active");
    } else {
        tft.setCursor(20, 160);
        tft.print("Standard CC1101 (HW-863)");
        tft.setCursor(20, 172);
        tft.print("No PA control needed.");
        tft.setCursor(20, 192);
        tft.print("Select E07 PA if using the");
        tft.setCursor(20, 204);
        tft.print("E07-433M20S module.");
    }

    // Toggle button
    tft.fillRect(50, 230, 140, 45, HALEHOUND_DARK);
    tft.drawRect(50, 230, 140, 45, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(65, 243);
    tft.print("TOGGLE");
}

void cc1101ModuleLoop() {
    displayCC1101ModuleScreen();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // Toggle button
        if (isTouchInArea(50, 230, 140, 45)) {
            cc1101_pa_module = !cc1101_pa_module;

            // Apply PA pin config immediately
            #if defined(CC1101_TX_EN) && defined(CC1101_RX_EN)
            if (cc1101_pa_module) {
                pinMode(CC1101_TX_EN, OUTPUT);
                pinMode(CC1101_RX_EN, OUTPUT);
                digitalWrite(CC1101_TX_EN, LOW);
                digitalWrite(CC1101_RX_EN, HIGH);  // RX mode default — keeps GPIO0 HIGH (BOOT safe)
                Serial.println("[CC1101] PA module enabled — TX_EN/RX_EN pins active");
            } else {
                digitalWrite(CC1101_TX_EN, LOW);
                pinMode(CC1101_RX_EN, INPUT_PULLUP);  // Return to BOOT button mode
                Serial.println("[CC1101] PA module disabled — standard mode");
            }
            #endif

            saveSettings();
            displayCC1101ModuleScreen();
            delay(300);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// ABOUT PAGE HANDLER
// My full-screen about page — skull watermark, glitch title, armed modules
// ═══════════════════════════════════════════════════════════════════════════

void handleAboutPage() {
    // I draw my full-screen about page — same visual punch as my splash screen
    tft.fillScreen(TFT_BLACK);

    // Skull watermark — dark cyan, same as my splash screen
    tft.drawBitmap(0, 0, skull_bg_bitmap, SKULL_BG_WIDTH, SKULL_BG_HEIGHT, 0x2945);

    // My double border — HailCat signature
    tft.drawRect(2, 2, SCREEN_WIDTH - 4, SCREEN_HEIGHT - 4, HALEHOUND_VIOLET);
    tft.drawRect(4, 4, SCREEN_WIDTH - 8, SCREEN_HEIGHT - 8, HALEHOUND_MAGENTA);

    // Icon bar with back button
    tft.drawLine(0, 19, SCREEN_WIDTH, 19, HALEHOUND_MAGENTA);
    tft.fillRect(0, 20, SCREEN_WIDTH, 16, HALEHOUND_DARK);
    tft.drawBitmap(10, 20, bitmap_icon_go_back, 16, 16, HALEHOUND_MAGENTA);
    tft.drawLine(0, 36, SCREEN_WIDTH, 36, HALEHOUND_HOTPINK);

    // Glitch title — chromatic aberration effect
    drawGlitchTitle(58, "HAILCAT");

    // Subtitle — shows CYD or CYD-HAT
    drawGlitchStatus(80, FW_EDITION, HALEHOUND_MAGENTA);

    // Version centered
    drawCenteredText(90, FW_VERSION, HALEHOUND_VIOLET, 1);

    // Separator
    tft.drawLine(20, 100, SCREEN_WIDTH - 20, 100, HALEHOUND_VIOLET);

    // Armed modules section header
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(10, 106);
    tft.print("ARMED:");

    // Module grid — 2 columns showing what I've got loaded
    int my = 118;
    int col1 = 15;
    int col2 = 125;
    int rowH = 13;

    tft.setTextColor(HALEHOUND_MAGENTA);

    tft.setCursor(col1, my); tft.print("> WiFi");
    tft.setCursor(col2, my); tft.print("> Bluetooth");
    my += rowH;
    tft.setCursor(col1, my); tft.print("> SubGHz");
    tft.setCursor(col2, my); tft.print("> NRF24");
    my += rowH;
    tft.setCursor(col1, my); tft.print("> SIGINT");
    tft.setCursor(col2, my); tft.print("> GPS");
    my += rowH;
    tft.setCursor(col1, my); tft.print("> SD Card");
    tft.setCursor(col2, my); tft.print("> Serial Mon");

    // Separator
    my += rowH + 6;
    tft.drawLine(20, my, SCREEN_WIDTH - 20, my, HALEHOUND_VIOLET);
    my += 8;

    // System section header
    tft.setTextColor(HALEHOUND_HOTPINK);
    tft.setCursor(10, my);
    tft.print("SYSTEM:");
    my += 14;

    // Live hardware stats
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(col1, my);
    tft.printf("Heap: %d bytes", ESP.getFreeHeap());
    my += 12;
    tft.setCursor(col1, my);
    tft.printf("CPU: %dMHz  Flash: %dMB", ESP.getCpuFreqMHz(), ESP.getFlashChipSize() / 1024 / 1024);
    my += 12;
    tft.setCursor(col1, my);
    tft.print("Board: " CYD_BOARD_NAME);

    // Separator
    my += 18;
    tft.drawLine(20, my, SCREEN_WIDTH - 20, my, HALEHOUND_VIOLET);
    my += 10;

    // Author — this is my firmware
    drawCenteredText(my, "HailCat / HaleHound-CYD", HALEHOUND_MAGENTA, 1);
    my += 14;
    drawCenteredText(my, "github.com/JesseCHale", HALEHOUND_VIOLET, 1);

    // Tagline at the bottom
    drawCenteredText(SCREEN_HEIGHT - 18, "I built this.", HALEHOUND_GUNMETAL, 1);

    // My own event loop — I stay here until back is pressed
    while (true) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            break;
        }

        delay(50);
    }

    returnToMainMenu();
}
