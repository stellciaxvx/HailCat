#include "settings_screens.h"
#include "menu.h"
#include "utils.h"
#include "touch_buttons.h"
#include "icon.h"
#include "text_input.h"

// ═══════════════════════════════════════════════════════════════════════════
// HailCat settings screens - moved verbatim from main.ino (Stage 2)
// ═══════════════════════════════════════════════════════════════════════════

// Timeout option tables
const int timeoutOptions[] = {30, 60, 120, 300, 600, 0};
const char* timeoutLabels[] = {"30 SEC", "1 MIN", "2 MIN", "5 MIN", "10 MIN", "NEVER"};
const int numTimeoutOptions = 6;

// ═══════════════════════════════════════════════════════════════════════════
// SETTINGS SUBMENU HANDLER
// ═══════════════════════════════════════════════════════════════════════════

void displayBrightnessControl() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();  // Icon bar instead of title bar

    // Title — glitch effect
    drawGlitchTitle(75, "BRIGHTNESS");

    // Draw brightness bar
    int barX = SCREEN_WIDTH / 8;
    int barW = SCREEN_WIDTH * 3 / 4;
    tft.drawRect(barX, 90, barW, 30, HALEHOUND_MAGENTA);
    int bar_width = map(brightness_level, 0, 255, 0, barW - 4);
    tft.fillRect(barX + 2, 92, bar_width, 26, HALEHOUND_MAGENTA);

    // Show percentage
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    int percent = map(brightness_level, 0, 255, 0, 100);
    tft.setCursor(90, 135);
    tft.printf("%d%%", percent);

    // Touch zones
    tft.setTextSize(1);
    int btnW = (SCREEN_WIDTH - 30) / 2;  // two buttons with gaps
    int btnL = 10;
    int btnR = btnL + btnW + 10;
    tft.fillRect(btnL, 180, btnW, 40, HALEHOUND_DARK);
    tft.drawRect(btnL, 180, btnW, 40, HALEHOUND_MAGENTA);
    tft.setCursor(btnL + 20, 195);
    tft.print("DARKER");

    tft.fillRect(btnR, 180, btnW, 40, HALEHOUND_DARK);
    tft.drawRect(btnR, 180, btnW, 40, HALEHOUND_MAGENTA);
    tft.setCursor(btnR + 15, 195);
    tft.print("BRIGHTER");
}

void brightnessControlLoop() {
    displayBrightnessControl();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // Darker button
        if (isTouchInArea(30, 180, 80, 40)) {
            brightness_level = max(10, brightness_level - 25);
            ledcWrite(0, brightness_level);
            displayBrightnessControl();
            delay(150);
        }

        // Brighter button
        if (isTouchInArea(130, 180, 80, 40)) {
            brightness_level = min(255, brightness_level + 25);
            ledcWrite(0, brightness_level);
            displayBrightnessControl();
            delay(150);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// SCREEN TIMEOUT CONTROL
// ═══════════════════════════════════════════════════════════════════════════

int getTimeoutOptionIndex() {
    for (int i = 0; i < numTimeoutOptions; i++) {
        if (timeoutOptions[i] == screen_timeout_seconds) return i;
    }
    return 1;  // default to 1 MIN if not found
}

void displayTimeoutControl() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(75, "TIMEOUT");

    // Current value display
    int idx = getTimeoutOptionIndex();
    tft.drawRoundRect(30, 95, 180, 40, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    int tw = strlen(timeoutLabels[idx]) * 12;
    tft.setCursor((tft.width() - tw) / 2, 105);
    tft.print(timeoutLabels[idx]);

    // Arrow hints
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL, TFT_BLACK);
    tft.setCursor(38, 110);
    tft.print("<");
    tft.setCursor(200, 110);
    tft.print(">");

    // Left / Right buttons
    tft.fillRect(30, 160, 80, 40, HALEHOUND_DARK);
    tft.drawRect(30, 160, 80, 40, HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(50, 175);
    tft.print("SHORTER");

    tft.fillRect(130, 160, 80, 40, HALEHOUND_DARK);
    tft.drawRect(130, 160, 80, 40, HALEHOUND_MAGENTA);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(148, 175);
    tft.print("LONGER");

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    if (screen_timeout_seconds == 0) {
        tft.setCursor(40, 230);
        tft.print("Screen stays on always");
    } else {
        tft.setCursor(22, 230);
        tft.print("Screen dims after inactivity");
    }
}

void screenTimeoutControlLoop() {
    displayTimeoutControl();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // Shorter button (left)
        if (isTouchInArea(30, 160, 80, 40)) {
            int idx = getTimeoutOptionIndex();
            if (idx > 0) {
                idx--;
                screen_timeout_seconds = timeoutOptions[idx];
                displayTimeoutControl();
            }
            delay(200);
        }

        // Longer button (right)
        if (isTouchInArea(130, 160, 80, 40)) {
            int idx = getTimeoutOptionIndex();
            if (idx < numTimeoutOptions - 1) {
                idx++;
                screen_timeout_seconds = timeoutOptions[idx];
                displayTimeoutControl();
            }
            delay(200);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// COLOR SWAP CONTROL (BGR / RGB panel toggle)
// ═══════════════════════════════════════════════════════════════════════════

void displayColorSwap() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(60, "COLORS");

    // Current mode display
    tft.drawRoundRect(20, 95, 200, 50, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    if (color_order_rgb) {
        tft.setCursor(72, 108);
        tft.print("RGB");
    } else {
        tft.setCursor(52, 108);
        tft.print("BGR *");
    }

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(20, 160);
    tft.print("If colors look wrong (green");
    tft.setCursor(20, 172);
    tft.print("instead of pink), tap SWAP.");
    tft.setCursor(20, 192);
    tft.print("* = default for most boards");

    // Swap button
    tft.fillRect(50, 225, 140, 45, HALEHOUND_DARK);
    tft.drawRect(50, 225, 140, 45, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(82, 238);
    tft.print("SWAP");
}

void colorSwapLoop() {
    displayColorSwap();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // Swap button
        if (isTouchInArea(50, 225, 140, 45)) {
            color_order_rgb = !color_order_rgb;
            applyColorOrder();
            saveSettings();
            displayColorSwap();
            delay(300);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// INVERT DISPLAY CONTROL
// ═══════════════════════════════════════════════════════════════════════════

void displayInvertScreen() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(60, "INVERT");

    // Current mode display
    tft.drawRoundRect(20, 95, 200, 50, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    if (display_inverted) {
        tft.setCursor(52, 108);
        tft.print("INVERTED");
    } else {
        tft.setCursor(52, 108);
        tft.print("NORMAL *");
    }

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(20, 160);
    tft.print("If colors are washed out or");
    tft.setCursor(20, 172);
    tft.print("inverted, tap TOGGLE.");
    tft.setCursor(20, 192);
    tft.print("* = default for most boards");

    // Toggle button
    tft.fillRect(50, 225, 140, 45, HALEHOUND_DARK);
    tft.drawRect(50, 225, 140, 45, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(65, 238);
    tft.print("TOGGLE");
}

void invertDisplayLoop() {
    displayInvertScreen();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // Toggle button
        if (isTouchInArea(50, 225, 140, 45)) {
            display_inverted = !display_inverted;
            tft.invertDisplay(display_inverted);
            saveSettings();
            displayInvertScreen();
            delay(300);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// COLOR MODE SELECTOR
// 3 palettes: Default (pink/purple), Colorblind (blue/yellow), Hi-Contrast
// ═══════════════════════════════════════════════════════════════════════════

void colorModeScreen() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(60, "COLORS");

    // Current mode name in rounded rect
    tft.drawRoundRect(20, 95, 200, 50, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    const char* modeNames[] = {"DEFAULT", "COLORBLIND", "HI-CONTRAST"};
    const char* modeName = (color_mode < 3) ? modeNames[color_mode] : modeNames[0];
    int nameLen = strlen(modeName);
    int nameX = (CYD_SCREEN_WIDTH - nameLen * 12) / 2;
    tft.setCursor(nameX, 108);
    tft.print(modeName);

    // Color preview strip — 6 swatches showing the active theme
    int swatchW = 30;
    int swatchH = 20;
    int swatchY = 155;
    int swatchStartX = 10;
    uint16_t swatches[] = {HALEHOUND_MAGENTA, HALEHOUND_HOTPINK, HALEHOUND_BRIGHT,
                           HALEHOUND_VIOLET, HALEHOUND_MAGENTA, HALEHOUND_GREEN};
    for (int i = 0; i < 6; i++) {
        int sx = swatchStartX + i * (swatchW + 7);
        tft.fillRect(sx, swatchY, swatchW, swatchH, swatches[i]);
        tft.drawRect(sx, swatchY, swatchW, swatchH, HALEHOUND_PANEL);
    }

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(20, 185);
    tft.print("Tap NEXT to cycle modes.");
    tft.setCursor(20, 197);
    tft.print("Changes apply instantly.");

    // NEXT button
    tft.fillRect(50, 225, 140, 45, HALEHOUND_DARK);
    tft.drawRect(50, 225, 140, 45, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(80, 238);
    tft.print("NEXT");
}

void colorModeLoop() {
    colorModeScreen();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // NEXT button — cycle through 3 modes
        if (isTouchInArea(50, 225, 140, 45)) {
            color_mode = (color_mode + 1) % 3;
            applyColorMode(color_mode);
            saveSettings();
            colorModeScreen();
            delay(300);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// ROTATION CONTROL
// ═══════════════════════════════════════════════════════════════════════════

void displayRotationScreen() {
    int sw = tft.width();
    int sh = tft.height();

    tft.fillScreen(TFT_BLACK);
    tft.drawRect(2, 2, sw - 4, sh - 4, HALEHOUND_HOTPINK);
    tft.drawLine(0, ICON_BAR_TOP, sw, ICON_BAR_TOP, HALEHOUND_MAGENTA);
    tft.fillRect(0, ICON_BAR_Y, sw, ICON_BAR_H, HALEHOUND_DARK);
    tft.drawBitmap(10, ICON_BAR_Y, bitmap_icon_go_back, 16, 16, HALEHOUND_MAGENTA);
    tft.drawLine(0, ICON_BAR_BOTTOM, sw, ICON_BAR_BOTTOM, HALEHOUND_HOTPINK);

    drawGlitchTitle(48, "ROTATION");

    // Current rotation label
    tft.setTextSize(1);
    tft.setTextColor(TFT_WHITE);
    tft.setCursor(15, 72);
    tft.print("Current: ");
    tft.setTextColor(HALEHOUND_MAGENTA);
    const char* rotNames[] = {"Standard", "Landscape CW", "Flipped 180", "Landscape CCW"};
    tft.print(rotNames[screen_rotation]);

    // 4 rotation options — compact layout
    const uint8_t rotVals[] = {0, 2, 1, 3};
    const char* rotLabels[] = {"Standard", "Flipped 180", "90 CW", "90 CCW"};
    const char* rotDescs[] = {"USB at bottom", "USB at top", "USB at left", "USB at right"};
    int boxW = sw - 40;
    int boxH = 35;
    int startY = 88;
    int gap = 4;

    for (int i = 0; i < 4; i++) {
        int y = startY + i * (boxH + gap);
        uint16_t col = (screen_rotation == rotVals[i]) ? HALEHOUND_HOTPINK : HALEHOUND_MAGENTA;
        tft.drawRect(20, y, boxW, boxH, col);
        tft.setTextColor(col);
        tft.setTextSize(2);
        tft.setCursor(30, y + 4);
        tft.print(rotLabels[i]);
        tft.setTextSize(1);
        tft.setTextColor(TFT_WHITE);
        tft.setCursor(30, y + 22);
        tft.print(rotDescs[i]);
    }

    // Info text
    int infoY = startY + 4 * (boxH + gap) + 4;
    tft.setTextColor(HALEHOUND_VIOLET);
    tft.setTextSize(1);
    tft.setCursor(15, infoY);
    tft.print("Touch recal runs after change.");

    tft.setTextColor(TFT_DARKGREY);
    tft.setCursor(15, infoY + 16);
    tft.print("BOOT button = back");
}

void applyNewRotation(uint8_t newRot) {
    extern bool touch_calibrated;

    screen_rotation = newRot;
    tft.setRotation(newRot);
    applyColorOrder();

    // Invalidate touch calibration — axes change with rotation
    touch_calibrated = false;
    saveSettings();

    // Screen just changed — run calibration immediately
    runTouchCalibration();
}

void rotationControlLoop() {
    displayRotationScreen();

    int sw = tft.width();
    int boxW = sw - 40;
    int boxH = 35;
    int startY = 88;
    int gap = 4;
    const uint8_t rotVals[] = {0, 2, 1, 3};

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            break;
        }

        // Check all 4 rotation buttons
        for (int i = 0; i < 4; i++) {
            int y = startY + i * (boxH + gap);
            if (isTouchInArea(20, y, boxW, boxH)) {
                if (screen_rotation != rotVals[i]) {
                    applyNewRotation(rotVals[i]);
                    // Recalc dimensions after rotation change
                    sw = tft.width();
                    boxW = sw - 40;
                    displayRotationScreen();
                }
                delay(300);
                break;
            }
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// BATTERY DIVIDER CONTROL (ADC ratio for the on-board LiPo sense)
// ═══════════════════════════════════════════════════════════════════════════

// Ratios ×10 — same 1.0 .. 10.0 range the battery driver accepts
static const uint16_t battery_divider_presets[] = {10, 15, 20, 25, 30, 40, 50, 100};
#define BATTERY_DIVIDER_PRESET_COUNT (sizeof(battery_divider_presets) / sizeof(battery_divider_presets[0]))

void displayBatteryDivider() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    // "BATTERY DIVIDER" is 220px in StellaMystica 18pt against a 230px content width;
    // the two-line split is kept from the original layout
    drawGlitchTitle(48, "BATTERY");
    drawGlitchStatus(80, "DIVIDER", HALEHOUND_VIOLET);

    // Current ratio
    tft.drawRoundRect(20, 95, 200, 50, 6, HALEHOUND_MAGENTA);
    char buf[12];
    snprintf(buf, sizeof(buf), "%u.%u:1",
             (unsigned)(batteryDividerX10 / 10), (unsigned)(batteryDividerX10 % 10));
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    tft.setCursor((CYD_SCREEN_WIDTH - (int)strlen(buf) * 12) / 2, 108);
    tft.print(buf);

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(20, 160);
    tft.print("Divider between cell and GPIO 34.");
    tft.setCursor(20, 172);
    tft.print("Default 2.0:1 (E32R28T).");
    tft.setCursor(20, 188);
    tft.print("Measure ADC vs cell voltage if wrong");

    // NEXT button
    tft.fillRect(50, 225, 140, 45, HALEHOUND_DARK);
    tft.drawRect(50, 225, 140, 45, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(96, 238);
    tft.print("NEXT");
}

void batteryDividerLoop() {
    displayBatteryDivider();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // NEXT button — cycle the presets, persist immediately
        if (isTouchInArea(50, 225, 140, 45)) {
            int idx = 0;   // fallback start if the stored ratio is not a preset
            for (int i = 0; i < BATTERY_DIVIDER_PRESET_COUNT; i++) {
                if (battery_divider_presets[i] == batteryDividerX10) { idx = i; break; }
            }
            batteryDividerX10 = battery_divider_presets[(idx + 1) % BATTERY_DIVIDER_PRESET_COUNT];
            saveSettings();
            displayBatteryDivider();
            delay(300);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// ENABLE JAMMING (master switch for the Jamming Attack submenu)
// ═══════════════════════════════════════════════════════════════════════════

void displayJammingEnable() {
    tft.fillScreen(TFT_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(60, "JAMMING");

    // Current state
    tft.drawRoundRect(20, 95, 200, 50, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_HOTPINK, TFT_BLACK);
    if (jamming_enabled) {
        tft.setCursor(108, 108);
        tft.print("ON");
    } else {
        tft.setCursor(90, 108);
        tft.print("OFF *");
    }

    // Description
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(20, 160);
    tft.print("Allows Jamming Attack modules.");
    tft.setCursor(20, 172);
    tft.print("Detect modules stay available.");
    tft.setCursor(20, 192);
    tft.print("* = default");

    // Toggle button
    tft.fillRect(50, 225, 140, 45, HALEHOUND_DARK);
    tft.drawRect(50, 225, 140, 45, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    tft.setCursor(65, 238);
    tft.print("TOGGLE");
}

void jammingEnableLoop() {
    displayJammingEnable();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        // Toggle button
        if (isTouchInArea(50, 225, 140, 45)) {
            jamming_enabled = !jamming_enabled;
            saveSettings();
            displayJammingEnable();
            delay(300);
        }

        delay(50);
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// WEB PASSWORD (AP WPA2 passphrase / web server password)
// ═══════════════════════════════════════════════════════════════════════════

static const int WP_BOX_X = SCALE_X(20);
static const int WP_BOX_Y = SCALE_Y(115);
static const int WP_BOX_W = SCREEN_WIDTH - 2 * SCALE_X(20);
static const int WP_BOX_H = SCALE_H(45);
static const int WP_BTN_X = SCALE_X(50);
static const int WP_BTN_Y = SCALE_Y(225);
static const int WP_BTN_W = SCALE_W(140);
static const int WP_BTN_H = SCALE_H(45);

void displayWebPassword() {
    tft.fillScreen(HALEHOUND_BLACK);
    drawStatusBar();
    drawInoIconBar();

    drawGlitchTitle(SCALE_Y(55), "PASSWORD");
    drawGlitchStatus(SCALE_Y(88), "WEB FILE SERVER", HALEHOUND_HOTPINK);

    tft.drawRoundRect(WP_BOX_X, WP_BOX_Y, WP_BOX_W, WP_BOX_H, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(1);
    tft.setTextColor(HALEHOUND_HOTPINK, HALEHOUND_BLACK);
    int tw = strlen(web_password) * 6;
    tft.setCursor(WP_BOX_X + (WP_BOX_W - tw) / 2, WP_BOX_Y + (WP_BOX_H - 8) / 2);
    tft.print(web_password);

    tft.setTextColor(HALEHOUND_GUNMETAL);
    tft.setCursor(SCALE_X(20), SCALE_Y(172));
    tft.print("AP WPA2 passphrase.");
    tft.setCursor(SCALE_X(20), SCALE_Y(184));
    tft.print("8-32 printable chars.");

    tft.fillRoundRect(WP_BTN_X, WP_BTN_Y, WP_BTN_W, WP_BTN_H, 6, HALEHOUND_DARK);
    tft.drawRoundRect(WP_BTN_X, WP_BTN_Y, WP_BTN_W, WP_BTN_H, 6, HALEHOUND_MAGENTA);
    tft.setTextSize(2);
    tft.setTextColor(HALEHOUND_MAGENTA);
    const char* label = "CHANGE";
    int lw = strlen(label) * 12;
    tft.setCursor(WP_BTN_X + (WP_BTN_W - lw) / 2, WP_BTN_Y + (WP_BTN_H - 16) / 2);
    tft.print(label);
}

void webPasswordLoop() {
    displayWebPassword();

    while (!feature_exit_requested) {
        touchButtonsUpdate();

        if (isInoBackTapped() || buttonPressed(BTN_BACK) || buttonPressed(BTN_BOOT)) {
            feature_exit_requested = true;
            saveSettings();
            break;
        }

        if (isTouchInArea(WP_BTN_X, WP_BTN_Y, WP_BTN_W, WP_BTN_H)) {
            delay(200);
            char buf[33];
            strncpy(buf, web_password, 32);
            buf[32] = '\0';
            if (textInputScreen("New Web Password", buf, 32, false)) {
                size_t len = strlen(buf);
                bool valid = (len >= 8 && len <= 32);
                for (size_t i = 0; valid && i < len; i++) {
                    unsigned char c = (unsigned char)buf[i];
                    if (c < 0x20 || c > 0x7E) valid = false;
                }
                if (valid) {
                    strncpy(web_password, buf, 32);
                    web_password[32] = '\0';
                    saveSettings();
                    displayWebPassword();
                } else {
                    displayWebPassword();
                    drawCenteredText(SCALE_Y(205), "MIN 8 CHARS, MAX 32", HALEHOUND_HOTPINK, 1);
                    delay(1400);
                    displayWebPassword();
                }
            } else {
                displayWebPassword();
            }
            delay(150);
            waitForTouchRelease();
        }

        delay(50);
    }
}
